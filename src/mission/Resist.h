#pragma once

#include <vector>

namespace nffa::mission {
    // One always-on ability effect on a resistance: from a follower's race, record, perks or added spells.
    struct AbilityResist {
        float amount = 0.0f;       // negative for a weakness
        bool conditional = false;  // only works under some condition
        bool listed = false;       // the game has it among their effects, switched on or not
    };

    // What to add to a follower's current value for abilities the game dropped because they are far away.
    // While they are loaded its value is right as it is. Far away conditions can't be trusted, so those
    // effects are left out: better a little low than promising a resistance they may not have.
    inline float DroppedAbilities(bool loaded, const std::vector<AbilityResist>& abilities) {
        float sum = 0.0f;
        if (!loaded) {
            for (const auto& a : abilities) {
                if (!a.conditional && !a.listed) {
                    sum += a.amount;
                }
            }
        }
        return sum;
    }
}
