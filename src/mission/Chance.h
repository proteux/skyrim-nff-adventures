#pragma once

#include "mission/Scoring.h"
#include "mission/Types.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace nffa::mission {
    // Pure formulas shared by Engine, Preview, and offline tests.
    // Power needed once unmet skill and resistance demands are added to the mission's own requirement.
    inline float RequiredPower(float requirement, int unmetDemands, const TeamScoring& cfg) {
        return requirement * (1.0f + cfg.unmetRequirementCost * static_cast<float>(unmetDemands));
    }

    // Share of the required Power the team brings, as a percentage.
    inline float SuccessChance(float teamPower, float requirement, const OddsScoring& cfg) {
        if (requirement <= 0.0f) {
            return cfg.max;
        }
        return std::clamp(100.0f * teamPower / requirement, cfg.min, cfg.max);
    }

    inline std::int32_t RecallRefund(std::int32_t goldSpent) { return goldSpent / 2; }

    // Map success chance (odds min–max) to haul performance (0.2–1.0).
    inline float PerformanceFromChance(float successChance, const OddsScoring& cfg) {
        return std::clamp((successChance - cfg.min) / (cfg.max - cfg.min), 0.2f, 1.0f);
    }

    // Rarity 1 → 1.0×, 5 → 1.6× applied to difficulty gold baseline (mild cost premium).
    inline float RarityCostFactor(int rarity) {
        const int r = std::clamp(rarity, 1, 5);
        return 1.0f + 0.15f * static_cast<float>(r - 1);
    }

    inline float ByRarity(const std::array<float, 5>& values, int rarity) {
        return values[static_cast<std::size_t>(std::clamp(rarity, 1, 5) - 1)];
    }

    // Skills are capped, so training grows slower with rarity than loot does.
    inline float RarityTrainingFactor(int rarity, const LootScoring& cfg) {
        return std::sqrt(ByRarity(cfg.rarityAmount, rarity));
    }

    // Gold a Gold mission pays at full performance; also the yardstick for material budgets.
    inline float GoldForTier(int tier, int rarity, const LootScoring& cfg) {
        const int t = std::clamp(tier, 1, 5);
        return cfg.gold[static_cast<std::size_t>(t - 1)] * ByRarity(cfg.rarityAmount, rarity);
    }

    // Missions without the Gold reward pay this much less.
    inline constexpr float kGoldTypeMultiplier = 1.85f;

    inline std::int32_t GoldHaulAmount(int tier, int rarity, float performance, bool goldTypeBonus,
        bool lotdPresent, const LootScoring& cfg) {
        const int t = std::clamp(tier, 1, 5);
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        float gold = GoldForTier(tier, rarity, cfg) * perf;
        if (!goldTypeBonus) {
            gold /= kGoldTypeMultiplier;
        }
        if (lotdPresent) {
            gold += 15.0f * static_cast<float>(t) * perf;
        } else if (t >= 3) {
            gold += 10.0f * static_cast<float>(t) * perf;
        }
        return std::max(0, static_cast<std::int32_t>(gold + 0.5f));
    }

    // Shared budget for Smithing / Alchemy / Arcane / Collectables.
    inline std::int32_t MaterialBudgetAmount(int tier, int rarity, float performance, const LootScoring& cfg) {
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        return static_cast<std::int32_t>(GoldForTier(tier, rarity, cfg) * cfg.materialShare * perf + 0.5f);
    }

    // Critical Success enchant chance on Gear hauls.
    inline float CritEnchantChance(int rarity, float performance, const LootScoring& cfg) {
        return ByRarity(cfg.rarityRelic, rarity) * std::clamp(performance, 0.2f, 1.0f);
    }

    inline bool HasRewardType(const std::vector<RewardType>& types, RewardType want) {
        return std::find(types.begin(), types.end(), want) != types.end();
    }

    // Conservative gold-packet range for board preview (items/gear on top).
    inline void EstGoldHaulRange(int tier, int rarity, const std::vector<RewardType>& types, bool lotdPresent,
        std::int32_t& loOut, std::int32_t& hiOut, const LootScoring& cfg) {
        const bool goldBonus = HasRewardType(types, RewardType::Gold);
        loOut = GoldHaulAmount(tier, rarity, 0.5f, goldBonus, lotdPresent, cfg);
        hiOut = GoldHaulAmount(tier, rarity, 1.0f, goldBonus, lotdPresent, cfg);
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
