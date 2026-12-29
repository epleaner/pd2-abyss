// Included in ServerSpawns.cpp's private server namespace after DropRunReward.
bool BaneNamedEligible(const BaneGear& gear, const ItemsTxt& base,
    const sgptDataTable& records, int itemLevel) {
    if (gear.identity < 0) return false;
    const DWORD id = static_cast<DWORD>(gear.identity);
    const auto eligible = [&](const auto& row) {
        return row.dwCode == base.dwcode && RoguelikeLoot::RewardNamedLevelsEligible(
            row.wLvl, row.wLvlReq, itemLevel, itemLevel, true);
    };
    if (gear.quality == 7 && id < records.dwUniqItemsRecs && records.pUniqueItemsTxt &&
        Readable(records.pUniqueItemsTxt + id, sizeof(UniqueItemsTxt))) {
        const auto& row = records.pUniqueItemsTxt[id];
        return (row.dwUniqueItemFlags & 1) && eligible(row);
    }
    if (gear.quality == 5 && id < records.dwSetItemsRecs && records.pSetItemsTxt &&
        Readable(records.pSetItemsTxt + id, sizeof(SetItemsTxt))) {
        const auto& row = records.pSetItemsTxt[id];
        return row.nSetId < records.dwSetsRecs && eligible(row);
    }
    return false;
}

struct BaneRoll {
    int quality = 0;
    unsigned sockets = 0;
    unsigned runeCount = 0;
};

BaneRoll RollBaneEquipment(const BaneGear& gear, const D2ItemDataTbl& bases,
    const sgptDataTable& records, int baseId, int itemLevel, std::minstd_rand& random) {
    const auto& base = bases.pItemsTxt[baseId];
    const auto& type = records.pItemsTypeTxt[base.nType];
    const bool equipment = baseId < bases.nWeaponsTxtRecordCount + bases.nArmorTxtRecordCount;
    const bool white = equipment && !type.nMagic;
    const auto percent = [&]() { return std::uniform_int_distribution<int>(0, 99)(random); };
    if (white && percent() == 0) return {1};
    if (!gear.runes.empty()) {
        const unsigned count = static_cast<unsigned>(gear.runes.size());
        const int roll = percent();
        if (roll < 20) return {3, count};
        if (roll < 60) return {2, count};
        if (roll < 75) return {3};
        if (roll < 95) return {6};
        return {0, 0, roll == 99 ? 2u : 1u};
    }

    // Remove impossible outcomes before drawing, preserving the remaining ratios.
    std::array<int, 10> weight{};
    switch (gear.quality) {
    case 7: weight[7] = 15; weight[6] = 55; weight[4] = 25; weight[3] = 5; break;
    case 5: weight[5] = 25; weight[6] = 50; weight[4] = 20; weight[3] = 5; break;
    case 8: weight[8] = 25; weight[6] = 50; weight[4] = 25; break;
    case 6: weight[6] = 75; weight[4] = 25; break;
    default: weight[gear.quality] = 100; break;
    }
    if (!white) weight[1] = weight[3] = 0;
    if (type.nMagic) weight[2] = 0;
    if (type.nNormal) weight[4] = 0;
    if (!type.nRare) weight[6] = weight[8] = 0;
    if ((weight[5] || weight[7]) && !BaneNamedEligible(gear, base, records, itemLevel))
        weight[5] = weight[7] = 0;
    int total = 0;
    for (int tickets : weight) total += tickets;
    if (!total) return {};
    int ticket = std::uniform_int_distribution<int>(0, total - 1)(random);
    for (int quality = 1; quality < 10; ++quality) {
        ticket -= weight[quality];
        if (ticket < 0) return {quality};
    }
    return {};
}

json DropBaneRunes(void* game, UnitAny* player, UnitAny* monster, int itemLevel,
    const BaneGear& gear, unsigned count, std::minstd_rand& random) {
    const unsigned size = static_cast<unsigned>(gear.runes.size());
    if (size < count) return Failure("incomplete Bane runeword");
    const unsigned first = std::uniform_int_distribution<unsigned>(0, size - 1)(random);
    for (unsigned i = 0; i < count; ++i) {
        unsigned index = first;
        if (i) {
            // Exclude the position, not the rune code (e.g. two Ber runes).
            index = std::uniform_int_distribution<unsigned>(0, size - 2)(random);
            if (index >= first) ++index;
        }
        char code[] = "r00 ";
        memcpy(code, gear.runes[index].data(), 3);
        json result = DropRunMisc(game, player, monster, itemLevel, random(), code,
            nullptr, nullptr, 2, true);
        if (!result.value("ok", false)) return result;
    }
    return {{"ok", true}};
}

