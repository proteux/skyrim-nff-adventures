#pragma once

#include "mission/Types.h"
#include "mutation/State.h"

#include <string>
#include <vector>

namespace nffa::mutation {
    struct ModReason {
        MutId id = MutId::None;  // None = withdrawal
        float mult = 1.0f;
    };

    struct MemberMod {
        float powerMult = 1.0f;
        bool refuse = false;  // phobia hard-refuse this offer
        bool capped = false;  // the reasons multiply past the allowed range
        std::vector<ModReason> reasons;  // what moved the factor; only the phobia when refuse
    };

    // Per-member power multiplier / refuse from mutations + withdrawal.
    MemberMod MemberScoreMod(const FollowerState* state, mission::Family family, const std::vector<std::string>& offerTags,
        float nowGameDays);

    // What the mod does to that member's own Power. Bonds are separate: BondTeamMultiplier.
    float MemberPowerFactor(const MemberMod& mod);
}
