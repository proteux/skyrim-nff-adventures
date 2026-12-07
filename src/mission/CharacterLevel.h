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

    // Spend at most one level's worth of progress. Returns 1 if spent, else 0.
    // progress is updated in place (reduced by threshold when spending).
    inline int TrySpendCharLevelProgress(float& progress) {
        if (progress + 0.001f < kCharLevelProgressThreshold) {
            return 0;
        }
        progress -= kCharLevelProgressThreshold;
        if (progress < 0.0f) {
            progress = 0.0f;
        }
        return 1;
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
