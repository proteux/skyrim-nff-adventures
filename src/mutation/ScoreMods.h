#pragma once

#include "mission/Types.h"
#include "mutation/State.h"

#include <string>
#include <vector>

namespace nffa::mutation {
    struct MemberMod {
        float powerMult = 1.0f;
        bool refuse = false;  // phobia hard-refuse this offer
    };

    // Per-member power multiplier / refuse from mutations + withdrawal.
    MemberMod MemberScoreMod(const FollowerState* state, mission::Family family, const std::vector<std::string>& offerTags,
        float nowGameDays);

    // Combine member mods + bond chemistry into a team power multiplier.
    float TeamPowerMultiplier(const Ledger& L, const std::vector<std::string>& memberKeys,
        const std::vector<MemberMod>& mods);
}
