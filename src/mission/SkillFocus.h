#pragma once

#include "mission/Types.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mission {
    // RE::ActorValue ordinals for the 18 trainable skills (CommonLibSSE ActorValues.h).
    // Stored as uint so nffa_core tests don't need RE::.
    inline constexpr std::uint32_t kAvOneHanded = 6;
    inline constexpr std::uint32_t kAvTwoHanded = 7;
    inline constexpr std::uint32_t kAvArchery = 8;
    inline constexpr std::uint32_t kAvBlock = 9;
    inline constexpr std::uint32_t kAvSmithing = 10;
    inline constexpr std::uint32_t kAvHeavyArmor = 11;
    inline constexpr std::uint32_t kAvLightArmor = 12;
    inline constexpr std::uint32_t kAvPickpocket = 13;
    inline constexpr std::uint32_t kAvLockpicking = 14;
    inline constexpr std::uint32_t kAvSneak = 15;
    inline constexpr std::uint32_t kAvAlchemy = 16;
    inline constexpr std::uint32_t kAvSpeech = 17;
    inline constexpr std::uint32_t kAvAlteration = 18;
    inline constexpr std::uint32_t kAvConjuration = 19;
    inline constexpr std::uint32_t kAvDestruction = 20;
    inline constexpr std::uint32_t kAvIllusion = 21;
    inline constexpr std::uint32_t kAvRestoration = 22;
    inline constexpr std::uint32_t kAvEnchanting = 23;

    struct SkillFocusDef {
        const char* key;    // board / cosave key, e.g. "Destruction"
        const char* label;  // report label, e.g. "Destruction"
        std::uint32_t actorValue;
        bool magicSchool;
    };

    inline constexpr SkillFocusDef kSkillFocusDefs[] = {
        { "OneHanded", "One-handed", kAvOneHanded, false },
        { "TwoHanded", "Two-handed", kAvTwoHanded, false },
        { "Archery", "Archery", kAvArchery, false },
        { "Block", "Block", kAvBlock, false },
        { "HeavyArmor", "Heavy Armor", kAvHeavyArmor, false },
        { "LightArmor", "Light Armor", kAvLightArmor, false },
        { "Sneak", "Sneak", kAvSneak, false },
        { "Pickpocket", "Pickpocket", kAvPickpocket, false },
        { "Lockpicking", "Lockpicking", kAvLockpicking, false },
        { "Destruction", "Destruction", kAvDestruction, true },
        { "Conjuration", "Conjuration", kAvConjuration, true },
        { "Alteration", "Alteration", kAvAlteration, true },
        { "Illusion", "Illusion", kAvIllusion, true },
        { "Restoration", "Restoration", kAvRestoration, true },
        { "Smithing", "Smithing", kAvSmithing, false },
        { "Alchemy", "Alchemy", kAvAlchemy, false },
        { "Enchanting", "Enchanting", kAvEnchanting, false },
        { "Speech", "Speech", kAvSpeech, false },
    };

    inline constexpr float kSpellLearnChance = 0.30f;
    // Master spells typically want 100; our skill XP hard-caps at 90 — skip them.
    inline constexpr std::int32_t kSpellMasterMinSkill = 100;

    inline const SkillFocusDef* FindSkillFocus(std::string_view key) {
        if (key.empty()) {
            return nullptr;
        }
        for (const auto& d : kSkillFocusDefs) {
            if (key == d.key) {
                return &d;
            }
        }
        return nullptr;
    }

    inline bool IsValidSkillFocusKey(std::string_view key) { return FindSkillFocus(key) != nullptr; }

    inline const char* SkillFocusLabel(std::string_view key) {
        if (const auto* d = FindSkillFocus(key)) {
            return d->label;
        }
        return "";
    }

    inline std::uint32_t SkillFocusActorValue(std::string_view key) {
        if (const auto* d = FindSkillFocus(key)) {
            return d->actorValue;
        }
        return static_cast<std::uint32_t>(-1);  // ActorValue::kNone
    }

    inline bool IsMagicSchoolFocus(std::string_view key) {
        if (const auto* d = FindSkillFocus(key)) {
            return d->magicSchool;
        }
        return false;
    }

    // Training reward = full bump; every other success = ~1/3 so Training stays meaningful.
    inline constexpr float kSkillXpBaselineScale = 0.35f;
    inline constexpr float kSkillXpTrainingScale = 1.0f;

    inline float SkillXpScale(bool trainingReward) {
        return trainingReward ? kSkillXpTrainingScale : kSkillXpBaselineScale;
    }

    // Primary permanent-AV bump before family secondary fractions / focus merge.
    inline float SkillXpBump(int tier, float performance, float scale) {
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        const float base = std::min(2.0f + static_cast<float>(tier) * 0.75f, 6.0f);
        return base * perf * std::max(0.0f, scale);
    }

    // Pick highest among kSkillFocusDefs; ties keep the earliest def. Fn: (actorValue) -> permanent skill.
    template <typename Fn>
    inline const char* HighestSkillFocusKey(Fn&& valueOf) {
        const char* bestKey = kSkillFocusDefs[0].key;
        float best = valueOf(kSkillFocusDefs[0].actorValue);
        for (std::size_t i = 1; i < std::size(kSkillFocusDefs); ++i) {
            const float v = valueOf(kSkillFocusDefs[i].actorValue);
            if (v > best) {
                best = v;
                bestKey = kSkillFocusDefs[i].key;
            }
        }
        return bestKey;
    }

    // Effect GetMinimumSkillLevel() already returns 0/25/50/75/100.
    // Returns the gate the actor must meet, or -1 if Master / unteachable.
    inline std::int32_t SpellMinSkillForEffectLevel(std::int32_t minimumSkill) {
        if (minimumSkill < 0) {
            return 0;
        }
        if (minimumSkill >= kSpellMasterMinSkill) {
            return -1;
        }
        if (minimumSkill >= 75) {
            return 75;
        }
        if (minimumSkill >= 50) {
            return 50;
        }
        if (minimumSkill >= 25) {
            return 25;
        }
        return 0;
    }

    inline bool CanLearnSpellAtSkill(float permanentSkill, std::int32_t effectMinimumSkill) {
        const auto gate = SpellMinSkillForEffectLevel(effectMinimumSkill);
        if (gate < 0) {
            return false;
        }
        return permanentSkill + 0.01f >= static_cast<float>(gate);
    }

    inline bool ShouldTryLearnSpell(std::uint32_t rngSeed) {
        std::mt19937 rng(rngSeed ^ 0x5F311u);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        return uni(rng) < kSpellLearnChance;
    }

    // Merge amounts for the same skill label (case-sensitive report labels).
    inline void MergeSkillGains(std::vector<SkillGain>& gains, std::string_view skillLabel, float amount) {
        if (skillLabel.empty() || amount <= 0.05f) {
            return;
        }
        for (auto& g : gains) {
            if (g.skill == skillLabel) {
                g.amount += amount;
                return;
            }
        }
        gains.push_back({ std::string(skillLabel), amount });
    }
}
