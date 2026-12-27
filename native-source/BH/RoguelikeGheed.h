#pragma once

#include "MerchantQuality.h"
#include <array>
#include <atomic>
#include <cstdint>

namespace RoguelikeGheed {
constexpr unsigned kVendor = static_cast<unsigned>(MerchantQuality::NpcClass::Gheed);
constexpr unsigned kPrice = 1000000;
constexpr unsigned kChoices = 5;
constexpr unsigned kSoldOut = (1u << kChoices) - 1;

// S14 checks the map first, then vendor 147. Extend only the refresh
// checks (draw, hit test, hotkey, controller hint and controller action).
constexpr unsigned kRefreshCalls[] = {0x2ed91b, 0x2ebbb1, 0x2bc6fe, 0x296e92, 0x299ff5};
constexpr bool RefreshCaller(std::uintptr_t returnRva) {
    for (unsigned call : kRefreshCalls)
        if (returnRva == call + 5) return true;
    return false;
}

constexpr unsigned TierCount(int depth) {
    return depth < 1 ? 0 : depth < 35 ? 1 : depth < 65 ? 2 : 3;
}

// Only GUIDs cross from the server to the client price thread. A slot stays
// live through failed purchases; the native successful-placement path retires it.
struct Quotes {
    std::array<std::atomic<std::uint32_t>, kChoices> ids{};

    void Clear() {
        for (auto& id : ids) id.store(0, std::memory_order_release);
    }
    int Find(std::uint32_t item) const {
        if (item)
            for (unsigned i = 0; i < kChoices; ++i)
                if (ids[i].load(std::memory_order_acquire) == item) return static_cast<int>(i);
        return -1;
    }
    void Consume(std::uint32_t item, unsigned& sold) {
        const int slot = Find(item);
        if (slot < 0) return;
        ids[slot].store(0, std::memory_order_release);
        sold |= 1u << slot;
    }
};

// Same eligibility as S14's named factory inputs. Reject disabled, event-only
// and out-of-range rows before considering any sibling base.
template<class Row>
bool Eligible(const Row& row) {
    return (row.dwUniqueItemFlags & 1) && row.dwRarity && row.wLvl && row.wLvl <= 99;
}

template<class Row, class Draw>
int SelectUnique(const Row* rows, unsigned count, std::uint32_t code, Draw draw) {
    int selected = -1;
    unsigned matches = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (rows[i].dwCode != code || !Eligible(rows[i])) continue;
        if (!matches || draw(matches + 1) == 0) selected = static_cast<int>(i);
        ++matches;
    }
    return selected;
}
} // namespace RoguelikeGheed
