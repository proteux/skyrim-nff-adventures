#pragma once

#include "mutation/State.h"

namespace nffa::mutation {
    // Alcohol habit day: hungover in the morning, drunk all afternoon, in bed from five.
    constexpr float kHungoverFromHour = 6.0f;
    constexpr float kDrunkFromHour = 12.0f;
    constexpr float kBedFromHour = 17.0f;
    constexpr float kWithdrawalDays = 0.5f;
    constexpr float kHighDays = 2.0f / 24.0f;

    struct VicePlan {
        bool drunk = false;
        bool bedtime = false;     // only acted on at home, never in the player's party
        bool high = false;
        bool withdrawal = false;  // refused a bottle recently
        bool sweaty = false;      // hungover or in withdrawal
    };

    inline VicePlan PlanVice(const FollowerState& s, float hour, float nowGameDays) {
        VicePlan p;
        const bool alcohol = s.Has(MutId::AlcoholHabit);
        const bool skooma = s.Has(MutId::SkoomaHabit);
        if (!alcohol && !skooma) {
            return p;
        }
        p.drunk = alcohol && hour >= kDrunkFromHour && hour < kBedFromHour;
        p.bedtime = alcohol && (hour >= kBedFromHour || hour < kHungoverFromHour);
        p.high = skooma && s.highUntilDays > nowGameDays;
        p.withdrawal = s.withdrawalUntilDays > nowGameDays && !p.drunk && !p.high;
        p.sweaty = p.withdrawal || (alcohol && hour >= kHungoverFromHour && hour < kDrunkFromHour);
        return p;
    }
}
