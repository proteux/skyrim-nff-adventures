#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Soft kEyes HeadPart swap from catalog `eyes` keywords (blue/green/white/vampire).
    // Skip if no ValidRaces match. Most recent eyes mut wins; restore when none remain.
    void ApplyEyes(RE::Actor* actor, FollowerState& state);

    // Portrait clone: write stored chosen eyes without mutating state.
    void ApplyEyesToClone(RE::Actor* clone, const FollowerState& state);
}
