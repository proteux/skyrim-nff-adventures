#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nffa::mission {
    // Adventure level gates contract tier. Levels 0–2 → T1, 3–5 → T2, … 12+ → T5.
    inline int MaxTier(int adventureLevel) {
        return std::clamp(1 + adventureLevel / 3, 1, 5);
    }

    // XP needed to go from `level` to `level + 1`.
    inline int XpToNextLevel(int level) {
        const int lv = std::max(0, level);
        return 40 + 25 * lv;
    }

    // Total XP required to *reach* `level` (level 0 = 0).
    inline int CumulativeXpForLevel(int level) {
        const int lv = std::max(0, level);
        int total = 0;
        for (int i = 0; i < lv; ++i) {
            total += XpToNextLevel(i);
        }
        return total;
    }

    inline int LevelFromXp(int totalXp) {
        const int xp = std::max(0, totalXp);
        int level = 0;
        int spent = 0;
        // Soft cap well past T5 unlock (level 12); allow further levels for XP meter.
        constexpr int kMaxTrackedLevel = 40;
        while (level < kMaxTrackedLevel) {
            const int need = XpToNextLevel(level);
            if (spent + need > xp) {
                break;
            }
            spent += need;
            ++level;
        }
        return level;
    }

    // Progress within the current level toward the next.
    inline int XpIntoCurrentLevel(int totalXp) {
        const int level = LevelFromXp(totalXp);
        return std::max(0, totalXp - CumulativeXpForLevel(level));
    }

    // Adventure XP granted on mission success (fail/recall = 0). Floored ≥ 1.
    inline int MissionAdventureXp(int tier, int difficulty, float performance) {
        const int t = std::clamp(tier, 1, 5);
        const int d = std::clamp(difficulty, 1, 5);
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        const float raw = (8.0f * static_cast<float>(t) + 6.0f * static_cast<float>(d)) * perf;
        return std::max(1, static_cast<int>(std::floor(raw)));
    }

    // On-site work hours (travel added at preview/start).
    inline float WorkHours(int tier, int difficulty) {
        const float t = static_cast<float>(std::clamp(tier, 1, 5));
        const float d = static_cast<float>(std::clamp(difficulty, 1, 5));
        return (1.5f + t) * (0.6f + 0.35f * d);
    }

    // Skill demand minimum for a given tier.
    inline float SkillMinForTier(int tier) {
        return 20.0f + static_cast<float>(std::clamp(tier, 1, 5)) * 12.0f;
    }

    // Success-gate requirement; difficulty stars affect odds.
    inline float RequirementFor(int tier, int difficulty) {
        const int t = std::clamp(tier, 1, 5);
        const int d = std::clamp(difficulty, 1, 5);
        return 40.0f + 40.0f * static_cast<float>(t) + 18.0f * static_cast<float>(d);
    }

    // Dispatch gold baseline before rarity cost factor.
    inline std::int32_t GoldBaseline(int tier, int difficulty) {
        const int t = std::clamp(tier, 1, 5);
        const int d = std::clamp(difficulty, 1, 5);
        return 30 + 35 * t + 15 * d;
    }
}
