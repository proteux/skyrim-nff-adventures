#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Probe Override after BodyMorph; BodyMorph keeps working if this fails.
    void InitOverrideApi();
    bool OverrideReady();

    // Suspend Papyrus/SKEE overlay writes during PostLoad (resolve state only, queue flush).
    void SetOverlayWritesAllowed(bool allowed);

    // Resolve soft-map paths/slots into state.overlays and write textures via Papyrus NiOverride.
    // Skips cleanly when Override/SKEE missing or textures absent. Defers when 3D not loaded / writes suspended.
    void ApplyOverlays(RE::Actor* actor, FollowerState& state);

    // Write stored overlay assignments onto another actor (portrait clone) without mutating state.
    void ApplyOverlaysToClone(RE::Actor* clone, const FollowerState& state);

    // Flush actors that were deferred until 3D was ready.
    void FlushDeferredOverlays(Ledger& ledger);

    // Queue / clear deferred form ids (used by activate + tick).
    void NoteOverlayDeferred(std::uint32_t formId);
}
