#pragma once

#include "mission/SkillFocus.h"
#include "mission/Types.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nffa::mission {
    inline constexpr float kConsumableQualityCap = 24.0f;

    // ActorValue ordinals used by restores (CommonLib ActorValues.h).
    inline constexpr std::uint32_t kAvHealth = 24;
    inline constexpr std::uint32_t kAvMagicka = 25;
    inline constexpr std::uint32_t kAvStamina = 26;

    // Pure effect descriptor — filled from RE::Effect in Consumable.cpp; tests pass these directly.
    struct ConsumableEffectHint {
        std::uint32_t actorValue = 0;
        float magnitude = 0.0f;
        float duration = 0.0f;
        bool hostile = false;
        bool restore = false;
    };

    inline float ConsumableQuality(float magnitude, float duration, float gold) {
        const float mag = std::max(0.0f, magnitude);
        const float dur = std::clamp(duration, 0.0f, 60.0f);
        const float g = std::max(0.0f, gold);
        const float raw = mag * 0.4f + dur * 0.05f + g * 0.02f;
        return std::clamp(raw, 0.0f, kConsumableQualityCap);
    }

    inline float ConsumableQualityFromEffects(const std::vector<ConsumableEffectHint>& effects, float gold) {
        float bestMag = 0.0f;
        float bestDur = 0.0f;
        for (const auto& e : effects) {
            const float score = e.magnitude * 0.4f + std::clamp(e.duration, 0.0f, 60.0f) * 0.05f;
            const float cur = bestMag * 0.4f + std::clamp(bestDur, 0.0f, 60.0f) * 0.05f;
            if (score > cur) {
                bestMag = e.magnitude;
                bestDur = e.duration;
            }
        }
        return ConsumableQuality(bestMag, bestDur, gold);
    }

    inline bool AvInFamilySkills(std::uint32_t av, Family family) {
        switch (family) {
        case Family::Stealth:
            return av == kAvSneak || av == kAvLockpicking || av == kAvPickpocket || av == kAvArchery;
        case Family::Arcane:
            return av == kAvDestruction || av == kAvConjuration || av == kAvRestoration || av == kAvAlteration ||
                   av == kAvIllusion;
        case Family::Dig:
            return av == kAvSmithing || av == kAvAlchemy || av == kAvEnchanting || av == kAvSpeech;
        case Family::Social:
            return av == kAvSpeech;
        case Family::Combat:
        default:
            return av == kAvOneHanded || av == kAvTwoHanded || av == kAvArchery || av == kAvDestruction ||
                   av == kAvBlock || av == kAvHeavyArmor || av == kAvLightArmor;
        }
    }

    inline bool IsSkillOrResistAv(std::uint32_t av) {
        if (av >= kAvOneHanded && av <= kAvEnchanting) {
            return true;
        }
        return av >= 40u && av <= 45u;  // Poison…Disease resist
    }

    inline float EffectAppropriateness(const ConsumableEffectHint& effect, Family family,
        const std::vector<SkillDemand>& demands) {
        if (effect.actorValue == 0) {
            return 0.0f;
        }
        for (const auto& d : demands) {
            if (d.actorValue == effect.actorValue) {
                return 1.0f;
            }
        }
        if (effect.hostile) {
            return family == Family::Combat ? 0.7f : 0.15f;
        }
        if (effect.restore) {
            if (effect.actorValue == kAvMagicka) {
                return family == Family::Arcane ? 0.35f : 0.15f;
            }
            if (effect.actorValue == kAvHealth || effect.actorValue == kAvStamina) {
                return (family == Family::Combat || family == Family::Dig || family == Family::Stealth) ? 0.35f
                                                                                                      : 0.15f;
            }
            return 0.15f;
        }
        if (AvInFamilySkills(effect.actorValue, family)) {
            return 0.85f;
        }
        if (IsSkillOrResistAv(effect.actorValue)) {
            return 0.08f;  // unrelated fortify / resist
        }
        return 0.05f;
    }

    inline float BestAppropriateness(const std::vector<ConsumableEffectHint>& effects, Family family,
        const std::vector<SkillDemand>& demands) {
        float best = 0.0f;
        for (const auto& e : effects) {
            best = std::max(best, EffectAppropriateness(e, family, demands));
        }
        return best;
    }

    inline float ConsumablePower(float quality, float appropriateness) {
        return std::max(0.0f, quality) * std::clamp(appropriateness, 0.0f, 1.0f);
    }

    inline const char* AppropriatenessHint(float appropriateness) {
        if (appropriateness >= 0.8f) {
            return "strong match";
        }
        if (appropriateness >= 0.3f) {
            return "fair match";
        }
        if (appropriateness > 0.0f) {
            return "poor match";
        }
        return "no effect";
    }
}
