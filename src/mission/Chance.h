#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace nffa::mission {
    // Pure formulas shared by Engine, Preview, and offline tests.
    inline float UndersizeFactor(std::size_t memberCount) {
        if (memberCount == 0) {
            return 0.0f;
        }
        if (memberCount >= 3) {
            return 1.0f;
        }
        if (memberCount == 2) {
            return 0.72f;
        }
        return 0.45f;
    }

    inline float SuccessChance(float teamPower, float gateFactor, float requirement) {
        const float raw = 40.0f + (teamPower * gateFactor - requirement) / 8.0f;
        return std::clamp(raw, 15.0f, 95.0f);
    }

    inline std::int32_t RecallRefund(std::int32_t goldSpent) { return goldSpent / 2; }
}
