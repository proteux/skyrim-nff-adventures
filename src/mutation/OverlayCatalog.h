#pragma once

#include "mutation/Ids.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mutation {
    enum class OverlayArea : std::uint8_t { Face = 0, Body = 1 };

    inline const char* OverlayAreaName(OverlayArea a) {
        return a == OverlayArea::Body ? "body" : "face";
    }

    inline OverlayArea OverlayAreaFromName(std::string_view name) {
        return name == "body" ? OverlayArea::Body : OverlayArea::Face;
    }

    // Lower = higher priority when face/body slots are scarce (scars beat soft cosmetics).
    int OverlayPriority(MutId id);

    inline bool IsOverlayMut(MutId id) { return OverlayPriority(id) < 99; }

    // Areas to try for a mut (first preferred). Empty = not overlay-mapped (HairShift uses HeadParts).
    std::vector<OverlayArea> OverlayAreasFor(MutId id);

    // All candidate paths that exist on disk for this mut/area (NiOverride backslash form).
    // `exists` receives a relative path using forward slashes (Actors/Character/overlays/...).
    std::vector<std::string> ListOverlayPaths(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists);

    // Soft-map: random among existing candidates, skipping `exclude` (Ni paths). Empty if none left.
    std::string ResolveOverlayPath(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists, std::uint32_t rngSeed = 0,
        const std::vector<std::string>& exclude = {});

    // Optional tint 0x00RRGGBB for soft cosmetics; -1 = no tint override.
    std::int32_t OverlayTintFor(MutId id);

    // Node name RaceMenu expects, e.g. "Face [ovl0]".
    std::string OverlayNodeName(OverlayArea area, std::uint8_t slot);

    constexpr std::uint8_t kFaceOverlaySlots = 3;
    constexpr std::uint8_t kBodyOverlaySlots = 6;
}
