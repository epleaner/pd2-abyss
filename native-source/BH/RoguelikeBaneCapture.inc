// Included in ServerSpawns.cpp's anonymous namespace. History is append-only:
// route indices refer to the order of valid records, not physical line numbers.
bool BaneNumber(const json& field, int lo, int hi, int& out) {
    if (!field.is_number_integer() || (field.is_number_unsigned() &&
        field.get<std::uint64_t>() > static_cast<std::uint64_t>(hi))) return false;
    const auto n = field.get<std::int64_t>();
    if (n < lo || n > hi) return false;
    out = field.get<int>();
    return true;
}

bool BaneRune(const char* code) {
    return RoguelikeLoot::NativeRuneCode(code) && memcmp(code, "r01", 3) >= 0 &&
        memcmp(code, "r33", 3) <= 0;
}

bool ReadBaneRecord(const char* line, size_t length, BaneMemory& memory) {
    // At most two arrays per slot plus the outer pair. Reject deep nesting
    // before parsing, including on versions of json with recursive teardown.
    if (std::count(line, line + length, '[') > 26 || memchr(line, '{', length) ||
        memchr(line, '\0', length)) return false;
    const json row = json::parse(line, line + length, nullptr, false);
    if (!row.is_array() || row.size() != 8 || row[0] != 1 || !row[1].is_string() ||
        !BaneNumber(row[2], 0, 6, memory.hero) || !BaneNumber(row[3], 1, 99, memory.level) ||
        !BaneNumber(row[4], 1, INT_MAX, memory.depth) || !BaneNumber(row[5], 0, 65535, memory.killer) ||
        !BaneNumber(row[6], 0, INT_MAX, memory.gold) || !row[7].is_array() ||
        row[7].size() > memory.gear.size()) return false;
    memory.name = row[1].get<std::string>();
    if (memory.name.empty() || memory.name.size() > 15 || memory.name.find_first_not_of(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos) return false;
    for (const auto& entry : row[7]) {
        int slot = 0;
        if (!entry.is_array() || entry.size() != 6 || !BaneNumber(entry[0], 1, 12, slot) ||
            !entry[1].is_string() || !entry[4].is_boolean() || !entry[5].is_array() ||
            entry[5].size() > 6) return false;
        auto& gear = memory.gear[slot - 1];
        if (!gear.code.empty() || !BaneNumber(entry[2], 1, 9, gear.quality) ||
            !BaneNumber(entry[3], -1, 65535, gear.identity)) return false;
        gear.code = entry[1].get<std::string>();
        if (gear.code.empty() || gear.code.size() > 4 || std::any_of(gear.code.begin(), gear.code.end(),
            [](char c) { return c < '!' || c > '~'; })) return false;
        gear.ethereal = entry[4].get<bool>();
        for (const auto& rune : entry[5]) {
            if (!rune.is_string()) return false;
            const auto& code = rune.get_ref<const std::string&>();
            if (code.size() != 3 || !BaneRune(code.c_str())) return false;
            gear.runes.push_back(code);
        }
    }
    return true;
}

// Only fixed-size native values cross the damage call. Neither item pointers
// nor inventory ownership survive native corpse creation.
struct BaneEquipment {
    char code[5]{};
    int quality = 0, identity = -1;
    bool ethereal = false;
    char runes[6][4]{};
};
struct BaneSample {
    int depth = 0, level = 0, gold = 0, killer = 403;
    BaneEquipment gear[12]{};
};
// The server can nest damage/kill callbacks. The frame and exit callbacks
// can also witness death, so serialize publication and consumption together.
std::mutex baneCaptureMutex;
std::string baneHistoryPath;
BaneSample baneLastLiving;
BaneSample* baneActiveHit = nullptr;
bool baneLethal = false, baneRecorded = false;

void ResetBaneCapture() {
    std::lock_guard<std::mutex> guard(baneCaptureMutex);
    baneLastLiving = {};
    baneActiveHit = nullptr;
    baneLethal = baneRecorded = false;
}

bool SetBanePath(CharacterState::DeathMode mode) {
    std::string directory;
    if (mode == CharacterState::DeathMode::Unknown || !GameDirectory(directory)) return false;
    baneHistoryPath = directory + (mode == CharacterState::DeathMode::Hardcore ?
        "roguelike-banes-hc.jsonl" : "roguelike-banes-sc.jsonl");
    return true;
}

void LoadBaneHistory(CharacterState::DeathMode mode) {
    std::lock_guard<std::mutex> guard(baneCaptureMutex);
    banePool.clear();
    baneHistoryPath.clear();
    baneGeneration.clear();
    if (!SetBanePath(mode)) {
        WriteAbyssDetail("bane.history_unavailable");
        return;
    }
    std::ifstream file(baneHistoryPath, std::ios::binary);
    if (!file) {
        if (GetFileAttributesA(baneHistoryPath.c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetLastError() != ERROR_FILE_NOT_FOUND) WriteAbyssDetail("bane.history_read_failed");
        return;
    }
    // Bound individual malformed records, never the number of deaths.
    char line[4096];
    bool invalid = false;
    for (;;) {
        file.getline(line, sizeof(line));
        if (file.bad()) {
            banePool.clear();
            WriteAbyssDetail("bane.history_read_failed");
            return;
        }
        if (file.eof() && !file.gcount()) break;
        if (file.fail()) {
            invalid = true;
            file.clear();
            file.ignore((std::numeric_limits<std::streamsize>::max)(), '\n');
            continue;
        }
        const auto length = static_cast<size_t>(file.gcount() - (file.eof() ? 0 : 1));
        if (!length) continue;
        if (length == 39 && !memcmp(line, "#reset:", 7) && banePool.empty()) {
            baneGeneration.assign(line + 7, 32);
            continue;
        }
        BaneMemory memory;
        if (ReadBaneRecord(line, length, memory))
            banePool.push_back(std::move(memory));
        else invalid = true;
    }
    if (invalid) WriteAbyssDetail("bane.history_skipped_invalid_records");
}

bool AppendBaneRecord(const BaneSample& sample) {
    if (baneHistoryPath.empty()) return false;
    json equipment = json::array();
    for (int slot = 1; slot <= 12; ++slot) {
        const auto& gear = sample.gear[slot - 1];
        if (!gear.code[0]) continue;
        json runes = json::array();
        for (const auto& rune : gear.runes) if (rune[0]) runes.push_back(std::string(rune));
        equipment.push_back(json::array({slot, std::string(gear.code), gear.quality,
            gear.identity, gear.ethereal, std::move(runes)}));
    }
    const json row = json::array({1, runCharacterName, runCharacterClass, sample.level,
        sample.depth, sample.killer, sample.gold, std::move(equipment)});
    // A leading separator isolates an incomplete tail from a prior crash.
    // FILE_APPEND_DATA without FILE_WRITE_DATA puts the entire write at EOF
    // even if another game appended since this run loaded its pool.
    const std::string line = "\n" + row.dump() + "\n";
    HANDLE file = CreateFileA(baneHistoryPath.c_str(), FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_FLAG_WRITE_THROUGH, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr) &&
        written == line.size();
    CloseHandle(file);
    return ok;
}

int BaneDeathDepth() {
    const int area = runStage.load();
    if (area == 20) return 1;
    if (area < 13 || area > 254) return 0;
    const auto& slot = zoneSlots[area];
    return slot.absoluteDepth ? slot.absoluteDepth : slot.depth;
}

void SampleBanePlayer(UnitAny* player, BaneSample& sample) {
    sample.depth = BaneDeathDepth();
    sample.level = D2COMMON_GetUnitStat(player, STAT_LEVEL, 0);
    sample.gold = (std::max)(0, static_cast<int>(D2COMMON_GetUnitStat(player, STAT_GOLD, 0)));
    auto* inv = player->pInventory;
    if (!inv || inv->pOwner != player) return;
    for (int slot = 1; slot <= 12; ++slot) {
        auto* item = D2COMMON_GetItemByBodyLoc(inv, slot);
        if (!item || item->dwType != UNIT_ITEM || item->dwMode != ITEM_MODE_EQUIPPED) continue;
        const auto* data = item->pItemData;
        if (!data || data->pOwnerInventory != inv || data->BodyLocation != slot) continue;
        const auto* base = D2COMMON_GetItemText(item->dwTxtFileNo);
        if (!base) continue;
        auto& gear = sample.gear[slot - 1];
        memcpy(gear.code, base->szCode, 4);
        for (int i = 3; i >= 0 && gear.code[i] == ' '; --i) gear.code[i] = 0;
        gear.quality = data->dwQuality;
        if (gear.quality == 5 || gear.quality == 7) gear.identity = static_cast<int>(data->dwFileIndex);
        gear.ethereal = (data->dwFlags & ITEM_ETHEREAL) != 0;
        if (!(data->dwFlags & ITEM_RUNEWORD)) continue;
        auto* sockets = item->pInventory;
        const auto* word = D2COMMON_ITEMS_GetRunesTxtRecordFromItem(item);
        if (!word || !sockets || sockets->pOwner != item || sockets->dwItemCount < 2 ||
            sockets->dwItemCount > 6 || sockets->dwItemCount != D2COMMON_GetUnitStat(item, STAT_SOCKETS, 0)) {
            gear = {};
            continue;
        }
        unsigned count = 0;
        auto* child = sockets->pFirstItem;
        while (child && count < sockets->dwItemCount) {
            if (child->dwType != UNIT_ITEM || child->dwMode != ITEM_MODE_SOCKETED_IN_ITEM ||
                child->dwTxtFileNo != word->dwRune[count] || !child->pItemData ||
                child->pItemData->pOwnerInventory != sockets) break;
            const auto* rune = D2COMMON_GetItemText(child->dwTxtFileNo);
            if (!rune || !BaneRune(rune->szCode)) break;
            memcpy(gear.runes[count++], rune->szCode, 3);
            child = child->pItemData->pNextInvItem;
        }
        if (child || count != sockets->dwItemCount) gear = {};
    }
}

bool BaneDead(UnitAny* player) {
    return player->dwMode == PLAYER_MODE_DEATH || player->dwMode == PLAYER_MODE_DEAD;
}

void ObserveBanePlayer(void* game, UnitAny* player, bool beforeKill) {
    if (!game || game != runGame.load() || player != runPlayer || !player || BaneDead(player)) return;
    std::lock_guard<std::mutex> guard(baneCaptureMutex);
    if (baneRecorded || baneActiveHit) return;
    const bool living = static_cast<int>(D2COMMON_GetUnitStat(player, STAT_HP, 0)) > 0;
    if (!living && (!beforeKill || baneLethal)) return;
    baneLethal = false;
    baneLastLiving = {};
    SampleBanePlayer(player, baneLastLiving);
}

// Call only for a native death mode, a latched kill, or a verified corpse.
void ConfirmBaneDeath(void* game, UnitAny* player) {
    std::lock_guard<std::mutex> guard(baneCaptureMutex);
    if (baneRecorded || !game || game != runGame.load() || player != runPlayer) return;
    if (!baneLethal && baneActiveHit && static_cast<int>(D2COMMON_GetUnitStat(player, STAT_HP, 0)) <= 0) {
        baneLastLiving = *baneActiveHit;
        baneLethal = true;
    }
    if (!baneLethal && baneLastLiving.depth != BaneDeathDepth()) {
        baneLastLiving = {};
        SampleBanePlayer(player, baneLastLiving);
    }
    if (!baneLastLiving.depth || !baneLastLiving.level) return;
    if (baneHistoryPath.empty()) SetBanePath(CharacterState::GetDeathMode(player));
    baneRecorded = AppendBaneRecord(baneLastLiving);
    WriteAbyssDetail(baneRecorded ? "bane.recorded" : "bane.append_failed");
}

void CaptureBaneHit(ServerSpawns::BaneDamageFn damageFn, UnitAny* player, void* game,
    UnitAny* attacker, int missile, void* damage) {
    if (!game || game != runGame.load() || player != runPlayer || BaneDead(player) ||
        static_cast<int>(D2COMMON_GetUnitStat(player, STAT_HP, 0)) <= 0) {
        damageFn(player, game, attacker, missile, damage);
        return;
    }
    BaneSample before;
    SampleBanePlayer(player, before);
    if (attacker && attacker->dwType == UNIT_MONSTER && attacker->dwTxtFileNo <= 65535 &&
        ServerSpawns::IsRunHostile(attacker)) before.killer = static_cast<int>(attacker->dwTxtFileNo);
    BaneSample* prior;
    {
        std::lock_guard<std::mutex> guard(baneCaptureMutex);
        prior = baneActiveHit;
        baneActiveHit = &before;
        // Positive life supersedes a prior, unconfirmed zero (death prevention).
        baneLethal = false;
    }
    damageFn(player, game, attacker, missile, damage);
    {
        std::lock_guard<std::mutex> guard(baneCaptureMutex);
        if (baneActiveHit != &before) return; // Run reset inside native damage.
        baneActiveHit = prior;
        if (baneRecorded) return;
        const bool zero = static_cast<int>(D2COMMON_GetUnitStat(player, STAT_HP, 0)) <= 0;
        if (!zero || !baneLethal) {
            // Retain a living fallback for poison, never the last attacker.
            if (!zero) before.killer = 403;
            baneLastLiving = before;
            baneLethal = zero;
        }
    }
    if (BaneDead(player)) ConfirmBaneDeath(game, player);
}
