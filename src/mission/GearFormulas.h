#pragma once

#include "mission/Scoring.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace nffa::mission {
    // These return points; multiply by PowerWeights::gear / spells for Power.

    enum class GearClass : std::uint8_t { Cloth, LightArmor, HeavyArmor, Shield, OneHanded, TwoHanded, Bow, Staff };

    // The wearer's skills that decide what gear is worth to them.
    struct Wearer {
        float heavyArmor = 0.0f;
        float lightArmor = 0.0f;
        float block = 0.0f;
        float oneHanded = 0.0f;
        float twoHanded = 0.0f;
        float archery = 0.0f;
        float magic = 0.0f;  // their best school
    };

    // How well an item suits them, from cfg.unsuited to 1. Compares the skill it uses with their
    // own best, so a novice gets full value from their natural style.
    inline float Suitability(GearClass cls, const Wearer& who, const GearScoring& cfg) {
        if (cls == GearClass::Cloth) {
            return 1.0f;
        }
        const bool armor = cls == GearClass::LightArmor || cls == GearClass::HeavyArmor || cls == GearClass::Shield;
        const float best = armor ? std::max({ who.heavyArmor, who.lightArmor, who.magic })
                                 : std::max({ who.oneHanded, who.twoHanded, who.archery, who.magic });
        if (best <= 0.0f) {
            return 1.0f;
        }
        float skill = 0.0f;
        switch (cls) {
        case GearClass::LightArmor:
            skill = who.lightArmor;
            break;
        case GearClass::HeavyArmor:
            skill = who.heavyArmor;
            break;
        case GearClass::Shield:
            skill = who.block;
            break;
        case GearClass::OneHanded:
            skill = who.oneHanded;
            break;
        case GearClass::TwoHanded:
            skill = who.twoHanded;
            break;
        case GearClass::Bow:
            skill = who.archery;
            break;
        default:
            skill = who.magic;
            break;
        }
        return cfg.unsuited + (1.0f - cfg.unsuited) * std::clamp(skill / best, 0.0f, 1.0f);
    }

    constexpr std::uint32_t SlotBit(int ckIndex) { return 1u << (ckIndex - 30); }
    inline constexpr std::uint32_t kHeadSlots = SlotBit(30) | SlotBit(31) | SlotBit(41) | SlotBit(42);

    // Part of a full cloth outfit's value carried by these slots. Other slots add none.
    inline float ClothShare(std::uint32_t mask) {
        return ((mask & SlotBit(32)) != 0 ? 0.5f : 0.0f) + ((mask & kHeadSlots) != 0 ? 0.2f : 0.0f) +
               ((mask & SlotBit(33)) != 0 ? 0.15f : 0.0f) + ((mask & SlotBit(37)) != 0 ? 0.15f : 0.0f);
    }

    // What armor is worth before suitability: rating + gold share, never below the clothing floor.
    // Cloth also grows with magicSkill, like the Mage Armor perks.
    inline float ArmorPieceScore(GearClass cls, float armorRating, float gold, std::uint32_t mask, float magicSkill,
        const GearScoring& cfg) {
        const float boost = cls == GearClass::LightArmor ? cfg.lightArmor : 1.0f;
        float base = std::max(armorRating * boost, cfg.clothingFloor);
        if (cls == GearClass::Cloth) {
            base = std::max(base, magicSkill * cfg.clothPerMagicSkill * ClothShare(mask));
        }
        return base + std::max(0.0f, gold) * cfg.perGold * boost;
    }

    // Two-handed weapons and bows leave no hand for a shield.
    inline float WeaponBoost(GearClass cls, const GearScoring& cfg) {
        return cls == GearClass::TwoHanded || cls == GearClass::Bow ? cfg.twoHanded : 1.0f;
    }

    // Before suitability. Staves ignore melee damage (usually ~0).
    inline float WeaponPieceScore(GearClass cls, float attackDamage, float gold, const GearScoring& cfg) {
        const float g = std::max(0.0f, gold);
        if (cls == GearClass::Staff) {
            return g * cfg.staffPerGold + cfg.staffBase;
        }
        return (std::max(0.0f, attackDamage) + g * cfg.perGold) * WeaponBoost(cls, cfg);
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

    // How many copies of one item can count at once: one-handed weapons pair up.
    inline std::int32_t UsableCopies(std::int32_t count, bool pairs) {
        return std::clamp(count, 0, pairs ? 2 : 1);
    }

    // Share of a spell's value a caster gets: full once their skill reaches the spell's level.
    inline float SpellReadiness(std::int32_t requiredSkill, float casterSkill) {
        return requiredSkill > 0 ? std::clamp(casterSkill / static_cast<float>(requiredSkill), 0.0f, 1.0f) : 1.0f;
    }

    // Points for one spell. requiredSkill is the level of the spell (0/25/50/75/100); a caster short
    // of it gets part of the value.
    inline float SpellPoints(std::int32_t requiredSkill, float casterSkill, float schoolWeight,
        const SpellScoring& cfg) {
        const float points = requiredSkill >= 100 ? cfg.master
                             : requiredSkill >= 75 ? cfg.expert
                             : requiredSkill >= 50 ? cfg.adept
                             : requiredSkill >= 25 ? cfg.apprentice
                                                   : cfg.novice;
        return points * SpellReadiness(requiredSkill, casterSkill) * schoolWeight;
    }

    // Only the best few spells count, so a long list of weak ones doesn't add up.
    inline float SpellbookPoints(std::vector<float> spells, const SpellScoring& cfg) {
        std::sort(spells.begin(), spells.end(), std::greater<>{});
        const auto count = std::min(spells.size(), static_cast<std::size_t>(cfg.slots));
        float sum = 0.0f;
        for (std::size_t i = 0; i < count; ++i) {
            sum += spells[i];
        }
        return sum;
    }

    // Average of the best three, so specialists aren't diluted by skills they don't use.
    template <std::size_t N>
    float BestThree(std::array<float, N> skills) {
        static_assert(N >= 3);
        std::sort(skills.begin(), skills.end(), std::greater<>{});
        return (skills[0] + skills[1] + skills[2]) / 3.0f;
    }
}
