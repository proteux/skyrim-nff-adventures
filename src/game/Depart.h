#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace RE {
    class Actor;
    class TESPackage;
}

namespace nffa::game {
    // Bound at data load from NFFAdventures.esp nffa_DepartTravel (0x880).
    void SetDepartTravelPackage(RE::TESPackage* pack);
    RE::TESPackage* DepartTravelPackage();

    // True when the actor can walk away near the player (same exterior worldspace, or same interior).
    bool CanDepartWalk(RE::Actor* actor);

    // Queue send-off jobs (door approach indoors, zone bearing outdoors). Package apply / park wait
    // until Magelight unpauses — call from Dispatch only (not board close/load).
    void BeginMissionDepart(const std::vector<std::uint32_t>& memberIds, std::string_view zone);

    // After UI unpauses: created Travel package (NearReference), PathTo nudge if stuck, then park.
    void TickDepart();

    // Drop walk jobs without parking (mission complete/recall handles the actor).
    void CancelDepart(std::uint32_t actorId);

    // Per member: if player is at that follower's NFF home, plop nearby; else teleport home.
    void BeginMissionReturn(const std::vector<std::uint32_t>& memberIds);

    // No-op (return is instant). Kept so Engine::Tick can call it symmetrically with TickDepart.
    void TickReturn();
}
