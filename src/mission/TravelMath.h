#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <utility>
#include <vector>

namespace nffa::mission {
    // Approximate Tamriel exterior XY for catalog zone strings (Creation Kit world coords).
    struct ZonePoint {
        float x = 0.0f;
        float y = 0.0f;
    };

    inline constexpr float kTravelUnitsPerHour = 30000.0f;
    inline constexpr float kMinOneWayHours = 0.5f;
    inline constexpr float kMaxOneWayHours = 24.0f;
    inline constexpr ZonePoint kDefaultZoneXy{ 22625.0f, -6663.0f };  // Whiterun

    inline ZonePoint ZoneXy(std::string_view zone) {
        auto has = [zone](std::string_view needle) {
            if (needle.size() > zone.size()) {
                return false;
            }
            for (std::size_t i = 0; i + needle.size() <= zone.size(); ++i) {
                bool ok = true;
                for (std::size_t j = 0; j < needle.size(); ++j) {
                    const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(zone[i + j])));
                    const char b = static_cast<char>(std::tolower(static_cast<unsigned char>(needle[j])));
                    if (a != b) {
                        ok = false;
                        break;
                    }
                }
                if (ok) {
                    return true;
                }
            }
            return false;
        };

        if (has("riften")) {
            return { 174386.0f, -91763.0f };
        }
        if (has("solitude") || has("haafingar")) {
            return { -55580.0f, 102558.0f };
        }
        if (has("markarth") || has("reach")) {
            return { -172323.0f, 7294.0f };
        }
        if (has("winterhold")) {
            return { 112644.0f, 102123.0f };
        }
        if (has("dawnstar") || has("pale")) {
            return { 30034.0f, 105116.0f };
        }
        if (has("windhelm") || has("eastmarch")) {
            return { 134464.0f, 36631.0f };
        }
        if (has("falkreath")) {
            return { -29656.0f, -81987.0f };
        }
        if (has("blackreach")) {
            return { 100000.0f, 20000.0f };
        }
        if (has("hjaalmarch") || has("morthal")) {
            return { -30000.0f, 65000.0f };
        }
        if (has("ivarstead")) {
            return { 70000.0f, -55000.0f };
        }
        if (has("riverwood")) {
            return { 18000.0f, -25000.0f };
        }
        if (has("whiterun")) {
            return kDefaultZoneXy;
        }
        return kDefaultZoneXy;
    }

    inline float Distance2D(float ax, float ay, float bx, float by) {
        const float dx = bx - ax;
        const float dy = by - ay;
        return std::sqrt(dx * dx + dy * dy);
    }

    inline float OneWayHoursFromDistance(float distance) {
        if (!(distance > 0.0f)) {
            return kMinOneWayHours;
        }
        return std::clamp(distance / kTravelUnitsPerHour, kMinOneWayHours, kMaxOneWayHours);
    }

    inline float OneWayHoursFromXy(float fromX, float fromY, std::string_view zone) {
        const auto dest = ZoneXy(zone);
        return OneWayHoursFromDistance(Distance2D(fromX, fromY, dest.x, dest.y));
    }

    // Round-trip travel from the farthest member + on-site work. Empty oneWays → work only.
    inline float MissionHoursFromOneWays(float workHours, const std::vector<float>& oneWayHours) {
        float maxOne = 0.0f;
        for (float h : oneWayHours) {
            maxOne = std::max(maxOne, h);
        }
        return std::max(0.0f, workHours) + 2.0f * maxOne;
    }
}
