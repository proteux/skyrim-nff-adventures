#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace RE {
    class Actor;
}

namespace nffa::game {
    // True when the actor can PathTo away near the player (same exterior worldspace, or same interior).
    bool CanDepartWalk(RE::Actor* actor);

    // Queue send-off jobs (door approach indoors, zone bearing outdoors). PathTo/Park wait until
    // Magelight unpauses — Call from Dispatch only (not board close/load).
    void BeginMissionDepart(const std::vector<std::uint32_t>& memberIds, std::string_view zone);

    // After UI unpauses: at most 2 PathTos at once (queue the rest), repath vs NFF sandbox, park. Engine::Tick.
    void TickDepart();

    // Drop walk jobs without parking (mission complete/recall handles the actor).
    void CancelDepart(std::uint32_t actorId);

    // Per member: if player is at that follower's NFF home, plop nearby; else teleport home.
    void BeginMissionReturn(const std::vector<std::uint32_t>& memberIds);

    // No-op (return is instant). Kept so Engine::Tick can call it symmetrically with TickDepart.
    void TickReturn();
}
