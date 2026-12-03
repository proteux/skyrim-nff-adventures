#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Catalog `eyes` keywords (blue/green/white/vampire): pick a matching kEyes HeadPart,
    // then soft-apply via Actor.SetEyeTexture (FaceGen-safe). Remesh only if HeadPart has no TNAM.
    void ApplyEyes(RE::Actor* actor, FollowerState& state);

    // Portrait clone: soft SetEyeTexture only — never remesh (keeps FaceGen hair).
    void ApplyEyesToClone(RE::Actor* clone, const FollowerState& state);
}
