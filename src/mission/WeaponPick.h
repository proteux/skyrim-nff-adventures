#pragma once

#include "mission/GearFormulas.h"

#include <algorithm>
#include <vector>

namespace nffa::mission {
    // Which weapons a follower fights with. Values are in Power; indices point into the options, -1 for none.
    struct WeaponOption {
        GearClass cls = GearClass::OneHanded;
        float value = 0.0f;
        bool pinned = false;
    };
    enum class ShieldUse : std::uint8_t { None, Worn, Backup };
    struct WeaponPlan {
        int main = -1;
        int offHand = -1;  // second one-handed weapon, only for dual wielders
        int backup = -1;   // a bow next to anything else, or their best other weapon next to a bow
        ShieldUse shield = ShieldUse::None;
        bool operator==(const WeaponPlan&) const = default;
    };

    inline bool TakesBothHands(GearClass cls) { return cls == GearClass::TwoHanded || cls == GearClass::Bow; }

    // The best weapon leads, or the best pair for a dual wielder. A shield and an off-hand weapon want the
    // same hand: the better one wins. shield: Power of their best shield, 0 for none. The only backup is one
    // the game's combat AI switches to by distance; anything else would never be used.
    // A pinned weapon always leads. A pinned shield is always worn, so a weapon that needs both hands can only
    // be the backup then.
    inline WeaponPlan PlanWeapons(const std::vector<WeaponOption>& options, float shield, bool dualWields,
        float offHandShare, bool shieldPinned = false) {
        const auto best = [&](auto&& wanted) {
            int pick = -1;
            for (int i = 0; i < static_cast<int>(options.size()); ++i) {
                if (wanted(i) && (pick < 0 || options[i].value > options[pick].value)) {
                    pick = i;
                }
            }
            return pick;
        };
        const auto is = [&](int i, GearClass cls) { return i >= 0 && options[i].cls == cls; };

        WeaponPlan plan;
        const int pinned = best([&](int i) { return options[i].pinned; });
        const int one = is(pinned, GearClass::OneHanded) ? pinned
                                                         : best([&](int i) { return is(i, GearClass::OneHanded); });
        const int two = dualWields ? best([&](int i) { return i != one && is(i, GearClass::OneHanded); }) : -1;
        const float pairBonus = two >= 0 ? options[two].value * offHandShare : 0.0f;

        plan.main = pinned >= 0 ? pinned
                                : best([&](int i) { return !shieldPinned || !TakesBothHands(options[i].cls); });
        if (pinned < 0 && plan.main >= 0 && one >= 0 && two >= 0 && options[one].value + pairBonus > options[plan.main].value) {
            plan.main = one;
        }
        if (is(plan.main, GearClass::OneHanded) && pairBonus > shield && !shieldPinned) {
            plan.offHand = two;
        }
        plan.backup = is(plan.main, GearClass::Bow) ? best([&](int i) { return !is(i, GearClass::Bow); })
                                                    : best([&](int i) { return is(i, GearClass::Bow); });
        if (plan.main < 0) {
            plan.backup = best([](int) { return true; });
        }
        if (shieldPinned) {
            plan.shield = ShieldUse::Worn;
        } else if (shield > 0.0f && plan.offHand < 0) {
            if (plan.main < 0 || !TakesBothHands(options[plan.main].cls)) {
                plan.shield = ShieldUse::Worn;
            } else if (plan.backup >= 0 && !TakesBothHands(options[plan.backup].cls)) {
                plan.shield = ShieldUse::Backup;
            }
        }
        return plan;
    }

    // What a one-handed weapon adds for someone whose main weapon is one-handed too. offHand is that weapon's
    // full value and shield the shield's; at most one of them is above 0. A pinned main weapon never moves to the off hand.
    inline float OneHandedChange(float value, float main, float offHand, float shield, bool dualWields,
        float offHandShare, bool mainPinned = false) {
        if (!dualWields) {
            return value - main;
        }
        const float now = main + offHand * offHandShare + shield;
        return value > main && !mainPinned ? value + std::max(shield, std::max(main, offHand) * offHandShare) - now
                            : main + value * offHandShare - now;
    }
}
