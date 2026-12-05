#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Live vs booth safety knobs for catalog eyes apply.
    struct EyesApplyOpts {
        bool bypassGrace = false;     // skip post-load appearance write grace
        bool remeshFallback = true;   // ChangeHeadPart if HeadPart has no TextureSet
        bool restoreIfNone = true;    // clear mut eyes when no eyes keyword (false on booth —
                                      // preserves MTF tattoo eye glow)
    };

    // Catalog `eyes`: HeadPart soft SetEyeTexture for blue/green/white; WereReal/VampireReal use
    // curated TextureSets (orc_yellow / Dawnguard vamp) like Beast_Eye, plus emissive-only glow
    // (no tint / glow-map — those crash Community Shaders on FaceGen eyes).
    void ApplyEyes(RE::Actor* actor, FollowerState& state, EyesApplyOpts opts = {});

    // Portrait booth: mirror subject eye-node emissive (MTF tattoo glow etc.) onto the clone.
    void CopySubjectEyeGlowToClone(RE::Actor* subject, RE::Actor* clone);
}
