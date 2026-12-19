#pragma once

#include "mission/Scoring.h"
#include "mission/Types.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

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

    // The Order's very first mission: half the Power, one hour all told (no travel, no setbacks).
    inline constexpr float kFirstMissionPowerFactor = 0.5f;
    inline constexpr float kFirstMissionHours = 1.0f;

    inline void ApplyFirstMission(MissionOffer& o) {
        if (o.firstMission) {
            return;
        }
        o.firstMission = true;
        o.requirement = std::round(o.requirement * kFirstMissionPowerFactor);
        o.durationHours = kFirstMissionHours;
    }

    // Skill demand minimum for a given tier.
    inline float SkillMinForTier(int tier) {
        return 20.0f + static_cast<float>(std::clamp(tier, 1, 5)) * 12.0f;
    }

    // How many archetype skill gates to attach. Easy Tier 1 contracts (up to 2 stars) stay at one.
    inline int SkillDemandCount(int tier, int difficulty, int archSkillCount) {
        const int n = std::max(1, archSkillCount);
        if (tier == 1 && difficulty <= 2) {
            return 1;
        }
        return n;
    }

    // Resistance demand minimum (tier 2+). Lower than skills — gear is the usual source.
    // T2=20, T3=30, T4=40, T5=50.
    inline float ResistMinForTier(int tier) {
        const int t = std::clamp(tier, 1, 5);
        return 10.0f + static_cast<float>(t - 1) * 10.0f;
    }

    // RE::ActorValue ids for resists (CommonLibSSE ActorValues.h).
    inline bool IsResistanceAv(std::uint32_t actorValue) {
        return actorValue >= 40u && actorValue <= 45u;  // Poison…Disease
    }

    // Tag → resist demand for tier 2+ offers. Returns false if the tag has no resist gate.
    inline bool ResistDemandForTag(std::string_view tag, std::uint32_t& avOut, const char*& labelOut) {
        if (tag == "fire") {
            avOut = 41;  // kResistFire
            labelOut = "Fire Resist";
            return true;
        }
        if (tag == "frost") {
            avOut = 43;  // kResistFrost
            labelOut = "Frost Resist";
            return true;
        }
        if (tag == "daedra") {
            avOut = 44;  // kResistMagic
            labelOut = "Magic Resist";
            return true;
        }
        if (tag == "falmer") {
            avOut = 40;  // kPoisonResist
            labelOut = "Poison Resist";
            return true;
        }
        return false;
    }

    // Power the team is measured against. Each tier has its own base; stars add a share of it.
    inline float RequirementFor(int tier, int difficulty, const MissionScoring& cfg) {
        const int t = std::clamp(tier, 1, 5);
        const int d = std::clamp(difficulty, 1, 5);
        return std::round(cfg.tiers[static_cast<std::size_t>(t - 1)] *
                          (1.0f + cfg.perStar * static_cast<float>(d - 1)));
    }

    // Dispatch gold baseline before rarity cost factor. Tier weighs slightly harder than difficulty.
    inline std::int32_t GoldBaseline(int tier, int difficulty) {
        const int t = std::clamp(tier, 1, 5);
        const int d = std::clamp(difficulty, 1, 5);
        return 32 + 26 * t + 20 * d;
    }
}
