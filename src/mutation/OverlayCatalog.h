#pragma once

#include "mutation/Ids.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mutation {
    struct Who;
    // Whether a design's "who" lets this follower have it. Unset = every design, for checking ones already worn.
    using DesignFilter = std::function<bool(const Who&)>;

    enum class OverlayArea : std::uint8_t { Face = 0, Body = 1, Hands = 2, Feet = 3 };

    inline const char* OverlayAreaName(OverlayArea a) {
        switch (a) {
        case OverlayArea::Body: return "body";
        case OverlayArea::Hands: return "hands";
        case OverlayArea::Feet: return "feet";
        default: return "face";
        }
    }

    inline OverlayArea OverlayAreaFromName(std::string_view name) {
        if (name == "body") {
            return OverlayArea::Body;
        }
        if (name == "hands" || name == "hand") {
            return OverlayArea::Hands;
        }
        if (name == "feet" || name == "foot") {
            return OverlayArea::Feet;
        }
        return OverlayArea::Face;
    }

    // Lower = higher priority when slots are scarce (washes beat scars).
    int OverlayPriority(MutId id);

    inline bool IsOverlayMut(MutId id) { return OverlayPriority(id) < 99; }

    // Areas to try for a mut (first preferred). Empty = not overlay-mapped (HairShift uses HeadParts).
    std::vector<OverlayArea> OverlayAreasFor(MutId id);

    // All candidate paths that exist on disk for this mut/area (NiOverride backslash form).
    // `exists` receives a relative path using forward slashes (Actors/Character/overlays/...).
    std::vector<std::string> ListOverlayPaths(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists, const DesignFilter& allows = {});

    // Soft-map: random among existing candidates, skipping `exclude` (Ni paths). Empty if none left.
    std::string ResolveOverlayPath(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists, std::uint32_t rngSeed = 0,
        const std::vector<std::string>& exclude = {}, const DesignFilter& allows = {});

    struct OverlayLook {
        std::int32_t tint = -1;  // 0x00RRGGBB; -1 = as drawn
        float alpha = 1.0f;
        std::int32_t glow = -1;  // 0x00RRGGBB; -1 = no glow
        float glowStrength = 1.0f;
    };

    // Color, opacity and glow for one design (a path from ListOverlayPaths): its own, else the mutation's.
    OverlayLook OverlayLookFor(MutId id, OverlayArea area, bool female, std::string_view path,
        const std::function<bool(std::string_view)>& exists);

    // Node name RaceMenu expects, e.g. "Face [ovl0]", "Hands [ovl0]", "Feet [ovl0]".
    std::string OverlayNodeName(OverlayArea area, std::uint8_t slot);

    // Keep in sync with data/SKSE/Plugins/skee64_custom.ini iNumOverlays.
    constexpr std::uint8_t kFaceOverlaySlots = 6;
    constexpr std::uint8_t kBodyOverlaySlots = 12;
    constexpr std::uint8_t kHandOverlaySlots = 6;
    constexpr std::uint8_t kFeetOverlaySlots = 6;

    inline std::uint8_t OverlaySlotCount(OverlayArea area) {
        switch (area) {
        case OverlayArea::Body: return kBodyOverlaySlots;
        case OverlayArea::Hands: return kHandOverlaySlots;
        case OverlayArea::Feet: return kFeetOverlaySlots;
        default: return kFaceOverlaySlots;
        }
    }
}
