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

    // Areas to try for a mut (first preferred). Empty = not overlay-mapped (e.g. HairShift).
    std::vector<OverlayArea> OverlayAreasFor(MutId id);

    // Soft-map: first candidate whose file exists under Data/Textures. Empty if none.
    // `exists` receives a relative path using forward slashes (Actors/Character/overlays/...).
    std::string ResolveOverlayPath(MutId id, OverlayArea area, bool female,
        const std::function<bool(std::string_view)>& exists);

    // Optional tint 0x00RRGGBB for soft cosmetics; -1 = no tint override.
    std::int32_t OverlayTintFor(MutId id);

    // Node name RaceMenu expects, e.g. "Face [ovl0]".
    std::string OverlayNodeName(OverlayArea area, std::uint8_t slot);

    constexpr std::uint8_t kFaceOverlaySlots = 3;
    constexpr std::uint8_t kBodyOverlaySlots = 6;
}
