#pragma once

#include "RoguelikeAffixes.h"
#include "RoguelikeProgression.h"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <string_view>

namespace RoguelikePortalLabels {
inline constexpr wchar_t ForgeZoneName[] = L"Altar of Rememberance";

enum class Kind { Monster, Boss, Merchant, Shrine, Chest, TownEntry, Resume, Forge, Armory, EvilUrns, Imbue, Malus, TreasureFallen };
enum class Unit { None, Number, Percent };

struct Request {
    Kind kind = Kind::Monster;
    RoguelikeAffixes::Quality quality = RoguelikeAffixes::Quality::Normal;
    const wchar_t* monsterName = nullptr;
    const wchar_t* monsterPrefix = nullptr;
    const wchar_t* monsterSuffix = nullptr;
    int density = 0;
    int depth = 1;
    std::uint64_t mapTiles = 0;
    std::string_view layout;
    unsigned extraEnemies = 0;
    unsigned immunities = 0;
    const RoguelikeAffixes::NativeStat* stats = nullptr;
    unsigned statCount = 0;
    const wchar_t* reward = nullptr;
    RoguelikeLoot::RewardFocus focus = RoguelikeLoot::RewardFocus::Equipment;
    unsigned rewardBonusBP = 0;
    const wchar_t* forgeOutcome = nullptr;
    int bossClassId = -1;
    bool uber = false;
    bool waypoint = false;
    bool twin = false;
    const wchar_t* company = nullptr;
    const wchar_t* reinforcement = nullptr;
    unsigned haunted = 0;
};

struct StatEffect {
    unsigned mapStat;
    const wchar_t* prefix;
    const wchar_t* suffix;
    Unit unit;
};

// S14 Patch #2 ItemStatCost retains the mapped S13 stat IDs and names.
// Numeric values are native stat IDs, not Properties.txt row IDs.
// Categorical properties have no display value and keep native wording.
inline constexpr StatEffect kStatEffects[] = {
    {370, L"Magic Find ", L"", Unit::Percent},
    {371, L"Gold Find ", L"", Unit::Percent},
    {373, L"Monster XP ", L"", Unit::Percent},
    {374, L"Area level ", L"", Unit::Number},
    {388, L"Monsters have ", L" to Fire Skill Damage", Unit::Percent},
    {389, L"Monsters have ", L" to Lightning Skill Damage", Unit::Percent},
    {390, L"Monsters have ", L" to Cold Skill Damage", Unit::Percent},
    {391, L"Monsters have ", L" to Poison Skill Damage", Unit::Percent},
    {392, L"Monsters have ", L" Increased Attack Speed", Unit::Percent},
    {393, L"Monsters have ", L" Faster Cast Rate", Unit::Percent},
    {394, L"Monsters have ", L" Attack Rating", Unit::Percent},
    {395, L"Monsters have ", L" Defense", Unit::Percent},
    {396, L"Monsters have ", L" Cold Absorb", Unit::Percent},
    {397, L"Monsters have ", L" Magic Absorb", Unit::Percent},
    {398, L"Monsters have ", L" Lightning Absorb", Unit::Percent},
    {399, L"Monsters have ", L" Fire Absorb", Unit::Percent},
    {400, L"Monsters have ", L" Reduced Physical Damage", Unit::Number},
    {401, L"Monsters have ", L" increased Velocity", Unit::Percent},
    {402, L"Monsters have ", L" Life Regeneration", Unit::Number},
    {403, L"Monsters have ", L" Life Leech", Unit::Percent},
    {404, L"Monsters have ", L" Faster Hit Recovery", Unit::Percent},
    {405, L"Monsters have ", L" Increased Maximum Life", Unit::Percent},
    {406, L"Monsters have ", L" Chance to Pierce", Unit::Percent},
    {407, L"Monsters have ", L" Chance of Open Wounds", Unit::Percent},
    {408, L"Monsters have ", L" Chance of Crushing Blow", Unit::Percent},
    {409, L"Monsters have ", L" Curse Duration Reduction", Unit::Percent},
    {410, L"Players have ", L" Defense", Unit::Percent},
    {411, L"Players have ", L" Faster Hit Recovery", Unit::Percent},
    {412, L"Players have ", L" Chance to Block", Unit::Percent},
    {413, L"Players have ", L" Life Regeneration", Unit::Number},
    {426, L"Monsters have ", L" Enhanced Physical Damage", Unit::Percent},
    {427, L"Melee Attacks Deal Splash Damage", L"", Unit::None},
    {428, L"Players have ", L" Fire Resistance", Unit::Percent},
    {429, L"Players have ", L" Lightning Resistance", Unit::Percent},
    {430, L"Players have ", L" Cold Resistance", Unit::Percent},
    {431, L"Players have ", L" Poison Resistance", Unit::Percent},
    {432, L"Monsters deal ", L" of Physical Damage as Extra Lightning Damage", Unit::Percent},
    {433, L"Monsters deal ", L" of Physical Damage as Extra Cold Damage", Unit::Percent},
    {434, L"Monsters deal ", L" of Physical Damage as Extra Fire Damage", Unit::Percent},
    {435, L"Monsters deal ", L" of Physical Damage as Extra Poison Damage over 5 Seconds", Unit::Percent},
    {436, L"Monsters deal ", L" of Physical Damage as Extra Magic Damage", Unit::Percent},
    {437, L"Map contains Stygian Dolls", L"", Unit::None},
    {438, L"Map contains Succubus Witches", L"", Unit::None},
    {439, L"Map contains Vampire Lords", L"", Unit::None},
    {440, L"Map contains Hell Bovines", L"", Unit::None},
    {441, L"Map contains Reanimated Horde", L"", Unit::None},
    {442, L"Map contains Ghosts", L"", Unit::None},
    {470, L"Map contains Burning Souls", L"", Unit::None},
    {471, L"Map contains Fetishes", L"", Unit::None},
    {498, L"Map contains an additional boss", L"", Unit::None},
    {499, L"Map contains Minions of Destruction", L"", Unit::None},
};

inline const StatEffect* FindStatEffect(unsigned mapStat) {
    for (const StatEffect& effect : kStatEffects)
        if (effect.mapStat == mapStat) return &effect;
    return nullptr;
}

inline bool AppendText(wchar_t* output, std::size_t capacity,
    std::size_t& length, const wchar_t* text) {
    if (!text) return false;
    while (*text) {
        if (length + 1 >= capacity) return false;
        output[length++] = *text++;
    }
    output[length] = L'\0';
    return true;
}

inline bool AppendChar(wchar_t* output, std::size_t capacity,
    std::size_t& length, wchar_t value) {
    if (length + 1 >= capacity) return false;
    output[length++] = value;
    output[length] = L'\0';
    return true;
}

inline bool AppendColor(wchar_t* output, std::size_t capacity,
    std::size_t& length, wchar_t color) {
    const wchar_t token[] = {static_cast<wchar_t>(0x00ff), L'c', color, L'\0'};
    return AppendText(output, capacity, length, token);
}

inline bool IsColorCode(wchar_t value) {
    return (value >= L'0' && value <= L'9') || value == L';';
}

inline bool AppendPlainName(wchar_t* output, std::size_t capacity,
    std::size_t& length, const wchar_t* name) {
    if (!name) return false;
    for (std::size_t index = 0; name[index];) {
        if (name[index] == static_cast<wchar_t>(0x00ff) &&
            name[index + 1] == L'c' && IsColorCode(name[index + 2])) {
            index += 3;
            continue;
        }
        if (!AppendChar(output, capacity, length, name[index++])) return false;
    }
    return true;
}
inline bool AppendOptionalMonsterPrefix(wchar_t* output,
    std::size_t capacity, std::size_t& length, const wchar_t* prefix) {
    if (!prefix || !prefix[0]) return true;
    return AppendPlainName(output, capacity, length, prefix) &&
        AppendChar(output, capacity, length, L' ');
}

inline bool StartsWithOfPhrase(const wchar_t* suffix) {
    if (!suffix || !suffix[0]) return false;
    if (suffix[0] != L'o' && suffix[0] != L'O') return false;
    if (suffix[1] != L'f' && suffix[1] != L'F') return false;
    return !suffix[2] || suffix[2] == L' ' || suffix[2] == L'\t';
}

inline bool AppendOptionalMonsterSuffix(wchar_t* output,
    std::size_t capacity, std::size_t& length, const wchar_t* suffix) {
    if (!suffix || !suffix[0]) return true;
    const wchar_t* separator = StartsWithOfPhrase(suffix) ? L" " : L" of ";
    if (!AppendText(output, capacity, length, separator)) return false;
    return AppendPlainName(output, capacity, length, suffix);
}

inline bool AppendMonsterName(wchar_t* output, std::size_t capacity,
    std::size_t& length, const Request& request) {
    const bool showAffixes = request.kind == Kind::Monster &&
        request.quality != RoguelikeAffixes::Quality::Normal;
    if (showAffixes && !AppendOptionalMonsterPrefix(
            output, capacity, length, request.monsterPrefix)) return false;
    if (!AppendPlainName(output, capacity, length, request.monsterName)) return false;
    if (showAffixes && !AppendOptionalMonsterSuffix(
            output, capacity, length, request.monsterSuffix)) return false;
    return true;
}

inline bool AppendSignedValue(wchar_t* output, std::size_t capacity,
    std::size_t& length, int value, Unit unit) {
    if (length >= capacity || unit == Unit::None) return false;
    const wchar_t* format = unit == Unit::Percent ? L"%+d%%" : L"%+d";
    const int written = std::swprintf(output + length, capacity - length,
        format, value);
    if (written < 0 || static_cast<std::size_t>(written) >= capacity - length)
        return false;
    length += static_cast<std::size_t>(written);
    return true;
}

inline bool AppendEffect(wchar_t* output, std::size_t capacity,
    std::size_t& length, const RoguelikeAffixes::NativeStat& stat) {
    const StatEffect* effect = FindStatEffect(stat.mapStat);
    if (!effect || !AppendChar(output, capacity, length, L'\n') ||
        !AppendText(output, capacity, length, effect->prefix)) return false;
    if (effect->unit != Unit::None &&
        !AppendSignedValue(output, capacity, length, stat.value, effect->unit))
        return false;
    return AppendText(output, capacity, length, effect->suffix);
}

inline bool AppendRewardBonus(wchar_t* output, std::size_t capacity,
    std::size_t& length, const Request& request) {
    if (!request.rewardBonusBP) return true;
    using Focus = RoguelikeLoot::RewardFocus;
    const wchar_t* label = nullptr;
    switch (request.focus) {
    case Focus::Equipment: label = L"Rare gear chance"; break;
    case Focus::Socketables: label = L"Extra rune chance per kill"; break;
    case Focus::Unique: label = L"Unique drop chance"; break;
    case Focus::Set: label = L"Set drop chance"; break;
    case Focus::Jewelry: label = L"Jewelry drop chance"; break;
    case Focus::Charms: label = L"Charm drop chance"; break;
    default: return false;
    }
    if (length >= capacity) return false;
    const unsigned bp = request.rewardBonusBP;
    const int written = std::swprintf(output + length, capacity - length,
        L"\n%ls +%u.%02u%%", label, bp / 100, bp % 100);
    if (written < 0 || static_cast<std::size_t>(written) >= capacity - length)
        return false;
    length += static_cast<std::size_t>(written);
    return true;
}

inline wchar_t QualityColor(RoguelikeAffixes::Quality quality) {
    switch (quality) {
    case RoguelikeAffixes::Quality::Normal: return L'0';
    case RoguelikeAffixes::Quality::Magic: return L'3';
    case RoguelikeAffixes::Quality::Rare: return L'9';
    }
    return L'\0';
}

inline bool AppendColoredLabel(wchar_t* output, std::size_t capacity,
    std::size_t& length, wchar_t color, const wchar_t* label) {
    return AppendColor(output, capacity, length, color) &&
        AppendText(output, capacity, length, label) &&
        AppendColor(output, capacity, length, L'0');
}

constexpr bool IsNonLargeMap(std::uint64_t tiles) noexcept {
    return tiles > 0 && tiles <= 700;
}
constexpr bool IsSparseDensity(int density) noexcept {
    return density < 600;
}

inline const wchar_t* MapSize(std::uint64_t tiles) {
    if (tiles <= 144) return L"Tiny";
    if (tiles <= 400) return L"Small";
    if (tiles <= 700) return L"Medium";
    return L"Large";
}

// Typical initial population at density 2000, fitted to S14 whole-area
// censuses. Equal-sized presets can have very different spawnable surfaces.
struct PopulationBand { double low, high; };
inline PopulationBand PopulationAt2000(std::string_view file, std::uint64_t tiles) {
    if (file == "RogueTower13.ds1") return {8, 16};
    if (file == "RogC-countess.ds1" || file == "RogC-imperial.ds1" ||
        (tiles > 64 && tiles <= 144)) return {0, 0}; // Usually the minimum fill.
    if (file == "RogC-cave.ds1" || file == "RogC-cavetwo.ds1" ||
        file == "RogHeart.ds1") return {44, 64};
    if (file == "RogC-cavefive.ds1" || file.substr(0, 10) == "RogC-chaos") return {15, 26};
    if (file == "RogTombE.ds1" || file == "RogC-tombtheme.ds1") return {6, 10};
    if (file == "RogC-arreattop.ds1") return {36, 64};
    if (file == "RogC-courtyard.ds1") return {14, 40};
    if (tiles <= 304 || file == "RogC-sewer.ds1") return {12, 21};
    return {tiles * 0.030, tiles * 0.075};
}

inline bool AppendImmunities(wchar_t* output, std::size_t capacity,
    std::size_t& length, unsigned mask) {
    if (!mask) return true;
    // S14 D2Client +D34EC: stat order and color indices from monster hover.
    constexpr wchar_t colors[] = L"481932";
    constexpr const wchar_t* names[] = {L"Physical", L"Magic", L"Fire", L"Lightning", L"Cold", L"Poison"};
    bool first = true;
    for (unsigned i = 0; i < 6; ++i) {
        if (!(mask & (1u << i))) continue;
        if (!AppendText(output, capacity, length, first ? L"Immunities: " : L", ") ||
            !AppendColoredLabel(output, capacity, length, colors[i], names[i])) return false;
        first = false;
    }
    return AppendChar(output, capacity, length, L'\n');
}

inline bool AppendMonsterArea(wchar_t* output, std::size_t capacity,
    std::size_t& length, const Request& request) {
    if (request.mapTiles &&
        (!AppendText(output, capacity, length, MapSize(request.mapTiles)) ||
         !AppendChar(output, capacity, length, L' '))) return false;
    if (!AppendText(output, capacity, length, L"Area")) return false;
    if (!request.mapTiles || request.density <= 0) return true;

    const auto band = PopulationAt2000(request.layout, request.mapTiles);
    const double scale = std::pow(request.density / 2000.0, 0.75);
    const unsigned minimum = RoguelikeProgression::MinimumPackAtDepth(request.depth);
    const unsigned low = (std::max)(minimum, static_cast<unsigned>(std::floor(band.low * scale)));
    const unsigned high = (std::max)(minimum + 2, static_cast<unsigned>(std::ceil(band.high * scale)));
    const int written = std::swprintf(output + length, capacity - length,
        L" (~%u-%u enemies)", low + request.extraEnemies, high + request.extraEnemies);
    if (written < 0 || static_cast<std::size_t>(written) >= capacity - length)
        return false;
    length += static_cast<std::size_t>(written);
    return true;
}

// S14 Patch #2: Canight spawns Madness and Hysteria, both with Immune Passive.
constexpr bool IsImmuneWispEncounter(int bossClassId) noexcept {
    return bossClassId == 743 || bossClassId == 744 || bossClassId == 799;
}

inline bool Format(const Request& request, wchar_t* output,
    std::size_t capacity) {
    if (!output || !capacity) return false;
    output[0] = L'\0';
    std::size_t length = 0;
    const auto fail = [&]() {
        output[0] = L'\0';
        return false;
    };
    switch (request.kind) {
    case Kind::Forge:
        if (!AppendColoredLabel(output, capacity, length, request.forgeOutcome ? L'4' : L'3',
                request.forgeOutcome ? L"Forgotton Inscription" : ForgeZoneName))
            return fail();
        if (request.forgeOutcome &&
            (!AppendChar(output, capacity, length, L'\n') ||
             !AppendColoredLabel(output, capacity, length, L'3',
                request.forgeOutcome))) return fail();
        return true;
    case Kind::Merchant:
        return AppendColoredLabel(output, capacity, length, L'2', L"Market") || fail();
    case Kind::Shrine:
        return AppendColoredLabel(output, capacity, length, L';', L"Sanctuary") || fail();
    case Kind::Chest:
        return AppendColoredLabel(output, capacity, length, L'8', L"Treasure") || fail();
    case Kind::Malus:
        return AppendColoredLabel(output, capacity, length, L'4', L"Horadric Malus") || fail();
    case Kind::TreasureFallen:
        return AppendColoredLabel(output, capacity, length, L'8', L"Treasure Fallen") || fail();
    case Kind::Imbue:
        return AppendColoredLabel(output, capacity, length, L'9', L"Hellforge") || fail();
    case Kind::Armory:
        return AppendColoredLabel(output, capacity, length, L'9', L"Armory") || fail();
    case Kind::EvilUrns:
        return AppendColoredLabel(output, capacity, length, L'1', L"Evil Urns") || fail();
    case Kind::TownEntry:
    case Kind::Resume:
    case Kind::Monster:
    case Kind::Boss:
        break;
    default:
        return fail();
    }

    // The client renders newline-separated object-label lines bottom-to-top.
    if (request.haunted) {
        constexpr const wchar_t* labels[] = {L"Haunted", L"Haunted (2)", L"Haunted (3)"};
        if (request.haunted > 3 ||
            !AppendColoredLabel(output, capacity, length, L'1', labels[request.haunted - 1]) ||
            !AppendChar(output, capacity, length, L'\n')) return fail();
    }
    if (request.kind == Kind::TownEntry || request.kind == Kind::Resume)
        return AppendColoredLabel(output, capacity, length, L'1',
            request.kind == Kind::TownEntry ? L"Enter the Abyss" : L"Return to the Abyss") || fail();
    const wchar_t monsterColor = request.uber ? L';' : request.kind == Kind::Boss ? L'4' :
        QualityColor(request.quality);
    if (!monsterColor) return fail();

    if (request.kind == Kind::Boss && request.waypoint &&
        (!AppendColoredLabel(output, capacity, length, L'3', L"Waypoint") ||
         !AppendChar(output, capacity, length, L'\n'))) return fail();
    if (request.kind == Kind::Monster) {
        if ((request.statCount && !request.stats) || request.statCount > 48 ||
            !AppendText(output, capacity, length, L"Reward: ") ||
            !AppendText(output, capacity, length, request.reward) ||
            !AppendRewardBonus(output, capacity, length, request)) return fail();
        for (unsigned index = request.statCount; index > 0; --index) {
            const auto& stat = request.stats[index - 1];
            if (stat.mapStat == 372 || (stat.mapStat == 374 && stat.value <= 0)) continue;
            if (!AppendEffect(output, capacity, length, stat)) return fail();
        }
        if (!AppendChar(output, capacity, length, L'\n') ||
            !AppendMonsterArea(output, capacity, length, request) ||
            !AppendChar(output, capacity, length, L'\n')) return fail();
    }
    if (!AppendImmunities(output, capacity, length, request.immunities) ||
        !AppendColor(output, capacity, length, monsterColor) ||
        !AppendMonsterName(output, capacity, length, request) ||
        (IsImmuneWispEncounter(request.bossClassId) &&
            !AppendText(output, capacity, length, L", \u00ffc1Dangerous!")) ||
        (request.twin && !AppendText(output, capacity, length, L", \u00ffc1Twin")) ||
        (request.company && (!AppendText(output, capacity, length, L"\u00ffc4, ") ||
            !AppendText(output, capacity, length, request.company))) ||
        (request.reinforcement && (!AppendText(output, capacity, length, L", ") ||
            !AppendText(output, capacity, length, request.reinforcement))) ||
        !AppendColor(output, capacity, length, L'0')) return fail();
    return true;
}
} // namespace RoguelikePortalLabels
