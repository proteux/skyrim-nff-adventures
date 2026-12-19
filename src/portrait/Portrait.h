#pragma once

namespace nffa::portrait {
    void Init();           // kDataLoaded: settings, Present hook, input, review Magelight
    void InitBodyApis();   // kPostPostLoad: SKEE / OBody soft
    void OnSaveGame();
    void OnLoadGame();     // reset Magelight review + abandon stage

    // Same cell/worldspace + 3D loaded. Gear can only change hands within this range.
    bool IsNearPlayer(RE::Actor* target);

    // IsNearPlayer and not mounted. Used to enable Roster Photograph.
    bool CanCaptureNearPlayer(RE::Actor* target);

    // Roster Photograph / Retake: open the clone portrait session for this follower.
    bool CaptureActor(RE::Actor* actor, std::string& error);

    // Photograph power: Take if stage ready, else Begin for reticle/console/head target.
    void CaptureFromPower();

    // Resolve a live target under reticle / console / head-near-centre (for power Begin).
    RE::Actor* FindLiveTarget();
}
