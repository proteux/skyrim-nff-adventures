#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Soft ActorBase hair ColorForm swap for catalog hairTint muts. Restore on clear.
    void ApplyHairTint(RE::Actor* actor, FollowerState& state);

    // Portrait clone: write active tint without mutating state / original capture.
    void ApplyHairTintToClone(RE::Actor* clone, const FollowerState& state);
}
