#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Catalog `eyes`: HeadPart soft SetEyeTexture for blue/green/white; WereReal/VampireReal use
    // curated TextureSets (orc_yellow / Dawnguard vamp) like Beast_Eye, plus emissive-only glow
    // (no tint / glow-map — those crash Community Shaders on FaceGen eyes).
    void ApplyEyes(RE::Actor* actor, FollowerState& state);

    // Portrait clone: soft SetEyeTexture (+ emissive glow when vamp/were) — never remesh.
    void ApplyEyesToClone(RE::Actor* clone, const FollowerState& state);

    // Portrait booth: mirror subject eye-node emissive (MTF tattoo glow etc.) onto the clone.
    void CopySubjectEyeGlowToClone(RE::Actor* subject, RE::Actor* clone);
}
