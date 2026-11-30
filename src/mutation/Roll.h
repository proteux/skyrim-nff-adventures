#pragma once

#include "mutation/Catalog.h"
#include "mutation/State.h"

#include <string>
#include <vector>

namespace nffa::mutation {
    struct RollResult {
        std::vector<MutId> applied;  // newly added this roll
        std::string reportFragment;
    };

    // Pick up to ctx.maxMuts mutations for one follower; mutates state.
    RollResult RollForFollower(FollowerState& state, const RollContext& ctx);

    // Trophy / damage gear stubs attached when those muts are added.
    void AttachGearForMut(FollowerState& state, MutId id, int tier, std::uint32_t seed);
}
