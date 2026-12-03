#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace RE {
    class Actor;
}

namespace nffa::game {
    // True when the actor can do a short exterior PathTo send-off near the player.
    bool CanDepartWalk(RE::Actor* actor);

    // Nearby exterior: PathTo toward zone bearing then park on Tick. Otherwise ParkActor now.
    void BeginMissionDepart(const std::vector<std::uint32_t>& memberIds, std::string_view zone);

    // Hold the send-off until FlushPendingDeparts (board close) so the player can watch them leave.
    void QueueMissionDepart(const std::vector<std::uint32_t>& memberIds, std::string_view zone);
    void FlushPendingDeparts();

    // Finish walks that arrived / timed out / unloaded. Call from Engine::Tick.
    void TickDepart();

    // Drop walk jobs without parking (mission complete/recall handles the actor).
    void CancelDepart(std::uint32_t actorId);

    // Per member: if player is at that follower's NFF home, plop nearby; else teleport home.
    void BeginMissionReturn(const std::vector<std::uint32_t>& memberIds);

    // No-op (return is instant). Kept so Engine::Tick can call it symmetrically with TickDepart.
    void TickReturn();
}
