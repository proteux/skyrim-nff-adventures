#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace RE {
    class Actor;
    class TESPackage;
    class TESQuest;
}

namespace nffa::game {
    // Bound at data load from NFFAdventures.esp (nffa_DepartTravel 0x880, nffa_DepartQuest 0x881).
    void SetDepartTravelPackage(RE::TESPackage* pack);
    RE::TESPackage* DepartTravelPackage();
    void SetDepartQuest(RE::TESQuest* quest);
    RE::TESQuest* DepartQuest();

    // True when the actor can walk away near the player (same exterior worldspace, or same interior).
    bool CanDepartWalk(RE::Actor* actor);

    // Queue send-off: ForceRef into high-priority depart aliases + linked-ref Travel pack.
    // Call from Dispatch only (not board close/load).
    void BeginMissionDepart(const std::vector<std::uint32_t>& memberIds, std::string_view zone);

    // After UI unpauses: fill aliases / EvaluatePackage; park on arrive or timeout.
    // Also empties alias slots no walk owns, so returned followers get their own packages back.
    void TickDepart();

    // Drop walk jobs without parking (mission complete/recall handles the actor).
    void CancelDepart(std::uint32_t actorId);

    // Per member: NFF home marker when assigned, else near-player warp.
    void BeginMissionReturn(const std::vector<std::uint32_t>& memberIds);

    // Return is instant; this only logs the package returned followers ended up on.
    void TickReturn();
}
