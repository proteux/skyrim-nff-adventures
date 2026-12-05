#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Catalog hairTint: ColorForm on ActorBase + NiOverride/material tint (keeps FaceGen hair).
    // FaceGen remesh only as last resort when soft path cannot run.
    // bypassGrace: portrait booth — skip post-load appearance write grace.
    void ApplyHairTint(RE::Actor* actor, FollowerState& state, bool bypassGrace = false);

    // Async Papyrus QueueNiNodeUpdate with FaceGen preprocessed heads briefly off.
    void RequestFaceGenRebuild(RE::Actor* actor);

    // Sync FaceGen-off remesh (DoReset3D). Prefer RequestFaceGenRebuild when head is still loading.
    void RefreshFaceGenAppearance(RE::Actor* actor);

    [[nodiscard]] bool ActorHasFaceGraph(RE::Actor* actor);
}
