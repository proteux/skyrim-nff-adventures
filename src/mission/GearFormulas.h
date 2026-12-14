#pragma once

#include "mission/Scoring.h"

#include <algorithm>
#include <cstdint>

namespace nffa::mission {
    // These return points; multiply by PowerWeights::gear / spells for Power.

    // Armor: AR + gold share, topped up to the clothing floor so cloth kits aren't near-zero vs plate.
    inline float ArmorPieceScore(float armorRating, float gold, const GearScoring& cfg) {
        const float ar = std::max(0.0f, armorRating);
        return std::max(ar, cfg.clothingFloor) + std::max(0.0f, gold) * cfg.perGold;
    }

    // Staves ignore melee damage (usually ~0).
    inline float WeaponPieceScore(float attackDamage, float gold, bool staff, const GearScoring& cfg) {
        const float g = std::max(0.0f, gold);
        if (staff) {
            return g * cfg.staffPerGold + cfg.staffBase;
        }
        return std::max(0.0f, attackDamage) + g * cfg.perGold;
    }

    // Flat bonus for having any enchantment (covers magnitude-less ones like waterbreathing)
    // plus a share of its summed magnitude, capped so one extreme item can't dominate.
    inline float EnchantmentBonus(float totalMagnitude, const GearScoring& cfg) {
        return std::min(cfg.enchantCap,
            cfg.enchantBase + std::max(0.0f, totalMagnitude) * cfg.enchantPerMagnitude);
    }

    // Item health: 1.0 untempered, 1.6 legendary. Body armor gains twice as much, as in game.
    inline float TemperBonus(float health, bool bodyArmor, const GearScoring& cfg) {
        const float steps = std::clamp((health - 1.0f) * 10.0f, 0.0f, cfg.temperMaxSteps);
        return steps * cfg.temperPerStep * (bodyArmor ? 2.0f : 1.0f);
    }

    // How many copies of one item can count at once: rings and one-handed weapons pair up.
    inline std::int32_t UsableCopies(std::int32_t count, bool pairs) {
        return std::clamp(count, 0, pairs ? 2 : 1);
    }

    // Points for one teachable school spell. gate = SpellMinSkillForEffectLevel result
    // (0/25/50/75), or −1 for Master (skip → 0).
    inline float SpellTierPoints(std::int32_t skillGate, const SpellScoring& cfg) {
        if (skillGate < 0) {
            return 0.0f;
        }
        if (skillGate >= 75) {
            return cfg.expert;
        }
        if (skillGate >= 50) {
            return cfg.adept;
        }
        if (skillGate >= 25) {
            return cfg.apprentice;
        }
        return cfg.novice;
    }

    inline float SpellbookScoreFromRaw(float rawPoints, const SpellScoring& cfg) {
        return std::clamp(rawPoints, 0.0f, cfg.cap);
    }

    // Focused combat blend — Destruction counts; specialists aren't diluted by unused skills.
    inline float CombatSkillBlend(float oneHanded, float twoHanded, float archery, float destruction,
        float block, float heavyArmor, float lightArmor) {
        const float weapon = std::max({ oneHanded, twoHanded, archery });
        const float armor = std::max(heavyArmor, lightArmor);
        return (weapon + destruction + block + armor) / 4.0f;
    }
}
