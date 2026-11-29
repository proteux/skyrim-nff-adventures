#pragma once

namespace nffa::portrait {
    struct Settings {
        std::uint32_t hotkey = 0x43;  // F9
        int hideFrames = 2;
        // Default OutputRoot: Data/Magelight/NFFAdventures (set in Load when unset).
        std::filesystem::path outputRoot;
        double mugshotFraction = 0.30;
        int mugshotSize = 256;
        int dossierWidth = 800;
        int dossierHeight = 1200;

        static Settings& Get();
        void Load();
    };

    std::filesystem::path GameDir();
}