json DropBaneEquipment(void* game, UnitAny* player, UnitAny* monster,
    const BaneMemory& memory, const BaneGear& gear, int itemLevel, std::minstd_rand& random) {
    D2ItemDataTbl* bases = nullptr;
    sgptDataTable* records = nullptr;
    if (!RewardTables(bases, records)) return Failure("Bane item tables unavailable");
    const int id = SpawnableItemBaseId(gear.code);
    if (id < 0 || gear.quality < 1 || gear.quality > 9)
        return Failure("unknown Bane equipment");
    const ItemsTxt& base = bases->pItemsTxt[id];
    if (base.nType >= records->dwItemsTypeRecs || !records->pItemsTypeTxt[base.nType].nBody ||
        base.bquest || base.bcompactsave) return Failure("invalid Bane equipment base");
    // A memory can come from a higher-level route. Never substitute a different
    // base (or another slot) to bypass the current area's item level.
    if (base.blevel > itemLevel) return {{"ok", true}, {"omitted", true}};
    const bool runeword = !gear.runes.empty();
    if (runeword && (gear.runes.size() < 2 || gear.runes.size() > base.bgemsockets))
        return Failure("invalid Bane runeword sockets");
    const BaneRoll roll = RollBaneEquipment(gear, *bases, *records, id, itemLevel, random);
    if (roll.runeCount) return DropBaneRunes(game, player, monster, itemLevel, gear,
        roll.runeCount, random);
    if (!roll.quality) return Failure("no legal Bane equipment quality");
    if (roll.sockets && !setNativeItemStat) return Failure("Bane socket setter unavailable");

    Pending reward;
    reward.playerId = player->dwUnitId;
    reward.expectedEpoch = runEpoch;
    reward.baseId = id;
    reward.level = itemLevel;
    reward.quality = roll.quality;
    if (roll.quality == 7) reward.uniqueId = gear.identity;
    if (roll.quality == 5) reward.setId = gear.identity;
    const bool ethereal = runeword && gear.ethereal && roll.quality != 1;
    UnitAny* item = nullptr;
    const auto reject = [&](const std::string& reason) {
        json failure = Failure(reason);
        if (item) failure["cleanup_uncertain"] = !RemoveRolledItem(game, player, item);
        return failure;
    };
    const auto create = [&]() -> const char* {
        reward.seed = random();
        const auto generated = CreateGroundItem(game, player, reward, monster,
            roll.sockets != 0, reward.seed, true, 0, ethereal);
        item = generated.item;
        if (generated.error) return generated.error;
        const auto* data = item->pItemData;
        if (item->dwMode != ITEM_MODE_ON_GROUND || item->dwTxtFileNo != static_cast<DWORD>(id) ||
            data->dwQuality != static_cast<DWORD>(reward.quality) ||
            data->dwItemLevel != static_cast<DWORD>(itemLevel) || !(data->dwFlags & ITEM_IDENTIFIED) ||
            (runeword && bool(data->dwFlags & ITEM_ETHEREAL) != ethereal) ||
            ((reward.uniqueId >= 0 || reward.setId >= 0) &&
                data->dwFileIndex != static_cast<DWORD>(gear.identity)) || !PrepareRewardStack(item))
            return "native Bane roll changed identity, quality, level, flags or stack";
        return nullptr;
    };
    if (const char* error = create()) return reject(error);
    if (roll.sockets) {
        setNativeItemStat(item, STAT_SOCKETS, roll.sockets, 0);
        if (!(item->pItemData->dwFlags & ITEM_HASSOCKETS) ||
            D2COMMON_GetUnitStat(item, STAT_SOCKETS, 0) != roll.sockets)
            return reject("Bane base did not retain its socket count");
    } else if (roll.quality != 1 && (!runeword || roll.quality == 6)) {
        std::string error;
        bool replace = false;
        if (!RollBaneWss(game, item, bases, records, random, replace, error)) return reject(error);
        if (replace) {
            // usetype,rar is a fresh constructor, not a quality edit or a second slam.
            if (!RemoveRolledItem(game, player, item))
                return {{"ok", false}, {"error", "could not retire Bane WSS input"},
                    {"cleanup_uncertain", true}};
            reward.quality = 6;
            reward.setId = reward.uniqueId = -1;
            if (const char* reason = create()) return reject(reason);
        }
    }
    // Nameable governs the quest service, not the extended item save field.
    // All equipment here is non-compact, including rings and amulets.
    auto* name = reinterpret_cast<char*>(item->pItemData) + 0x4a;
    memcpy(name, memory.name.c_str(), memory.name.size() + 1);
    item->pItemData->dwFlags |= 0x01000000u;
    if (reward.setId >= 0 && static_cast<size_t>(reward.setId) < runSetPieces.size())
        runSetPieces.set(reward.setId);
    return {{"ok", true}};
}

void AwardBane(void* game, UnitAny* player, UnitAny* monster,
    const BaneMemory& memory, int itemLevel) {
    std::minstd_rand random(GetTickCount() ^ (monster->dwUnitId * 2246822519u));
    const auto& gear = memory.gear[std::uniform_int_distribution<unsigned>(0, 11)(random)];
    const int gold = memory.gold / 10;
    if (gold > 0) {
        const json result = DropRunMisc(game, player, monster, itemLevel, random(),
            "gld ", nullptr, nullptr, 2, false, gold);
        if (!result.value("ok", false)) {
            ReportRunDropFailure(game, player, result);
            if (result.value("cleanup_uncertain", false)) return;
        }
    }
    if (gear.code.empty()) return;
    const json result = DropBaneEquipment(game, player, monster, memory, gear, itemLevel, random);
    if (!result.value("ok", false)) ReportRunDropFailure(game, player, result);
}
