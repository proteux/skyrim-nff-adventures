#pragma once

#include "portrait/Hdr.h"

namespace nffa::portrait {
    struct Settings {
        int hideFrames = 2;
        // Default OutputRoot: Data/Magelight/NFFAdventures (set in Load when unset).
        std::filesystem::path outputRoot;
        double mugshotFraction = 0.30;
        int mugshotSize = 256;
        int dossierWidth = 800;
        int dossierHeight = 1200;
        HdrMode hdr = HdrMode::kAuto;

        static Settings& Get();
        void Load();
    };

    std::filesystem::path GameDir();

    // OutputRoot/saves/<portraitScope> — minting scope via Engine cosave.
    std::filesystem::path ActiveRoot();
    // "../../saves/<scope>/" for Magelight views under views/board|booth.
    std::string MagelightPortraitBase();
}
