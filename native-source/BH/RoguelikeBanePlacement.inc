// ServerSpawns.cpp, anonymous namespace. Use the S14 map versions: campaign
// finales own quest transitions and death sweeps, even at normal rank.
int BaneMonsterClass(int killer) {
    switch (killer) {
    case 243: return 1116; // Diablo
    case 544: return 1117; // Baal
    case 242: return 1118; // Mephisto
    case 211: return 1119; // Duriel
    case 156: return 1120; // Andariel
    }
    constexpr int soul = 403;
    // Script controllers, multipart limbs and unowned traps cannot be
    // independently fought. Never instantiate an Uber event a second time.
    if (RoguelikeUber::Classify(killer) != RoguelikeUber::Encounter::None ||
        killer == 333 || killer == 570 || (killer >= 537 && killer <= 545) ||
        (killer >= 258 && killer <= 263) || (killer >= 937 && killer <= 941) ||
        killer == 1113 || killer == 1141 || killer == 1142 || killer == 1143 ||
        killer == 273 || (killer >= 348 && killer <= 354) || killer == 371 || killer == 372)
        return soul;
    const auto* table = Tables();
    if (!table || !table->pMonStatsTxt || killer < 0 || DWORD(killer) >= table->dwMonStatsRecs ||
        !Readable(table->pMonStatsTxt + killer, sizeof(MonStatsTxt))) return soul;
    const auto& row = table->pMonStatsTxt[killer];
    return row.dwFlags.bEnabled && row.dwFlags.bKillable && !row.dwFlags.bNPC &&
        !row.dwFlags.binTown && !row.dwFlags.bPlaceSpawn && !row.bAlign && row.wLevel ? killer : soul;
}

void PlaceBanes(void* game, UnitAny* player, int level, json& encounter) {
    ZoneSlot& zone = zoneSlots[level];
    auto& selection = zone.banes;
    if (!selection.count || runCleared[level]) return;
    const int monsterLevel = level == 20 ? 1 : zone.configuredRow.wMonLvl[0];
    const bool swept = level != 20 && zone.kind == Pending::ZoneKind::Monster &&
        runWholePopulationReady[level].load(std::memory_order_acquire);
    std::array<POINT, 3> positions{};
    unsigned placed = 0;
    for (unsigned i = 0; i < selection.count; ++i) {
        const size_t index = selection.indices[i];
        if (index == SIZE_MAX) continue;
        const auto& memory = banePool[index];
        const int klass = BaneMonsterClass(memory.killer);
        json result = ServerMonsters::SpawnBane(game, player, level, monsterLevel,
            klass, positions.data(), placed, swept);
        if (result.value("ok", false) && result.value("group_observation_complete", false) &&
            result.value("spawned_count", 0) == 1 && result["enemies"].size() == 1) {
            auto& actor = result["enemies"][0];
            const DWORD id = actor.value("id", DWORD{0});
            if (id && actor.value("class_id", -1) == klass && actor.value("rank", "") == "normal" &&
                !actor.value("dead", true) && actor["attributes"].value("level", 0) == monsterLevel) {
                positions[placed++] = {actor["x"].get<LONG>(), actor["y"].get<LONG>()};
                zone.baneIds[i] = id;
                zone.baneClasses[i] = DWORD(klass);
                ShowBane(id, memory);
                encounter["banes"].push_back(std::move(actor));
                continue;
            }
        }
        // Do not retry a partial constructor, invent a pending hostile or
        // carry this slot forward. Any native body still counts in the census.
        selection.indices[i] = SIZE_MAX;
        const std::string why = result.value("error", result.value("group_observation_error",
            std::string("Bane identity, rank or level mismatch")));
        zone.baneError = "Bane class " + std::to_string(klass) + ": " + why;
        AbyssTrace("bane.placement_failed", player, zone.baneError);
        encounter["bane_errors"].push_back(zone.baneError);
        if (zone.testOnly) {
            runError = zone.baneError;
            encounter["ok"] = false;
            encounter["error"] = runError;
        }
    }
}

// The per-slot claim survives the ordinary loot ledger reset on resume. Keep
// the runtime identity through the visit so duplicates and resurrected bodies
// cannot fall through into boss registration or the Tower zombie reward.
bool ClaimBaneDeath(void* game, UnitAny* monster, int level) {
    auto& zone = zoneSlots[level];
    for (unsigned i = 0; i < zone.banes.count; ++i) {
        if (zone.baneIds[i] != monster->dwUnitId || zone.baneClasses[i] != monster->dwTxtFileNo) continue;
        const size_t index = std::exchange(zone.banes.indices[i], SIZE_MAX);
        if (index != SIZE_MAX) {
            HideBane(monster->dwUnitId);
            RollQuestReward(game, monster->dwUnitId, 15);
            const int itemLevel = level == 20 ? 1 : RoguelikeLoot::RewardItemLevel(
                zone.configuredRow.wMonLvl[0], zone.depth, zone.testOnly);
            runCheckpointDue.store(true, std::memory_order_release);
            DropMonsterLoot(game, runPlayer, monster, itemLevel, level, false);
            AwardBane(game, runPlayer, monster, banePool[index], itemLevel);
        }
        return true;
    }
    return false;
}

// A scripted death sweep can bypass the normal listener. A compressed room
// is not a death witness: only pay an authenticated native corpse.
void RecoverBaneDeaths(void* game, int level) {
    auto& zone = zoneSlots[level];
    for (unsigned i = 0; i < zone.banes.count; ++i) {
        if (zone.banes.indices[i] == SIZE_MAX || !zone.baneIds[i]) continue;
        UnitAny* unit = FindServerMonster(game, zone.baneIds[i]);
        if (!unit || unit->dwMode != NPC_MODE_DEAD || unit->dwTxtFileNo != zone.baneClasses[i]) continue;
        Room1* room = D2COMMON_GetRoomFromUnit(unit);
        if (!Readable(room, sizeof(Room1)) || !Readable(room->pRoom2, sizeof(Room2)) ||
            !Readable(room->pRoom2->pLevel, sizeof(Level)) ||
            room->pRoom2->pLevel->dwLevelNo != DWORD(level)) continue;
        zone.killedHostile = true;
        ClaimBaneDeath(game, unit, level);
    }
}
