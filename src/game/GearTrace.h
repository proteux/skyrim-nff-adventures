#pragma once

#include <cstdint>
#include <string_view>

// Finds out why a follower ends up wearing nothing. Debug builds only: writes NFFAdventures-gear.log
// next to NFFAdventures.log and keeps it across game launches. It never changes anyone's gear.
// How to read it: doc/TESTING.md, "Undressed followers".
namespace nffa::game {
#ifdef NFFADVENTURES_DEBUG
    // Call once the game data is loaded.
    void InitGearTrace();
    // Around loading a save, and after writing one.
    void GearTraceBeforeLoad();
    void GearTraceAudit(std::string_view when);
    // Log what they have on right now. Game thread only.
    void TraceGear(RE::Actor* actor, std::string_view when);
    // Armor marked as worn. Safe on the thread that is dressing them.
    int CountWornArmor(RE::TESObjectREFR* ref);
    // The engine asked to re-dress this NPC. kept: KeepGear skipped it.
    void TraceDress(RE::TESObjectREFR* ref, std::uint64_t callerId, const char* caller, bool kept, int wornBefore);
#else
    inline void InitGearTrace() {}
    inline void GearTraceBeforeLoad() {}
    inline void GearTraceAudit(std::string_view) {}
    inline void TraceGear(RE::Actor*, std::string_view) {}
#endif
}
