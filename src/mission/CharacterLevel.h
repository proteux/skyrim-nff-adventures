#pragma once

#include "mission/Types.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace nffa::mission {
    // Sum of skill-gain amounts from ~3–4 baseline (scale 0.35) mid-tier successes.
    inline constexpr float kCharLevelProgressThreshold = 15.0f;

    struct AttributeBump {
        float health = 0.0f;
        float magicka = 0.0f;
        float stamina = 0.0f;
    };

    inline float CharLevelProgressFromGains(const std::vector<SkillGain>& gains) {
        float sum = 0.0f;
        for (const auto& g : gains) {
            if (g.amount > 0.0f) {
                sum += g.amount;
            }
        }
        return sum;
    }

    // deficit = playerLevel - actorLevel (treat negative as 0).
    // 0 behind → 1×; 10 → 2×; 30+ → 4×.
    inline float CharLevelCatchupMult(int deficit) {
        const float d = static_cast<float>(std::max(0, deficit));
        return std::clamp(1.0f + d / 10.0f, 1.0f, 4.0f);
    }

    // Max character levels spendable in one mission success.
    // 0–9 behind → 1; 10–19 → 2; …; 40+ → 5.
    inline int CharLevelMaxGainsPerMission(int deficit) {
        const int d = std::max(0, deficit);
        return std::clamp(1 + d / 10, 1, 5);
    }

    // Spend up to maxLevels thresholds. Returns how many levels were spent (0..maxLevels).
    // progress is updated in place.
    inline int TrySpendCharLevelProgress(float& progress, int maxLevels = 1) {
        const int cap = std::max(0, maxLevels);
        int spent = 0;
        while (spent < cap && progress + 0.001f >= kCharLevelProgressThreshold) {
            progress -= kCharLevelProgressThreshold;
            ++spent;
        }
        if (progress < 0.0f) {
            progress = 0.0f;
        }
        return spent;
    }

    // pillar: 0 Combat, 1 Stealth, 2 Arcane, 3 Dig (SkillPillar).
    inline AttributeBump AttributeBumpForPillar(int pillar) {
        switch (pillar) {
        case 1:  // Stealth
            return { 6.0f, 2.0f, 10.0f };
        case 2:  // Arcane
            return { 4.0f, 10.0f, 4.0f };
        case 3:  // Dig
            return { 8.0f, 4.0f, 6.0f };
        default:  // Combat
            return { 10.0f, 2.0f, 6.0f };
        }
    }
}
