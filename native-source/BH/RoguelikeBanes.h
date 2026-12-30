#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <random>
#include <string>
#include <vector>

namespace RoguelikeBanes {
inline void ShowOwner(wchar_t* name, std::size_t capacity, const char* owner) {
    if (!*name || !*owner) return;
    wchar_t prefix[19]{};
    std::size_t n = 0;
    while (n < 16 && owner[n]) {
        if (owner[n] < 32 || owner[n] > 126) return;
        prefix[n] = owner[n];
        ++n;
    }
    if (n == 16) return;
    prefix[n++] = L'\'';
    if (std::wcsstr(name, prefix)) return;
    if (prefix[n - 2] != L's' && prefix[n - 2] != L'S') prefix[n++] = L's';
    prefix[n++] = L' ';
    const auto length = std::wcslen(name);
    if (length + n >= capacity) return;
    std::wmemmove(name + n, name, length + 1);
    std::wmemcpy(name, prefix, n);
}
struct BaneGear {
    std::string code;
    int quality = 0;
    int identity = -1;
    bool ethereal = false;
    std::vector<std::string> runes;
};
struct BaneMemory {
    std::string name;
    int hero = 0, level = 0, depth = 0, killer = 403, gold = 0;
    std::array<BaneGear, 12> gear{};
};
struct BaneSelection {
    std::array<std::size_t, 3> indices{};
    unsigned count = 0;
    int firstDepth = 0;
    std::string generation;
};

// Only a contiguous sequence of skipped floors can defer a memory. A combat
// visit consumes the entire interval, including memories not drawn this time.
inline int FirstDepth(int depth, int previousDepth, bool previousCombat, int previousFirst) {
    if (previousCombat || previousDepth != depth - 1 || previousFirst <= 0) return depth;
    return previousFirst;
}

inline unsigned Count(const std::vector<BaneMemory>& pool, int first, int last) {
    unsigned count = 0;
    for (const auto& memory : pool)
        if (memory.depth >= first && memory.depth <= last && ++count == 3) break;
    return count;
}

// Reservoir sampling gives every death (not every depth or character) the
// same chance, without copying the history or allocating a candidate list.
template<class Random>
BaneSelection Draw(const std::vector<BaneMemory>& pool, int first, int last, Random& random) {
    BaneSelection selected;
    selected.firstDepth = first;
    std::size_t eligible = 0;
    for (std::size_t index = 0; index < pool.size(); ++index) {
        if (pool[index].depth < first || pool[index].depth > last) continue;
        const auto slot = eligible < selected.indices.size() ? eligible :
            std::uniform_int_distribution<std::size_t>(0, eligible)(random);
        ++eligible;
        if (slot < selected.indices.size()) selected.indices[slot] = index;
    }
    selected.count = static_cast<unsigned>(eligible < selected.indices.size() ? eligible : selected.indices.size());
    return selected;
}
} // namespace RoguelikeBanes
