#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Catalog hairTint: ColorForm on ActorBase + NiOverride/material tint (keeps FaceGen hair).
    // FaceGen remesh only as last resort when soft path cannot run.
    void ApplyHairTint(RE::Actor* actor, FollowerState& state);

    // Portrait clone: UpdateHairColor when FaceGen head exists. Returns false if head not ready yet
    // (caller should retry). Does not remesh while the face is still missing — that blocks FaceGen load.
    bool ApplyHairTintToClone(RE::Actor* subject, RE::Actor* clone, const FollowerState& state);

    // Async Papyrus QueueNiNodeUpdate with FaceGen preprocessed heads briefly off.
    void RequestFaceGenRebuild(RE::Actor* actor);

    // Sync FaceGen-off remesh (DoReset3D). Prefer RequestFaceGenRebuild when head is still loading.
    void RefreshFaceGenAppearance(RE::Actor* actor);

    [[nodiscard]] bool ActorHasFaceGraph(RE::Actor* actor);
}
