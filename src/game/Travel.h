#pragma once

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace RE {
    class Actor;
}

namespace nffa::game {
    // Exterior world XY, or best-effort fallback for interiors.
    std::pair<float, float> ResolveMapXy(RE::Actor* actor);

    float OneWayHours(RE::Actor* actor, std::string_view zone);
    // workHours + 2 * max(one-way among members). Missing actors skipped.
    float MissionHours(float workHours, const std::vector<std::uint32_t>& memberIds, std::string_view zone);
    // Round-trip hours for the farthest member (0 if none).
    float RoundTripTravelHours(const std::vector<std::uint32_t>& memberIds, std::string_view zone);
}
