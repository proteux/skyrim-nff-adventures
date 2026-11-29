#pragma once

namespace nffa::portrait {
    void Init();           // kDataLoaded: settings, Present hook, input, booth Magelight
    void InitBodyApis();   // kPostPostLoad: SKEE / OBody soft
    void OnSaveGame();
    void OnLoadGame();

    // Magelight Roster Capture → close board first, then call this.
    bool BeginBooth(RE::Actor* target, std::string& error);
}
