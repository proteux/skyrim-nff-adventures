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
    void AttachGearForMut(FollowerState& state, MutId id, int tier, std::uint32_t seed,
        const std::vector<std::uint32_t>& cursedTaken = {});

    // Every cursed weapon handed out so far, wherever it is now.
    std::vector<std::uint32_t> CursedTaken(const Ledger& ledger);
    // One that nobody was given yet, from this tier or below when there is one. 0 when all are out.
    std::uint32_t PickCursedWeapon(int tier, std::uint32_t seed, const std::vector<std::uint32_t>& taken);
}
