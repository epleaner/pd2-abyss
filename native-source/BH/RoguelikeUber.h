#pragma once

namespace RoguelikeUber {
#ifdef _MSC_VER
// Pinned S14 server game difficulty. Only synchronous native callbacks run
// in this scope. Restore the prior byte even for nested calls or SEH exits.
template<class Function, class... Args>
auto OnHell(void* game, Function fn, Args... args) -> decltype(fn(args...)) {
    auto* difficulty = static_cast<unsigned char*>(game) + 0x6D;
    const unsigned char saved = *difficulty;
    __try {
        *difficulty = 2;
        return fn(args...);
    } __finally {
        *difficulty = saved;
    }
}
#endif

// S14 MonStats hcIdx. Each mini has its own arena; the other multi-boss
// fights can be identified by any of their participating roots.
enum class Encounter { None, Izual, Lilith, Duriel, Ancients, Tristram, DiabloClone, Lucion, Rathma };

constexpr Encounter Classify(int classId) noexcept {
    switch (classId) {
    case 706: return Encounter::Izual;
    case 707: return Encounter::Lilith;
    case 708: return Encounter::Duriel;
    case 989: case 990: case 991: return Encounter::Ancients;
    case 704: case 705: case 709: return Encounter::Tristram;
    case 789: return Encounter::DiabloClone;
    case 1112: return Encounter::Lucion;
    // S14 uses the BoneClone and PoisonClone rows for the actual Void pair.
    case 933: case 934: case 935: case 936: return Encounter::Rathma;
    default: return Encounter::None;
    }
}

} // namespace RoguelikeUber
