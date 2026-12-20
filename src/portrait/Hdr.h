#pragma once

#include <string_view>

namespace nffa::portrait {
    enum class HdrMode { kAuto, kOn, kOff };

    // NFFAdventures.ini [Portrait] HDR: Auto, On/1/true or Off/0/false. Anything else is Auto.
    HdrMode ParseHdrMode(std::string_view text);

    // How the shader mod drives the display. Both Community Shaders and Open Shaders store this in
    // CommunityShaders/SettingsUser.json under "HDR Display".
    struct HdrDisplay {
        bool enabled = false;
        float paperWhite = 203.0f;  // nits of SDR white
        float peakNits = 1000.0f;
    };

    // Missing or broken settings give the shader mod's own defaults, which are SDR.
    HdrDisplay ParseHdrDisplay(std::string_view settingsJson);

    // formatHoldsHdr: the frame is 10-bit or float. Never enough alone: both mods also present SDR in 10-bit.
    bool ShouldDecodeHdr(HdrMode mode, bool formatHoldsHdr, bool shaderModLoaded, const HdrDisplay& display);

    struct Rgb {
        float r = 0.0f;
        float g = 0.0f;
        float b = 0.0f;
    };

    // One HDR10 pixel (PQ, BT.2020) as display-ready sRGB in 0..1. Up to half of paper white is kept as is;
    // brighter is eased in so peakNits lands on white instead of clipping.
    Rgb HdrToSdr(Rgb pq, const HdrDisplay& display);
}
