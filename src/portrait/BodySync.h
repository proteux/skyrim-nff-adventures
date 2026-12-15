#pragma once

namespace nffa::portrait {
    // Soft-dep RaceMenu/SKEE BodyMorph + OBody NG so preview clones match the real NPC.
    // Call both from kPostPostLoad (SKEE's exchange listener is not ready during our PostLoad).
    // SyncCloneBody is safe when either/both are missing.
    void InitBodySync();
    void InitBodySyncPostPostLoad();

    // Copy body morphs (and OBody preset when available) from target onto the preview clone.
    // Call at spawn, when 3D is ready, and once more shortly after (OBody may assign late on temp FormIDs).
    // allowRebuild: let hair changes reset the clone's 3D. Only once its head has loaded.
    void SyncCloneBody(RE::Actor* target, RE::Actor* clone, bool mirrorOBody, bool allowRebuild);
}
