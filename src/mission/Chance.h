#pragma once

#include "mission/Types.h"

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

    // Map success chance (15–95) to haul performance (0.2–1.0).
    inline float PerformanceFromChance(float successChance) {
        return std::clamp((successChance - 15.0f) / 80.0f, 0.2f, 1.0f);
    }

    // Rarity 1 → 0.75×, 3 → 1.25×, 5 → 1.75× applied to authored gold baseline.
    inline float RarityCostFactor(int rarity) {
        const int r = std::clamp(rarity, 1, 5);
        return (2.0f + static_cast<float>(r)) / 4.0f;
    }

    inline const char* RewardTypeName(RewardType t) {
        switch (t) {
        case RewardType::Experience:
            return "Experience";
        case RewardType::Gear:
            return "Gear";
        case RewardType::Collectables:
            return "Collectables";
        case RewardType::Crafting:
            return "Crafting";
        case RewardType::Gold:
            return "Gold";
        }
        return "Gold";
    }
}
