// All campaign waypoint variants use OperateFn 23. Never open the travel menu
// or write campaign waypoint bits for an Abyss checkpoint.
constexpr int kWaypointOperate = 23;
ContainerOperate stockWaypointOperate = nullptr;
void ActivateWaypoint(int level);

bool ClearedWaypointBoss(int level) {
    const ZoneSlot& zone = zoneSlots[level];
    return zone.configured && zone.waypointBoss && BossZone(zone.kind) &&
        RoguelikeProgression::SavedWaypointDepth(zone.absoluteDepth) && runCleared[level];
}

int __fastcall OperateWaypoint(ContainerOperation* op, int operation) {
    if (!op || !op->object || op->game != zoneGame || !IsWaypointClass(op->object->dwTxtFileNo))
        return stockWaypointOperate(op, operation);
    const RunOwnedObject* owner = OwnedContainer(op);
    if (!owner) return stockWaypointOperate(op, operation);
    if (operation != kWaypointOperate || owner->unitId != waypointObjectId ||
        !ActiveContainer(op, *owner, Pending::ZoneKind::Boss) || !ClearedWaypointBoss(owner->area) ||
        op->player->dwMode == PLAYER_MODE_DEATH || op->player->dwMode == PLAYER_MODE_DEAD ||
        CharacterState::GetDeathMode(op->player) == CharacterState::DeathMode::Unknown) {
        AbyssTrace("waypoint.rejected", nullptr, "area=" + std::to_string(owner->area) +
            " operation=" + std::to_string(operation) +
            " current=" + std::to_string(owner->unitId == waypointObjectId));
        return 0;
    }
    return 1; // Already activated. Never open campaign travel or replay the sound.
}

bool AttachWaypointOperator(BYTE* server) {
    auto* slot = reinterpret_cast<ContainerOperate*>(server + 0x107BB8) + kWaypointOperate;
    if (!Readable(slot, sizeof(*slot))) return false;
    const auto* handler = reinterpret_cast<const BYTE*>(*slot);
    if (handler < server + 0x1000 || handler >= server + 0xF8300 || !Readable(handler, 8))
        return false;
    stockWaypointOperate = *slot;
    return DetourAttach(reinterpret_cast<void**>(&stockWaypointOperate),
        reinterpret_cast<void*>(OperateWaypoint)) == NO_ERROR;
}

// Walk the same connected floor as the exits. The waypoint has a 5x5
// footprint but no blocking collision; keep its artwork clear of each exit.
Room1* FindWaypointTile(void* game, Level* area, RunTile entry, int level, RunTile& tile, RunLayout& layout) {
    unsigned count = 0;
    for (size_t i = 0; i < runOwnedObjectCount; ++i) {
        const auto& owned = runOwnedObjects[i];
        if (owned.game != game || owned.area != static_cast<DWORD>(level) || owned.classId != 60) continue;
        if (count == layout.portals.size() || !RunOwnedObjectMatches(game, owned,
                FindServerObject(game, owned.unitId, owned.classId))) return nullptr;
        layout.portals[count++] = {static_cast<int>(owned.path->dwPosX), static_cast<int>(owned.path->dwPosY)};
    }
    const auto& zone = zoneSlots[level];
    if (zone.preset) {
        tile = {int(area->dwPosX) * 5 + zone.preset->plaza.x,
                int(area->dwPosY) * 5 + zone.preset->plaza.y};
        Room2* owner = SummitRoomForTile(area, tile.x / 5, tile.y / 5, runError);
        return owner && Readable(owner->pRoom1, sizeof(Room1)) &&
            owner->pRoom1->pRoom2 == owner ? owner->pRoom1 : nullptr;
    }
    // Existing v0.8.137 saves still use their original combat floor.
    ChoiceFloor floor;
    if (!BuildChoiceFloor(area, entry, floor)) return nullptr;
    std::vector<BYTE> visited(floor.owners.size());
    std::vector<size_t> cells;
    WalkChoiceFloor(floor, entry, &layout, visited, cells);
    for (const size_t cell : cells) {
        const RunTile candidate = floor.Tile(cell);
        if (!PortalInView(entry, candidate) || RunTileDistance(entry, candidate) < 3 ||
            std::any_of(layout.portals.begin(), layout.portals.begin() + count,
                [&](RunTile portal) { return RunTileDistance(portal, candidate) < 5; })) continue;
        const auto& target = floor.rooms[floor.owners[cell] - 1];
        if (!RunTileFree(target.room, target.map, candidate.x, candidate.y)) continue;
        tile = candidate;
        return target.room;
    }
    return nullptr;
}

