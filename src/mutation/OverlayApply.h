#pragma once

#include "mutation/SKEEOverlay.h"
#include "mutation/State.h"

namespace nffa::mutation {
    void InitOverrideApi();
    // relPath is under Data/Textures. Finds loose files and ones packed in a BSA.
    bool OverlayTextureExists(std::string_view relPath);
    // Call at kDataLoaded. BSAs aren't mounted before that, so only loose files are checked until then.
    void NoteArchivesMounted();
    bool OverrideReady();
    // nullptr when Override missing or only v1 (hair tint needs wrapper ABI AddNodeOverride).
    skee::IOverrideInterface* GetOverrideApi();

    // Post-load: block NiOverride / BodyMorph apply until grace ticks elapse.
    void SuspendAppearanceWrites();
    bool AppearanceWritesAllowed();
    // Call each Engine::Tick — counts down grace, then enables writes and flushes a few actors.
    void TickAppearanceWrites(Ledger& ledger);

    // rebuildAssignments=false: WriteAll only (portrait booth — do not reshuffle slots).
    void ApplyOverlays(RE::Actor* actor, FollowerState& state, bool rebuildAssignments = true);
    // Portrait booth: mirror RaceMenu overlay textures (MTF tattoos + scars) onto a clone.
    void CopySubjectOverlaysToClone(RE::Actor* subject, RE::Actor* clone);
    // Debug / strip: clear every stored overlay assignment on the actor now (C++ + Papyrus).
    void ForceClearOverlays(RE::Actor* actor, FollowerState& state);

    void NoteAppearanceDeferred(std::uint32_t formId);
    void ClearAppearanceDeferred(std::uint32_t formId);

    // Used by Apply.cpp flush — body morphs must run in the same deferred pass as overlays.
    using AppearanceApplyFn = void (*)(RE::Actor*, FollowerState&);
    void SetAppearanceApplyHook(AppearanceApplyFn fn);
}
