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

    // Finish walks that arrived / timed out / unloaded. Call from Engine::Tick.
    void TickDepart();

    // Drop walk jobs without parking (mission complete/recall handles the actor).
    void CancelDepart(std::uint32_t actorId);
}
