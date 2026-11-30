#pragma once

namespace nffa::portrait {
    void Init();           // kDataLoaded: settings, Present hook, input, review Magelight
    void InitBodyApis();   // kPostPostLoad: SKEE / OBody soft
    void OnSaveGame();
    void OnLoadGame();     // reset Magelight review state

    // Same cell/worldspace + 3D loaded. Used to enable Roster Photograph.
    bool CanCaptureNearPlayer(RE::Actor* target);

    // Roster Photograph: capture this nearby follower as they stand (opens review when saved).
    bool CaptureActor(RE::Actor* actor, std::string& error);

    // Photograph power / Papyrus: reticle / console / head-near-centre, then review.
    void CaptureFromPower();
    void ShootLiveCapture();
}
