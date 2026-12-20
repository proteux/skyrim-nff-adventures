#include "portrait/Hdr.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

#include <nlohmann/json.hpp>

namespace nffa::portrait {
    namespace {
        // Linear light, as a fraction of paper white, where highlight compression starts.
        constexpr float kKnee = 0.5f;

        // SMPTE ST 2084 to nits.
        float PqToNits(float value) {
            constexpr float m1 = 2610.0f / 16384.0f;
            constexpr float m2 = 128.0f * 2523.0f / 4096.0f;
            constexpr float c1 = 3424.0f / 4096.0f;
            constexpr float c2 = 32.0f * 2413.0f / 4096.0f;
            constexpr float c3 = 32.0f * 2392.0f / 4096.0f;
            const float p = std::pow(std::clamp(value, 0.0f, 1.0f), 1.0f / m2);
            return 10000.0f * std::pow(std::max(p - c1, 0.0f) / (c2 - c3 * p), 1.0f / m1);
        }

        float LinearToSrgb(float value) {
            value = std::clamp(value, 0.0f, 1.0f);
            return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
        }

        // Extended Reinhard above the knee: slope 1 at the knee, exactly 1 at white.
        float Compress(float value, float white) {
            if (value <= kKnee || white <= 1.0f) {
                return std::min(value, 1.0f);
            }
            if (value >= white) {
                return 1.0f;
            }
            const float t = (value - kKnee) / (1.0f - kKnee);
            const float w = (white - kKnee) / (1.0f - kKnee);
            return kKnee + (1.0f - kKnee) * t * (1.0f + t / (w * w)) / (1.0f + t);
        }
    }

    HdrMode ParseHdrMode(std::string_view text) {
        std::string lower;
        for (const char c : text) {
            if (!std::isspace(static_cast<unsigned char>(c))) {
                lower += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
        }
        if (lower == "on" || lower == "1" || lower == "true") {
            return HdrMode::kOn;
        }
        if (lower == "off" || lower == "0" || lower == "false") {
            return HdrMode::kOff;
        }
        return HdrMode::kAuto;
    }

    HdrDisplay ParseHdrDisplay(std::string_view settingsJson) {
        HdrDisplay out;
        const auto root = nlohmann::json::parse(settingsJson, nullptr, false, true);
        if (!root.is_object()) {
            return out;
        }
        const auto section = root.find("HDR Display");
        if (section == root.end() || !section->is_object()) {
            return out;
        }
        if (const auto it = section->find("enableHDR"); it != section->end() && it->is_boolean()) {
            out.enabled = it->get<bool>();
        }
        if (const auto it = section->find("hdrPaperWhite"); it != section->end() && it->is_number()) {
            out.paperWhite = std::clamp(it->get<float>(), 80.0f, 9999.0f);
        }
        if (const auto it = section->find("hdrPeakNits"); it != section->end() && it->is_number()) {
            out.peakNits = std::clamp(it->get<float>(), 81.0f, 10000.0f);
        }
        return out;
    }

    bool ShouldDecodeHdr(HdrMode mode, bool formatHoldsHdr, bool shaderModLoaded, const HdrDisplay& display) {
        if (!formatHoldsHdr || mode == HdrMode::kOff) {
            return false;
        }
        return mode == HdrMode::kOn || (shaderModLoaded && display.enabled);
    }

    Rgb HdrToSdr(Rgb pq, const HdrDisplay& display) {
        const float r = PqToNits(pq.r) / display.paperWhite;
        const float g = PqToNits(pq.g) / display.paperWhite;
        const float b = PqToNits(pq.b) / display.paperWhite;
        // BT.2020 to BT.709 primaries; colors outside sRGB go negative.
        const float red = std::max(0.0f, 1.660491f * r - 0.587641f * g - 0.072850f * b);
        const float green = std::max(0.0f, -0.124550f * r + 1.132900f * g - 0.008349f * b);
        const float blue = std::max(0.0f, -0.018151f * r - 0.100579f * g + 1.118730f * b);
        // Scale all three by the brightest one, so highlights keep their hue.
        const float top = std::max({ red, green, blue });
        const float scale = top > 0.0f ? Compress(top, display.peakNits / display.paperWhite) / top : 0.0f;
        return { LinearToSrgb(red * scale), LinearToSrgb(green * scale), LinearToSrgb(blue * scale) };
    }
}
