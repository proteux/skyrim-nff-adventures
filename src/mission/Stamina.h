#pragma once

#include "mission/Scoring.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace nffa::mission {
    inline constexpr float kFullEnergy = 100.0f;

    // How rested one follower is. The board calls it Energy, because their Stamina stat is shown too.
    // No record means fully rested.
    struct Energy {
        float value = kFullEnergy;   // percent
        float updatedDays = 0.0f;    // recovery is counted up to here
        float leaveUntil = 0.0f;     // game days; 0 = not on leave
        std::string inn;             // Inn::id while they stay at one; may outlast the leave until nobody watches

        bool OnLeave(float now) const { return leaveUntil > now; }
        bool Forgettable() const { return value >= kFullEnergy && leaveUntil <= 0.0f && inn.empty(); }
    };

    // More Stamina, smaller drain: 300 lasts about twice as long as 100.
    inline float EnduranceFactor(float stamina) {
        return std::clamp(std::pow(200.0f / std::max(1.0f, stamina), 0.63f), 0.6f, 1.6f);
    }

    // Percent of their energy one mission costs.
    inline float MissionDrain(int tier, int stars, float stamina, const StaminaScoring& s) {
        const float base = s.tierDrain[static_cast<std::size_t>(std::clamp(tier, 1, 5) - 1)];
        const float effort = 1.0f + 0.06f * static_cast<float>(std::clamp(stars, 1, 5) - 3);
        return std::max(0.0f, base * effort * EnduranceFactor(stamina) * s.drainScale);
    }

    // Counts time up to now. They only recover while resting at home.
    inline void PassTime(Energy& e, float now, bool resting, const StaminaScoring& s) {
        if (resting && now > e.updatedDays) {
            e.value = std::min(kFullEnergy, e.value + (now - e.updatedDays) * s.regenPerDay);
        }
        e.updatedDays = now;
    }

    // Takes a mission's cost as of the moment it ended, so rest since then still counts.
    // True when that used up everything they had: they need leave.
    inline bool SpendEnergy(Energy& e, float drain, float endedDays) {
        e.updatedDays = endedDays;
        if (drain <= 0.0f) {
            return false;
        }
        e.value = std::max(0.0f, e.value - drain);
        return e.value <= 0.0f;
    }

    // Called home early: only the part of the way they went, and never enough to need leave.
    inline void SpendEnergyRecalled(Energy& e, float drain, float share, float now) {
        e.value = std::max(std::min(e.value, 1.0f), e.value - std::max(0.0f, drain) * std::clamp(share, 0.0f, 1.0f));
        e.updatedDays = now;
    }
}
