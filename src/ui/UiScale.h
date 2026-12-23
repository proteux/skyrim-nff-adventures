#pragma once

// Board/booth interface size: a Magelight device scale (sharp, real DPI) chosen so the
// page's CSS viewport never drops below what the layout supports. Pure; tested.

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <string>
#include <string_view>

namespace nffa::ui {
    // The layout is designed at 1080p and holds down to this CSS viewport.
    inline constexpr double kDesignHeight = 1080.0;
    inline constexpr double kMinCssWidth = 1280.0;
    inline constexpr double kMinCssHeight = 720.0;
    // Ultralight's device-scale range (Magelight clamps to it).
    inline constexpr double kMinScale = 1.0;
    inline constexpr double kMaxScale = 3.0;
    // Percent settings players can pick; 0 means Auto.
    inline constexpr int kMinPercent = 100;
    inline constexpr int kMaxPercent = 300;

    // Same look as the 1080p design on any screen: 1440p 1.33, 4K 2.0.
    inline double AutoScale(int width, int height) {
        (void)width;
        if (height <= 0) {
            return kMinScale;
        }
        return std::clamp(height / kDesignHeight, kMinScale, kMaxScale);
    }

    // Largest scale that still leaves the layout its minimum CSS viewport.
    inline double MaxFitScale(int width, int height) {
        if (width <= 0 || height <= 0) {
            return kMinScale;
        }
        return std::clamp(std::min(width / kMinCssWidth, height / kMinCssHeight), kMinScale, kMaxScale);
    }

    // percent 0 = Auto. Rounded to 2 decimals so the same screen always gives the same scale
    // (Magelight treats the scale a view already has as a no-op: no reload).
    inline double EffectiveScale(int percent, int width, int height) {
        const double want = percent <= 0 ? AutoScale(width, height) : percent / 100.0;
        const double s = std::clamp(want, kMinScale, MaxFitScale(width, height));
        return std::round(s * 100.0) / 100.0;
    }

    // "Auto", "", junk -> 0; "150" / "150%" / "1.5" -> 150, clamped to the picker range.
    inline int ParseUiScale(std::string_view text) {
        while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
        while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
        if (!text.empty() && text.back() == '%') text.remove_suffix(1);
        if (text.empty()) {
            return 0;
        }
        double v = 0.0;
        const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
        if (ec != std::errc{} || ptr != text.data() + text.size() || !std::isfinite(v) || v <= 0.0) {
            return 0;
        }
        if (v <= kMaxScale) {
            v *= 100.0;  // written as a factor
        }
        return std::clamp(static_cast<int>(std::lround(v)), kMinPercent, kMaxPercent);
    }

    inline std::string UiScaleText(int percent) {
        return percent <= 0 ? std::string("Auto") : std::to_string(percent);
    }
}
