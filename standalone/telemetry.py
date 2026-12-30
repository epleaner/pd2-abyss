"""Separate launcher channels: post-game decisions and opt-in live diagnostics."""
from __future__ import annotations

from contextlib import ExitStack, contextmanager
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import secrets
import stat
import struct
import subprocess
import threading
import time

HOST = 'telemetry.abyss.elipleaner.com'
ENV = 'ABYSS_DECISIONS'
RECORD = struct.Struct('<15I')
TYPES = ('start', 'resume', 'offer', 'restore', 'reroll', 'choose', 'decline',
         'clear', 'death', 'exit', 'boss', 'buy', 'tome', 'ready')
# Preview builds reserved plain .bin names. Never decode them for upload,
# even if an older launcher is still installed or cleanup was interrupted.
_STEM = r'(v[0-9]{1,9}(?:\.[0-9]{1,9}){0,2})-([0-9a-f]{32})'
NAME = re.compile(_STEM + r'\.1\.bin')
_PREVIEW = re.compile(_STEM + r'\.bin')
BATCH = 32
MAX_FILES = 8
MAX_BYTES = 4096 * RECORD.size
TTL = 7 * 86400


def _regular(path):
    info = path.lstat()
    return (stat.S_ISREG(info.st_mode) and info.st_nlink == 1 and
            not getattr(info, 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)


def decode(path):
    """Allowlist all fields; never send file contents or game strings verbatim."""
    match = NAME.fullmatch(path.name)
    if not match or not _regular(path) or path.stat().st_size > MAX_BYTES:
        return []
    version, nonce = match.groups()
    with path.open('rb') as stream:
        data = stream.read(MAX_BYTES)
    events = []
    for row in RECORD.iter_unpack(data[:len(data) // RECORD.size * RECORD.size]):
        segment, seq, cls, kind, detail, depth, pos, area, zone, reward, quality, monster, *mods = row
        if not (1 <= segment <= 4096 and 1 <= seq <= 4096 and cls <= 6 and kind < len(TYPES)
                and 1 <= depth <= 2147483647 and pos <= 3 and 13 <= area <= 254
                and zone <= 10 and reward <= 5 and quality <= 2 and monster <= 4096
                and all(m <= 131072 for m in mods)):
            continue
        event = TYPES[kind]
        lo, hi = {'reroll': (1, 11), 'buy': (0, 5), 'tome': (1, 20)}.get(event, (0, 0))
        if not lo <= detail <= hi or (not pos and event in ('offer', 'restore', 'reroll', 'choose', 'decline')):
            continue
        # Random per launch, domain-separated per segment, stable on retries.
        run = hashlib.sha256(f'{nonce}:{segment}'.encode('ascii')).hexdigest()[:32]
        events.append(dict(run=run, seq=seq, version=version, cls=cls, event=event,
                           detail=detail, depth=depth, pos=pos, area=area, zone=zone,
                           reward=reward, quality=quality, monster=monster, mods=mods))
    return events


def payload(events):
    return json.dumps({'schema': 1, 'events': events}, separators=(',', ':')).encode('ascii')


def _send(body, allowed, endpoint='/v1/events'):
    connection = http.client.HTTPSConnection(HOST, timeout=3)
    try:
        connection.connect()
        # DNS/TLS can outlast a Play click or a consent change. Never hold
        # the launcher lock across network activity, even during connection.
        if not allowed():
            return False
        connection.request('POST', endpoint, body, {'Content-Type': 'application/json'})
        return connection.getresponse().status == 204
    finally:
        connection.close()


# Decode only native, PID-matched records appended after Play. Never serialize
# text from the log, player/stock IDs, timestamps, paths or exact gold amounts.
_LINE = re.compile(rb'Abyss [0-9T:.Z-]{24} pid=(\d{1,10}) ([a-z_.]+) run=\d+ area=(\d{1,3}) '
                   rb'depth=(\d{1,10}) waypoint=\d+ pending=\d handled=\d class=-?\d+ '
                   rb'mode=-?\d+ level=-?\d+ (.*)')
_BUY = ('before_copy', 'wrong_player', 'transaction_mode', 'price_mismatch', 'missing_quote',
        'stock_owner', 'missing_base', 'unique_table', 'missing_seed', 'invalid_depth',
        'no_eligible_unique', 'unexpected_unique', 'created_not_placed', 'placed', 'creation_failed')
_REJECTIONS = ('Forge offer is inactive', 'Forge object ID', 'Forge object identity',
               'selected Forge effect', 'Forge object ownership', 'player target release',
               'player character level', 'Forge alternatives', 'eligible Tome unavailable')
_SIGNALS = frozenset(('gheed.spawn', 'gheed.interact', 'gheed.display', 'gheed.stock',
                      'gheed.stock_bypass', 'gheed.stock_rejected', 'gheed.request', 'gheed.buy',
                      'market.unknown_vendor', 'market.unrecognized_buy', 'altar.lectern',
                      'altar.click', 'altar.unmatched', 'altar.unavailable', 'altar.rejected',
                      'altar.dropped', 'altar.token', 'altar.token_missing', 'altar.reissued',
                      'altar.applied', 'altar.read_failed', 'altar.apply_failed', 'altar.choices',
                      'altar.skipped'))


def _signal(line, pid):
    match = _LINE.fullmatch(line)
    if not match or int(match[1]) != pid:
        return None
    event = match[2].decode('ascii')
    area, depth = int(match[3]), int(match[4])
    if event not in _SIGNALS or area > 254 or depth > 2147483647:
        return None
    text = match[5].decode('ascii', 'replace')
    fields = dict(re.findall(r'\b([a-z_]+)=(-?[0-9a-f]{1,10})(?= |$)', text))

    def number(key, maximum, default=0):
        raw = fields.get(key, '')
        return int(raw) if raw.isdecimal() and int(raw) <= maximum else default

    detail = value = 0
    if event == 'gheed.buy':
        stage = text.partition(' ')[0]
        detail = _BUY.index(stage) + 1 if stage in _BUY else 0
        gold = re.search(r' gold=(\d{1,10})/(\d{1,10}) ', text)
        value = (number('slot', 4, -1) + 1 | (number('cursor', 1) << 3) |
                 (int(bool(gold and sum(map(int, gold.groups())) < 1000000)) << 4) |
                 (int(fields.get('result') != '0') << 5))
    elif event == 'gheed.request':
        detail = number('slot', 4, -1) + 1
        value = (number('active', 1) | (int(fields.get('price') == '1000000') << 1) |
                 (int(fields.get('vendor') == '147') << 2) | (number('sold_mask', 31) << 3))
    elif event == 'gheed.spawn':
        detail, value = int(text != 'failed'), number('sold_mask', 31)
    elif event == 'gheed.interact':
        detail, value = int(fields.get('result') == '0'), number('active', 1)
    elif event == 'gheed.display':
        detail = number('offer_mask', 31)
    elif event == 'gheed.stock':
        detail, value = number('count', 5), int('status=completed' in text)
    elif event == 'altar.rejected':
        detail = next((i for i, prefix in enumerate(_REJECTIONS, 1) if prefix in text), 0)
    elif event == 'altar.applied':
        detail = number('active', 20)
        mask = fields.get('mask', '')
        value = int(mask, 16) if re.fullmatch('[0-9a-f]{5}', mask) else 0
    elif event == 'altar.choices':
        detail = number('count', 3)
    elif event in ('altar.lectern', 'altar.dropped', 'altar.token', 'altar.token_missing'):
        detail = number('effect', 19, -1) + 1
        if event == 'altar.token':
            value = number('mode', 15) | (number('storage', 15, 15) << 4) | (number('owned', 1) << 8)
    return dict(event=event, area=area, depth=depth, detail=detail, value=value)


class Diagnostics:
    """No disk queue. Consent is independent, revocable and bound to this endpoint."""
    def __init__(self, root):
        self.root = root
        self.generation = 0
        self.disabled = False

    def _safe(self):
        return self.root and self.root.is_dir() and not self.root.is_symlink() and not (
            getattr(self.root.lstat(), 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)

    def initialize(self):
        try:
            if self.disabled or not self._safe():
                return False
            marker = self.root / 'consent'
            return (_regular(marker) and marker.stat().st_size == len(HOST) and
                    marker.read_bytes() == HOST.encode('ascii'))
        except OSError:
            return False

    def configure(self, enabled):
        self.generation += 1
        self.disabled = True
        if not self.root:
            raise OSError('Local application data unavailable')
        self.root.mkdir(mode=0o700, exist_ok=True)
        if not self._safe():
            raise OSError('Unsafe diagnostics directory')
        marker = self.root / 'consent'
        marker.unlink(missing_ok=True)
        if enabled:
            with marker.open('xb') as stream:
                stream.write(HOST.encode('ascii'))
            self.disabled = False

    def watch(self, process, version, log_path):
        generation = self.generation
        if not self.initialize() or not re.fullmatch(r'v[0-9]{1,9}(?:\.[0-9]{1,9}){0,2}', version):
            return
        try:
            try:
                offset = log_path.lstat().st_size
            except FileNotFoundError:
                offset = 0
            threading.Thread(target=self._report, daemon=True,
                             args=(process, version, log_path, offset, generation)).start()
        except (OSError, RuntimeError):
            pass  # Diagnostics must never interrupt Play.

    def _report(self, process, version, path, offset, generation):
        def allowed():
            return generation == self.generation and self.initialize()

        run = secrets.token_hex(16)
        pending = []
        seq = 0
        delay = 2
        while allowed():
            code = process.poll()
            more = False
            if len(pending) < BATCH and seq < 4095:
                try:
                    if not _regular(path):
                        return
                    with path.open('rb') as stream:
                        # Native compaction retains an older suffix. Skip it rather
                        # than replaying earlier events or a prior launch's records.
                        end = stream.seek(0, os.SEEK_END)
                        if end < offset:
                            offset = end
                        stream.seek(offset)
                        data = stream.read(65536)
                    more = offset + len(data) < end
                    for line in data.splitlines(keepends=True):
                        if not line.endswith(b'\n'):
                            if len(line) > 1024:
                                offset += len(line)
                            break
                        offset += len(line)
                        if len(line) > 1024:
                            continue
                        signal = _signal(line.rstrip(b'\r\n'), process.pid)
                        if signal:
                            seq += 1
                            pending.append(dict(signal, run=run, version=version, seq=seq))
                            if seq == 4095 or len(pending) == BATCH:
                                more = seq < 4095 and offset < end
                                break
                except OSError:
                    pass  # File not created yet, or briefly locked by the game.
            if code and not more:
                pending.append(dict(run=run, version=version, seq=seq + 1, area=0, depth=0,
                                    event='game.abnormal_exit', detail=0, value=0))
            while pending and allowed():
                try:
                    if not _send(payload(pending[:BATCH]), allowed, '/v1/diagnostics'):
                        break
                except (OSError, http.client.HTTPException):
                    break
                del pending[:BATCH]
            if not allowed():
                return
            if code is not None and more and not pending:
                continue
            if code is not None or seq >= 4095:
                return
            delay = min(60, 2 * delay) if pending else 2
            try:
                process.wait(timeout=delay)
            except subprocess.TimeoutExpired:
                pass


class Decisions:
    def __init__(self, root=None, *, lock, game_paths):
        self.lock = lock
        self.game_paths = game_paths
        self.generation = 0
        local = os.getenv('LOCALAPPDATA')
        self.root = root or (Path(local) / 'AbyssDecisions' if local else None)
        self.uploading = threading.Lock()
        self.disabled = False

    def _safe(self):
        return self.root and self.root.is_dir() and not self.root.is_symlink() and not (
            getattr(self.root.lstat(), 'st_file_attributes', 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT)

    def _matches(self, value):
        marker = self.root / 'consent'
        return (_regular(marker) and marker.stat().st_size == len(value)
                and marker.read_bytes() == value)

    def enabled(self):
        try:
            return bool(not self.disabled and self._safe() and self._matches(HOST.encode('ascii')))
        except OSError:
            return False

    def initialize(self):
        """Apply the default only when displaying the launcher switch."""
        if not self.root:
            return False
        try:
            try:
                self.root.mkdir(mode=0o700)
                fresh = True
            except FileExistsError:
                fresh = False
            if not self._safe():
                return False
            with self.lock(self.root):
                # A pre-existing directory without consent is a legacy opt-out.
                # A preview opt-in starts with an empty queue on upgrade.
                if fresh:
                    with (self.root / 'consent').open('xb') as stream:
                        stream.write(HOST.encode('ascii'))
                elif self._matches(b'preview'):
                    self._configure(True)
                return self.enabled()
        except (OSError, RuntimeError, ValueError):
            return False

    def _files(self):
        if not self._safe():
            return []
        return [p for p in self.root.iterdir() if NAME.fullmatch(p.name)]

    def configure(self, enabled):
        self.generation += 1
        self.disabled = True
        if not self.root:
            raise OSError('Local application data is unavailable.')
        self.root.mkdir(mode=0o700, exist_ok=True)
        if not self._safe():
            raise OSError('Telemetry storage must be a local directory, not a link.')
        with self.lock(self.root):
            self._configure(enabled)
        self.disabled = not enabled

    def _configure(self, enabled):
        marker = self.root / 'consent'
        # Absence is also off. Revoke before cleanup; never re-enable if
        # deleting a previous session failed.
        marker.unlink(missing_ok=True)
        for path in self.root.iterdir():
            if NAME.fullmatch(path.name) or _PREVIEW.fullmatch(path.name):
                path.unlink(missing_ok=True)
        with marker.open('xb') as stream:
            stream.write(HOST.encode('ascii') if enabled else b'off')

    def _closed_files(self):
        # Hold the per-account queue lock across process enumeration and
        # pruning. A new spool is reserved under that same lock until Popen
        # returns. Completed launch filenames are never reused.
        if self.game_paths():
            return None
        files = []
        cutoff = time.time() - TTL
        for path in self._files():
            if not _regular(path):
                continue
            info = path.stat()
            if not info.st_size or info.st_mtime < cutoff:
                path.unlink(missing_ok=True)
            else:
                files.append(path)
        return files

    @contextmanager
    def launching(self, version, *, share=True):
        # Invalidate an earlier exit worker even if this launch is unrecorded.
        self.generation += 1
        options = {}
        if ENV in os.environ:
            env = os.environ.copy()
            del env[ENV]
            options = {'env': env}
        with ExitStack() as stack:
            if share and self.enabled():
                try:
                    stack.enter_context(self.lock(self.root))
                    files = self._closed_files()
                    name = f'{version}-{secrets.token_hex(16)}.1.bin'
                    if files is not None and len(files) < MAX_FILES and NAME.fullmatch(name):
                        path = self.root / name
                        path.touch(mode=0o600, exist_ok=False)
                        if self.enabled():
                            options = {'env': {**os.environ, ENV: path.stem}}
                        else:
                            path.unlink(missing_ok=True)
                except (OSError, RuntimeError, ValueError):
                    pass  # Busy, unreadable or full storage must not block Play.
            yield options

    def after_exit(self, process):
        generation = self.generation

        def finished():
            try:
                process.wait()
                if generation == self.generation:
                    self.flush()
            except (OSError, RuntimeError, ValueError, http.client.HTTPException):
                pass  # Retry the same event IDs only after a later game exit.
        try:
            threading.Thread(target=finished, daemon=True).start()
        except RuntimeError:
            pass

    def flush(self):
        generation = self.generation
        if not self.enabled() or not self.uploading.acquire(blocking=False):
            return
        try:
            with self.lock(self.root):
                files = self._closed_files()
            if not files:
                return
            for path in files:
                def allowed():
                    return (not self.game_paths() and self.generation == generation
                            and self.enabled() and path.exists())

                if not allowed():
                    return
                events = decode(path)
                for offset in range(0, len(events), BATCH):
                    if not allowed() or not _send(payload(events[offset:offset + BATCH]), allowed):
                        return
                path.unlink(missing_ok=True)
        finally:
            self.uploading.release()
