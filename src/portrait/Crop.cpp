#include "portrait/Crop.h"

#include <algorithm>
#include <cmath>

namespace nffa::portrait {
    namespace {
        // Places a width x height rectangle so the point (anchorX, anchorY), given as fractions of the rectangle,
        // sits on the screen centre. Too big a rectangle is scaled down first, keeping its shape; one that
        // would run off an edge is pushed back on screen.
        Rect Anchor(int screenWidth, int screenHeight, double width, double height, double anchorX, double anchorY) {
            const double scale = std::min({ 1.0, screenWidth / width, screenHeight / height });
            const int w = std::max(1, static_cast<int>(std::floor(width * scale + 1e-6)));
            const int h = std::max(1, static_cast<int>(std::floor(height * scale + 1e-6)));
            int x = static_cast<int>(std::lround(screenWidth / 2.0 - anchorX * w));
            int y = static_cast<int>(std::lround(screenHeight / 2.0 - anchorY * h));
            x = std::clamp(x, 0, std::max(0, screenWidth - w));
            y = std::clamp(y, 0, std::max(0, screenHeight - h));
            return { x, y, w, h };
        }
    }

    Rect MugshotRect(int screenWidth, int screenHeight, double fraction) {
        if (screenWidth <= 0 || screenHeight <= 0) {
            return {};
        }
        fraction = std::clamp(fraction, 0.01, 1.0);
        const double side = std::round(fraction * screenHeight);
        // Reticle sits below the crop centre so the circle keeps headroom above the face
        // (a centred square cuts the crown once hair/forehead sit above the eyes).
        return Anchor(screenWidth, screenHeight, side, side, 0.5, 0.6);
    }

    Rect DossierRect(int screenWidth, int screenHeight) {
        if (screenWidth <= 0 || screenHeight <= 0) {
            return {};
        }
        // The reticle is at half the screen height and a third of the way down the crop, so the two thirds
        // below it fill the lower half of the screen: height * 2/3 = screenHeight / 2.
        const double height = std::floor(screenHeight * 0.75);
        const double width = std::floor(height * 2.0 / 3.0);
        return Anchor(screenWidth, screenHeight, width, height, 0.5, 1.0 / 3.0);
    }
}
