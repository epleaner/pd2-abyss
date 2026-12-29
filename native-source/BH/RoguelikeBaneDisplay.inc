// The server owns the history. Only immutable display data crosses to the
// client; GUIDs expire on death, travel, and exit, before levels are recycled.
struct BaneLabel {
    DWORD id = 0;
    wchar_t title[40]{};
    wchar_t detail[48]{};
};
std::mutex baneLabelMutex;
std::array<BaneLabel, 3> baneLabels{};
std::atomic<bool> haveBaneLabels{false};
void ClearBaneLabels() {
    std::lock_guard<std::mutex> guard(baneLabelMutex);
    baneLabels = {};
    haveBaneLabels.store(false);
}
void ShowBane(DWORD id, const BaneMemory& memory) {
    static constexpr const wchar_t* classes[] = {L"Amazon", L"Sorceress", L"Necromancer",
        L"Paladin", L"Barbarian", L"Druid", L"Assassin"};
    std::lock_guard<std::mutex> guard(baneLabelMutex);
    for (auto& label : baneLabels) if (!label.id) {
        label.id = id;
        swprintf_s(label.title, L"\u00ffc1%hs's Bane\u00ffc0", memory.name.c_str());
        swprintf_s(label.detail, L"%ls, level %d", classes[memory.hero], memory.level);
        haveBaneLabels.store(true);
        return;
    }
}
void HideBane(DWORD id) {
    std::lock_guard<std::mutex> guard(baneLabelMutex);
    bool any = false;
    for (auto& label : baneLabels) {
        if (label.id == id) label = {};
        any |= label.id != 0;
    }
    haveBaneLabels.store(any);
}
wchar_t* BaneName(DWORD id) {
    if (!id || !haveBaneLabels.load()) return nullptr;
    std::lock_guard<std::mutex> guard(baneLabelMutex);
    for (const auto& label : baneLabels) if (label.id == id) {
        thread_local wchar_t title[40];
        wcscpy_s(title, label.title);
        return title;
    }
    return nullptr;
}

// D2GL's HD bar reads the monster name directly, bypassing GetUnitName.
// At this pinned S14 site ESI is the client unit and EDI is the candidate
// name. Substitute only the draw-local register, never the owned name buffer.
static_assert(offsetof(UnitAny, dwUnitId) == 0x0c);
void* originalBaneBar = nullptr;
__declspec(naked) void BaneBarName() {
    __asm {
        pushad
        push dword ptr [esi+0x0c]
        call BaneName
        add esp, 4
        test eax, eax
        jz stock
        mov [esp], eax
    stock:
        popad
        jmp dword ptr [originalBaneBar]
    }
}
// A distant spawn may not have a client unit when the server sends states.
// Use the stock receive-state handler once per live client unit. It owns
// fullsetgeneric's overlay selection, timing, and teardown.
using DrawOverlays = void (__stdcall*)(UnitAny*, DWORD, DWORD, DWORD, DWORD, DWORD);
DrawOverlays originalDrawOverlays = nullptr;
void* applyClientState = nullptr;
bool IsDisplayedBane(DWORD id) {
    if (!id || !haveBaneLabels.load()) return false;
    std::lock_guard<std::mutex> guard(baneLabelMutex);
    for (const auto& label : baneLabels) if (label.id == id) return true;
    return false;
}
void __stdcall DrawBaneOverlays(UnitAny* unit, DWORD light, DWORD before,
    DWORD x, DWORD y, DWORD offset) {
    if (before && unit && unit->dwType == UNIT_MONSTER && unit->pGfxInfo &&
        unit->dwMode != 0 && unit->dwMode != 12 && IsDisplayedBane(unit->dwUnitId) &&
        !D2COMMON_GetUnitState(unit, 175)) {
        __asm {
            push 175
            mov eax, unit
            call dword ptr [applyClientState]
        }
    }
    originalDrawOverlays(unit, light, before, x, y, offset);
}
// S14 overlay draw: the cell context carries the overlay index at +0x14.
// Supply a private translation only for this unit's AuraFanatic draw.
void* originalBaneAura = nullptr;
void __fastcall TintBaneAura(UnitAny* owner, DWORD* draw) {
    if (!haveBaneLabels.load() || owner->dwType != UNIT_MONSTER ||
        reinterpret_cast<const DWORD*>(draw[0])[5] != 25) return;
    if (IsDisplayedBane(owner->dwUnitId)) {
        // Deep blood: AuraFanatic indices grouped by their nearest Act I
        // shade, not index order. v = min(luma / 165, 1)^1.15; RGB = (182v, 5v³, 5v²).
        static constexpr auto blood = [] {
            std::array<BYTE, 256> colors{};
            colors[15] = 33;
            colors[2] = colors[16] = colors[36] = colors[37] = colors[39] = 34;
            colors[42] = 35;
            colors[3] = colors[4] = colors[18] = colors[46] = colors[50] = 1;
            colors[6] = 44;
            colors[7] = 49;
            colors[24] = colors[26] = colors[68] = 5;
            colors[13] = colors[83] = colors[90] = colors[126] = 8;
            colors[14] = colors[97] = 10;
            return colors;
        }();
        draw[5] = reinterpret_cast<DWORD>(blood.data());
        return;
    }
}
__declspec(naked) void BaneAuraDraw() {
    __asm {
        mov ecx, [ebp+8]
        mov edx, esp
        call TintBaneAura
        jmp dword ptr [originalBaneAura]
    }
}
void* BaneBarSite() {
    auto* glide = reinterpret_cast<BYTE*>(GetModuleHandleA("glide3x.dll"));
    if (!glide) return nullptr;
    constexpr BYTE signature[] = {0x8b,0x46,0x14,0x8b,0x78,0x2c,0x89,0x7d,0xe8,0x85,0xff,0x74,0x16};
    auto* site = glide + 0x723a3;
    return Readable(site, sizeof(signature)) && !memcmp(site, signature, sizeof(signature)) ? site + 6 : nullptr;
}
