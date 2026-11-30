#pragma once

namespace nffa::portrait {
    void Init();           // kDataLoaded: settings, Present hook, input, booth Magelight
    void InitBodyApis();   // kPostPostLoad: SKEE / OBody soft
    void OnSaveGame();
    void OnLoadGame();     // abandons the booth and resets the booth Magelight views

    // Same cell/worldspace + 3D loaded (booth eligibility). Used to enable Roster Capture.
    bool CanCaptureNearPlayer(RE::Actor* target);

    // Magelight Roster Capture → close board first, then call this.
    bool BeginBooth(RE::Actor* target, std::string& error);

    // Portrait Capture power / Papyrus entry. Game thread only.
    // Booth active → ShootBoothCapture, otherwise ShootLiveCapture.
    void CaptureFromPower();
    void ShootBoothCapture();  // booth: shoot the real follower's stem; review opens when saved
    void ShootLiveCapture();   // reticle / console / head-near-centre target
}
