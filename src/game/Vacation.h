#pragma once

#include "mission/Inns.h"

#include <cstdint>
#include <vector>

namespace RE {
    class Actor;
}

namespace nffa::game {
    struct InnGuest {
        std::uint32_t actorId = 0;
        const mission::Inn* inn = nullptr;
    };

    // The inn the player is in, or nullptr.
    const mission::Inn* PlayerInn();

    // Moves a follower to an inn and gives them the sandbox package that keeps them there (NFF's home package
    // would walk them home). False, with nothing done, when it can't: no free slot, or the marker is missing.
    bool SendToInn(RE::Actor* actor, const mission::Inn& inn);

    // Engine::Tick, with everyone who should be at an inn now. Lets everyone else go, gives back what a load
    // dropped, and moves strays back while nobody can see it.
    void SyncInnGuests(const std::vector<InnGuest>& guests);
}
