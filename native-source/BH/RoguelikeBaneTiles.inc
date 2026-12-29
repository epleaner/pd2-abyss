// ServerMonsters.cpp, namespace ServerMonsters. Compute separation on the
// landing's connected floor, then reserve against live collision and units.
json SpawnBane(void* game, UnitAny* player, int level, int monsterLevel, int classId,
    const POINT* placed, unsigned count, bool swept) {
    Room1* current = nullptr;
    DWORD area = 0;
    if (!Context(player, current, area) || area != DWORD(level) || !Valid(player->pAct))
        return Failure("Bane player area unavailable");
    const int px = player->pPath->xPos, py = player->pPath->yPos;
    // Manual arming inside the Tower does not pass through WarpToFreshLevel.
    if (level == 20 && (gArrival.game != game || gArrival.level != area)) {
        std::string error;
        if (!BeginArrival(game, player, current, px, py, true, error))
            return Failure("Bane Tower landing unavailable: " + error);
    }
    if (gArrival.game != game || gArrival.level != area || gSpawnFloor.cells.empty())
        return Failure("Bane landing or walkable floor unavailable");
    Level* map = current->pRoom2->pLevel;
    auto separation = [&](int x, int y) {
        int score = std::min(gArrival.Distance(x, y), std::max(std::abs(x - px), std::abs(y - py)));
        if (score < RoguelikeProgression::entryClearance) return 0;
        for (unsigned i = 0; i < count; ++i) {
            const int dx = x - int(placed[i].x), dy = y - int(placed[i].y);
            score = std::min(score, std::max(std::abs(dx), std::abs(dy)));
        }
        return score >= 3 ? score : 0;
    };
    // Order rooms by an upper bound on the distance to the nearest anchor.
    // Do not activate an untouched scripted room just to place a monster.
    struct Candidate { Room2* room; int score; };
    std::array<Candidate, 512> rooms;
    size_t n = 0;
    unsigned visited = 0;
    for (Room2* meta = map->pRoom2First; meta; meta = meta->pRoom2Next) {
        if (++visited > rooms.size() || !Valid(meta) || meta->pLevel != map)
            return Failure("Bane room catalog changed");
        if (!swept && !meta->pRoom1) continue;
        if (meta->dwPosX > UINT16_MAX / 5 || meta->dwPosY > UINT16_MAX / 5 ||
            !meta->dwSizeX || !meta->dwSizeY || uint64_t(meta->dwSizeX) * meta->dwSizeY > 65536 / 25)
            continue;
        const int left = 5 * meta->dwPosX, top = 5 * meta->dwPosY;
        const int right = left + 5 * meta->dwSizeX, bottom = top + 5 * meta->dwSizeY;
        int best = 0;
        for (int y = top + 1; y < bottom - 1; ++y)
            for (int x = left + 1; x < right - 1; ++x)
                if (gSpawnFloor.Reachable(x, y)) best = std::max(best, separation(x, y));
        if (best) rooms[n++] = {meta, best};
    }
    std::sort(rooms.begin(), rooms.begin() + n, [](const Candidate& a, const Candidate& b) {
        return a.score > b.score;
    });
    std::vector<Tile> reserved;
    for (size_t i = 0; i < n; ++i) {
        Room2* meta = rooms[i].room;
        if (!Valid(meta) || meta->pLevel != map) return Failure("Bane room identity changed");
        // Match PopulateLevelRooms' short leases. Never retain a UnitAny* once
        // the pin is gone: an inactive monster is represented by its GUID.
        if (!swept && !meta->pRoom1) continue;
        struct Lease {
            Act* act; DWORD area; Room2* room;
            ~Lease() {
                if (room) D2COMMON_RemoveRoomData(act, area, room->dwPosX, room->dwPosY, nullptr);
            }
        } lease{player->pAct, area, meta->pRoom1 ? nullptr : meta};
        if (lease.room) {
            D2COMMON_AddRoomData(player->pAct, area, meta->dwPosX, meta->dwPosY, nullptr);
        }
        Room1* room = meta->pRoom1;
        if (!Valid(room) || room->pRoom2 != meta || !Valid(room->Coll)) continue;
        const auto& coll = *room->Coll;
        const uint64_t cells = uint64_t(coll.dwSizeGameX) * coll.dwSizeGameY;
        if (!cells || cells > 65536 || !Readable(coll.pMapStart, size_t(cells) * sizeof(WORD))) continue;
        Request::PlannedSpawn tile{};
        int best = 0;
        const int width = coll.dwSizeGameX;
        for (int pos = width + 1; pos < int(cells) - width - 1 && best < rooms[i].score; ++pos) {
            if (pos % width == 0 || pos % width == width - 1) continue;
            const int x = coll.dwPosGameX + pos % width, y = coll.dwPosGameY + pos / width;
            const int score = separation(x, y);
            if (score <= best || !gSpawnFloor.Reachable(x, y)) continue;
            // Also pass the stricter natural-hook mask: it must never relocate
            // the certified center across a wall or back toward the player.
            WORD flags = 0;
            for (int dy : {-width, 0, width}) for (int dx = -1; dx <= 1; ++dx)
                flags |= coll.pMapStart[pos + dy + dx];
            if (flags & 0x3F89) continue;
            reserved.clear();
            if (!Reserve(room, x, y, 1, reserved, 0, 0)) continue;
            best = score;
            tile.x = x;
            tile.y = y;
        }
        if (!best) continue;
        Request request;
        request.planned = &tile;
        request.bane = true;
        request.encounterLevel = monsterLevel;
        request.enemies.push_back(Enemy{classId, -1, Rank::Normal, 1});
        // Execute owns the ordinary constructor, rank, scaling, map modifiers
        // and group read-back. Never retry a possibly committed construction.
        return Execute(game, player, request);
    }
    return Failure("no reachable Bane tile clear of arrival, player and other monsters");
}
