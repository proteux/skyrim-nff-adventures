// Minimal SKEE NiOverride / Overlay interface surface for body/face overlays.
#pragma once

#include "portrait/SKEEBodyMorph.h"

namespace skee {
    class IOverlayInterface : public IPluginInterface {
    public:
        enum {
            kPluginVersion1 = 1,
            kPluginVersion2,
            kCurrentPluginVersion = kPluginVersion2
        };

        virtual std::uint32_t GetNumOverlaySlots(RE::TESObjectREFR* refr) = 0;
        // Many builds expose AddOverlay with (refr, isFemale, path, ...). Exact ABI varies;
        // we probe via BodyMorph for morphs and only use overlays when QueryInterface succeeds
        // and a thin wrapper in Apply.cpp calls known-safe entry points through BodyMorph morphs instead.
    };
}
