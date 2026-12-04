#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Catalog `eyes` keywords (blue/green/white/yellow/vampire): pick a matching kEyes HeadPart,
    // then soft-apply via Actor.SetEyeTexture (FaceGen-safe). Remesh only if HeadPart has no TNAM.
    // VampireReal / WereReal (yellow) also get soft OwnEmit glow via NiOverride + material write.
    void ApplyEyes(RE::Actor* actor, FollowerState& state);

    // Portrait clone: soft SetEyeTexture (+ glow when vamp/were) — never remesh (keeps FaceGen hair).
    void ApplyEyesToClone(RE::Actor* clone, const FollowerState& state);
}
