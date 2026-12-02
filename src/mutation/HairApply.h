#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Soft HeadPart hair-style swap for HairShift. Mesh replace + reapply; skip if no alternate.
    void ApplyHair(RE::Actor* actor, FollowerState& state);

    // Portrait clone: write stored chosen hair without mutating state.
    void ApplyHairToClone(RE::Actor* clone, const FollowerState& state);
}
