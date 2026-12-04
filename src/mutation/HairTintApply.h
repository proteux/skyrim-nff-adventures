#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Catalog hairTint: ColorForm on ActorBase + NiOverride/material tint (keeps FaceGen hair).
    // FaceGen remesh only as last resort when soft path cannot run.
    void ApplyHairTint(RE::Actor* actor, FollowerState& state);

    // Portrait clone: soft tint + mirror subject's live HairTint materials. Never FaceGen-remesh.
    void ApplyHairTintToClone(RE::Actor* subject, RE::Actor* clone, const FollowerState& state);

    // FaceGen preprocessed heads off + QueueNiNodeUpdate. For intentional HeadPart remeshes
    // (HairShift), not hair tint.
    void RefreshFaceGenAppearance(RE::Actor* actor);
}
