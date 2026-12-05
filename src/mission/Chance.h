#pragma once

#include "mission/Types.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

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

    // Rarity 1 → 1.0×, 5 → 1.6× applied to difficulty gold baseline (mild cost premium).
    inline float RarityCostFactor(int rarity) {
        const int r = std::clamp(rarity, 1, 5);
        return 1.0f + 0.15f * static_cast<float>(r - 1);
    }

    // Baseline gold packet on every success (before Gold-type bonus / LotD).
    inline float GoldHaulBase(int tier, int rarity, float performance) {
        const int t = std::clamp(tier, 1, 5);
        const int r = std::clamp(rarity, 1, 5);
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        return (40.0f + 35.0f * static_cast<float>(t) + 30.0f * static_cast<float>(r)) * perf;
    }

    // Gold reward type multiplies the baseline packet.
    inline constexpr float kGoldTypeMultiplier = 1.85f;

    inline std::int32_t GoldHaulAmount(int tier, int rarity, float performance, bool goldTypeBonus,
        bool lotdPresent) {
        const int t = std::clamp(tier, 1, 5);
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        float gold = GoldHaulBase(tier, rarity, perf);
        if (goldTypeBonus) {
            gold *= kGoldTypeMultiplier;
        }
        if (lotdPresent) {
            gold += 15.0f * static_cast<float>(t) * perf;
        } else if (t >= 3) {
            gold += 10.0f * static_cast<float>(t) * perf;
        }
        return std::max(0, static_cast<std::int32_t>(gold + 0.5f));
    }

    inline std::int32_t GearBudgetAmount(int tier, int rarity, float performance) {
        const int t = std::clamp(tier, 1, 5);
        const int r = std::clamp(rarity, 1, 5);
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        return std::max(0, static_cast<std::int32_t>(
                               (75.0f + 42.0f * static_cast<float>(t) + 58.0f * static_cast<float>(r)) * perf +
                               0.5f));
    }

    // Shared budget for Smithing / Alchemy / Arcane / Collectables (slightly under gear).
    inline std::int32_t MaterialBudgetAmount(int tier, int rarity, float performance) {
        const int t = std::clamp(tier, 1, 5);
        const int r = std::clamp(rarity, 1, 5);
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        return std::max(0, static_cast<std::int32_t>(
                               (60.0f + 34.0f * static_cast<float>(t) + 48.0f * static_cast<float>(r)) * perf +
                               0.5f));
    }

    // Critical Success enchant chance on Gear hauls.
    inline float CritEnchantChance(int rarity, float performance) {
        const int r = std::clamp(rarity, 1, 5);
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        return (0.04f + 0.05f * static_cast<float>(r)) * perf;
    }

    inline bool HasRewardType(const std::vector<RewardType>& types, RewardType want) {
        return std::find(types.begin(), types.end(), want) != types.end();
    }

    // Conservative gold-packet range for board preview (items/gear on top).
    inline void EstGoldHaulRange(int tier, int rarity, const std::vector<RewardType>& types, bool lotdPresent,
        std::int32_t& loOut, std::int32_t& hiOut) {
        const bool goldBonus = HasRewardType(types, RewardType::Gold);
        loOut = GoldHaulAmount(tier, rarity, 0.5f, goldBonus, lotdPresent);
        hiOut = GoldHaulAmount(tier, rarity, 1.0f, goldBonus, lotdPresent);
    }

    inline const char* RewardTypeName(RewardType t) {
        switch (t) {
        case RewardType::Experience:
            return "Training";
        case RewardType::Gear:
            return "Gear";
        case RewardType::Collectables:
            return "Collectables";
        case RewardType::Smithing:
            return "Smithing";
        case RewardType::Gold:
            return "Gold";
        case RewardType::Alchemy:
            return "Alchemy";
        case RewardType::Arcane:
            return "Arcane";
        }
        return "Gold";
    }
}
