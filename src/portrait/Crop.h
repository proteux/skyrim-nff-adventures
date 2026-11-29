#pragma once

namespace nffa::portrait {
    struct Rect {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;

        bool operator==(const Rect&) const = default;
    };

    // A square of fraction * screen height, centred on the screen centre (the reticle).
    Rect MugshotRect(int screenWidth, int screenHeight, double fraction);

    // The largest 2:3 rectangle that keeps the reticle a third of the way down.
    Rect DossierRect(int screenWidth, int screenHeight);
}
