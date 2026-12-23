#pragma once

// [UI] section of Data/SKSE/Plugins/NFFAdventures.ini (per-machine display settings), and
// applying the interface size to a Magelight view.

#include "magelight/MagelightUI_API.h"

namespace nffa::ui {
    struct UiSettings {
        int scalePercent = 0;  // 0 = Auto (see UiScale.h)

        static UiSettings& Get();
        void Load();
        // Writes [UI] Scale back, keeping the player's other keys and comments.
        bool SaveScale(int percent);
    };

    struct ScaleInfo {
        bool supported = false;  // Magelight 0.31.7+ (RebuildViewAtScale)
        int width = 0;
        int height = 0;
        double effective = 1.0;
        double autoScale = 1.0;
        double maxFit = 1.0;
    };

    // The scale the setting gives on the current display.
    ScaleInfo CurrentScale(const MAGELIGHT_API::MagelightApi4* api);
    // Rebuilds the view at the current scale; a no-op when it already has it.
    // Returns true when the host accepted a scale (supported and display known).
    bool ApplyViewScale(const MAGELIGHT_API::MagelightApi4* api, MAGELIGHT_API::ViewId view, const char* label);
}