bool EnsureWaypoint(void* game, UnitAny* player, int level) {
    if (!player || player != runPlayer || game != runGame.load(std::memory_order_acquire) ||
        level < 1 || level >= 255 || level != runStage.load(std::memory_order_acquire) ||
        !ClearedWaypointBoss(level)) return false;
    if (waypointObjectId) return true;
    const auto mode = CharacterState::GetDeathMode(player);
    if (mode == CharacterState::DeathMode::Unknown || !PortalArea(player, level) ||
        !ObservationTelemetry::MatchesContext(runEpoch, game, player)) return false;
    // Both modes get the platform and stash. Only Softcore saves a respawn point.
    if (mode == CharacterState::DeathMode::Softcore) {
        ActivateWaypoint(level);
        if (waypointDepth != zoneSlots[level].absoluteDepth) return false;
    }
    const BYTE* server = reinterpret_cast<const BYTE*>(GetModuleHandleA("D2Game.dll"));
    const BYTE signature[] = {0x83,0xec,0x08,0x56,0x57,0x8b,0xf9};
    const int act = zoneSlots[level].townAct;
    const DWORD objectClass = act ? RoguelikeSummitGeometry::kWaypointRooms[act - 1].object :
        kLegacyWaypointClass;
    const ObjectTxt* text = D2COMMON_GetObjectTxt(objectClass);
    if (!stockWaypointOperate || !containerChangeMode || !server ||
        !Readable(server + 0xE1D90, sizeof(signature)) ||
        memcmp(server + 0xE1D90, signature, sizeof(signature)) ||
        !Readable(text, sizeof(ObjectTxt)) || text->nOperateFn != kWaypointOperate ||
        runOwnedObjectCount + 2 > kRunOwnedObjectCapacity) return false;
    Room1* current = D2COMMON_GetRoomFromUnit(player);
    if (!Readable(current, sizeof(Room1)) || !Readable(current->pRoom2, sizeof(Room2))) return false;
    Level* area = current->pRoom2->pLevel;
    const RunTile entry{player->pPath->xPos, player->pPath->yPos};
    RunLayout layout{};
    RunTile tile{};
    Room1* room = FindWaypointTile(game, area, entry, level, tile, layout);
    if (!room || !PlanStash(area, entry, tile, layout)) return false;
    // The exits may already be live. Unlike Summit event setup, never roll
    // back the other objects in this room on a waypoint placement failure.
    UnitAny* object = ConstructSummitContainer(server + 0xE1D90, game, room, objectClass, tile.x, tile.y);
    if (!object) return false;
    if (!Readable(object, sizeof(UnitAny)) || object->dwType != UNIT_OBJECT ||
        object->dwTxtFileNo != objectClass || !object->dwUnitId ||
        FindServerObject(game, object->dwUnitId, objectClass) != object) {
        runError = "waypoint constructor returned an unauthenticated unit";
        return false;
    }
    const DWORD id = object->dwUnitId;
    if (!Readable(object->pObjectPath, sizeof(ObjectPath)) || object->pObjectPath->pRoom1 != room ||
        object->pObjectPath->dwPosX != tile.x || object->pObjectPath->dwPosY != tile.y ||
        !Readable(object->pObjectData, sizeof(ObjectData)) || object->pObjectData->pTxt != text ||
        !RecordRunOwnedObject(game, player, object, level)) {
        if (!RemoveOwnedObject(game, player, id, object)) runError = "waypoint cleanup failed";
        return false;
    }
    waypointObjectId = id;
    AbyssTrace("waypoint.placed", player, "object=" + std::to_string(id));
    ChoiceName name{player->dwUnitId, level, runEpoch, {}};
    swprintf_s(name.text, L"\x00ff" L"c5Depth %d\x00ff" L"c0\n\x00ff" L"c3Waypoint\x00ff" L"c0",
        zoneSlots[level].absoluteDepth);
    {
        std::lock_guard<std::mutex> lock(mutex);
        choiceNames[id] = std::move(name);
    }
    if (object->dwMode != 2) containerChangeMode(object, 2);
    const json stash = CreateRunStash(game, player, level, layout.actorRooms[0], layout.actors[0]);
    if (!stash.value("ok", false)) {
        runError = "activated waypoint stash creation failed";
        AbyssTrace("waypoint.stash_failed", player, runError);
        return false;
    }
    return true;
}
