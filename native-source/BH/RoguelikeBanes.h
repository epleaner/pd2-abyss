#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace RoguelikeBanes {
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
