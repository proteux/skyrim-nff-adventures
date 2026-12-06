#pragma once

#include <algorithm>
#include <cstdint>

namespace nffa::mission {
    // Clothing / robe pieces with ~0 AR still contribute via this floor.
    inline constexpr float kClothingArmorFloor = 12.0f;
    inline constexpr float kStaffBaseScore = 20.0f;
    inline constexpr float kSpellbookCap = 120.0f;

    // Armor: AR + gold×0.02 + max(0, 12 − AR) so cloth kits aren't near-zero vs plate.
    inline float ArmorPieceScore(float armorRating, float gold) {
        const float ar = std::max(0.0f, armorRating);
        const float g = std::max(0.0f, gold);
        return ar + g * 0.02f + std::max(0.0f, kClothingArmorFloor - ar);
    }

    // Staves ignore melee damage (usually ~0); score gold×0.05 + 20.
    inline float WeaponPieceScore(float attackDamage, float gold, bool staff) {
        const float g = std::max(0.0f, gold);
        if (staff) {
            return g * 0.05f + kStaffBaseScore;
        }
        return std::max(0.0f, attackDamage) + g * 0.02f;
    }

    // Points for one teachable school spell. gate = SpellMinSkillForEffectLevel result
    // (0/25/50/75), or −1 for Master (skip → 0).
    inline float SpellTierPoints(std::int32_t skillGate) {
        if (skillGate < 0) {
            return 0.0f;
        }
        if (skillGate >= 75) {
            return 30.0f;
        }
        if (skillGate >= 50) {
            return 22.0f;
        }
        if (skillGate >= 25) {
            return 14.0f;
        }
        return 8.0f;
    }

    inline float SpellbookScoreFromRaw(float rawPoints) {
        return std::clamp(rawPoints, 0.0f, kSpellbookCap);
    }

    // Focused combat blend — Destruction counts; specialists aren't diluted by unused skills.
    inline float CombatSkillBlend(float oneHanded, float twoHanded, float archery, float destruction,
        float block, float heavyArmor, float lightArmor) {
        const float weapon = std::max({ oneHanded, twoHanded, archery });
        const float armor = std::max(heavyArmor, lightArmor);
        return (weapon + destruction + block + armor) / 4.0f;
    }
}
