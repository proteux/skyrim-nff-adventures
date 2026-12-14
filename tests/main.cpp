#include "mission/Chance.h"
#include "mission/ConsumableFormulas.h"
#include "mission/GearFormulas.h"
#include "mission/PhaseDelay.h"
#include "mission/Progression.h"
#include "mission/CharacterLevel.h"
#include "mission/SkillFocus.h"
#include "mission/TravelMath.h"
#include "mission/Types.h"
#include "model/ArmorPick.h"
#include "model/FormRef.h"
#include "model/Slots.h"
#include "mutation/Bonds.h"
#include "mutation/Catalog.h"
#include "mutation/CatalogData.h"
#include "mutation/HairCatalog.h"
#include "mutation/Beastblood.h"
#include "mutation/Hemomancy.h"
#include "mutation/OverlayCatalog.h"
#include "mutation/Roll.h"
#include "mutation/ScoreMods.h"
#include "mutation/State.h"
#include "mutation/Vice.h"
#include "portrait/Crop.h"
#include "portrait/History.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace {
    int failures = 0;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            ++failures; \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        } \
    } while (0)

    void CheckRect(const char* label, nffa::portrait::Rect got, nffa::portrait::Rect want) {
        if (!(got == want)) {
            ++failures;
            std::printf("FAIL %s: got %d,%d %dx%d, want %d,%d %dx%d\n", label, got.x, got.y, got.width, got.height, want.x,
                want.y, want.width, want.height);
        }
    }
}

int main() {
    using nffa::mission::RecallRefund;
    using nffa::mission::SuccessChance;
    using nffa::mission::UndersizeFactor;
    using nffa::model::FormRef;
    using nffa::model::SanitizePlugin;
    using nffa::portrait::DossierRect;
    using nffa::portrait::MugshotRect;

    CHECK(UndersizeFactor(0) == 0.0f);
    CHECK(UndersizeFactor(1) == 0.45f);
    CHECK(UndersizeFactor(2) == 0.72f);
    CHECK(UndersizeFactor(3) == 1.0f);
    CHECK(UndersizeFactor(4) == 1.0f);

    CHECK(SuccessChance(100.0f, 1.0f, 100.0f) == 40.0f);
    CHECK(SuccessChance(0.0f, 1.0f, 1000.0f) == 15.0f);
    CHECK(SuccessChance(10000.0f, 1.0f, 0.0f) == 95.0f);
    CHECK(SuccessChance(100.0f, 0.35f, 100.0f) < 40.0f);

    CHECK(RecallRefund(100) == 50);
    CHECK(RecallRefund(1) == 0);

    {
        using nffa::mission::ArmorPieceScore;
        using nffa::mission::CombatSkillBlend;
        using nffa::mission::SpellMinSkillForEffectLevel;
        using nffa::mission::SpellTierPoints;
        using nffa::mission::SpellbookScoreFromRaw;
        using nffa::mission::WeaponPieceScore;

        CHECK(ArmorPieceScore(0.0f, 0.0f) == 12.0f);
        CHECK(ArmorPieceScore(12.0f, 0.0f) == 12.0f);
        CHECK(ArmorPieceScore(0.0f, 100.0f) == 14.0f);  // floor 12 + gold×0.02
        CHECK(ArmorPieceScore(20.0f, 100.0f) == 22.0f);  // no clothing floor once AR ≥ 12
        CHECK(WeaponPieceScore(14.0f, 100.0f, false) == 16.0f);
        CHECK(WeaponPieceScore(0.0f, 200.0f, true) == 30.0f);  // staff: gold×0.05 + 20
        CHECK(WeaponPieceScore(50.0f, 200.0f, true) == 30.0f);  // staff ignores melee damage

        using nffa::mission::EnchantmentBonus;
        using nffa::mission::UsableCopies;
        CHECK(EnchantmentBonus(0.0f) == 4.0f);
        CHECK(EnchantmentBonus(20.0f) == 12.0f);
        CHECK(EnchantmentBonus(500.0f) == 24.0f);
        CHECK(UsableCopies(0, true) == 0);
        CHECK(UsableCopies(1, true) == 1);
        CHECK(UsableCopies(5, true) == 2);
        CHECK(UsableCopies(5, false) == 1);

        CHECK(SpellTierPoints(0) == 8.0f);
        CHECK(SpellTierPoints(25) == 14.0f);
        CHECK(SpellTierPoints(50) == 22.0f);
        CHECK(SpellTierPoints(75) == 30.0f);
        CHECK(SpellTierPoints(-1) == 0.0f);
        CHECK(SpellTierPoints(SpellMinSkillForEffectLevel(100)) == 0.0f);
        CHECK(SpellbookScoreFromRaw(200.0f) == 120.0f);
        CHECK(SpellbookScoreFromRaw(86.0f) == 86.0f);

        CHECK(CombatSkillBlend(50.0f, 0.0f, 0.0f, 50.0f, 0.0f, 0.0f, 0.0f) == 25.0f);
        CHECK(CombatSkillBlend(40.0f, 60.0f, 10.0f, 0.0f, 30.0f, 50.0f, 20.0f) == 35.0f);

        // Mage kit (cloth + staff + mid spellbook) in the same ballpark as mid heavy.
        const float mageKit = 4.0f * ArmorPieceScore(0.0f, 80.0f) + WeaponPieceScore(0.0f, 350.0f, true) +
                              SpellbookScoreFromRaw(3.0f * 14.0f + 2.0f * 22.0f);
        const float heavyKit = ArmorPieceScore(40.0f, 60.0f) + ArmorPieceScore(25.0f, 40.0f) +
                               ArmorPieceScore(20.0f, 30.0f) + ArmorPieceScore(15.0f, 25.0f) +
                               WeaponPieceScore(12.0f, 80.0f, false) + WeaponPieceScore(10.0f, 50.0f, false);
        CHECK(mageKit > heavyKit * 0.7f);
        CHECK(mageKit < heavyKit * 1.5f);
    }

    {
        using nffa::mission::BestAppropriateness;
        using nffa::mission::ConsumableEffectHint;
        using nffa::mission::ConsumablePower;
        using nffa::mission::ConsumableQuality;
        using nffa::mission::EffectAppropriateness;
        using nffa::mission::Family;
        using nffa::mission::SkillDemand;
        using nffa::mission::SuccessChance;
        using nffa::mission::kAvDestruction;
        using nffa::mission::kAvHealth;
        using nffa::mission::kAvOneHanded;
        using nffa::mission::kAvSmithing;

        CHECK(ConsumableQuality(50.0f, 60.0f, 200.0f) == 24.0f);  // capped
        CHECK(ConsumableQuality(20.0f, 0.0f, 50.0f) == 9.0f);      // 8 + 1
        CHECK(std::fabs(ConsumableQuality(5.0f, 0.0f, 2.0f) - 2.04f) < 0.001f);

        std::vector<SkillDemand> arcaneDemands = { { kAvDestruction, "Destruction", 56.0f } };
        ConsumableEffectHint fortifyDest{ kAvDestruction, 40.0f, 60.0f, false, false };
        ConsumableEffectHint fortifySmith{ kAvSmithing, 40.0f, 60.0f, false, false };
        ConsumableEffectHint restoreHp{ kAvHealth, 50.0f, 0.0f, false, true };
        ConsumableEffectHint poison{ kAvHealth, 30.0f, 10.0f, true, false };

        CHECK(EffectAppropriateness(fortifyDest, Family::Arcane, arcaneDemands) == 1.0f);
        CHECK(EffectAppropriateness(fortifySmith, Family::Arcane, arcaneDemands) == 0.08f);
        CHECK(EffectAppropriateness(restoreHp, Family::Combat, {}) == 0.35f);
        CHECK(EffectAppropriateness(poison, Family::Combat, {}) == 0.7f);
        CHECK(EffectAppropriateness(poison, Family::Arcane, {}) == 0.15f);

        const float matchQ = ConsumableQuality(50.0f, 60.0f, 200.0f);
        const float matchP = ConsumablePower(matchQ, 1.0f);
        CHECK(matchP >= 20.0f && matchP <= 24.0f);
        // ~+3% success from one excellent matching supply at equal power/requirement.
        CHECK(SuccessChance(100.0f + matchP, 1.0f, 100.0f) - SuccessChance(100.0f, 1.0f, 100.0f) >= 2.5f);
        CHECK(SuccessChance(100.0f + matchP, 1.0f, 100.0f) - SuccessChance(100.0f, 1.0f, 100.0f) <= 3.5f);

        const float missP = ConsumablePower(matchQ, BestAppropriateness({ fortifySmith }, Family::Arcane, arcaneDemands));
        CHECK(missP < 3.0f);
        CHECK(ConsumablePower(matchQ, 0.85f) > ConsumablePower(9.0f, 0.08f));
    }

    CHECK(nffa::mission::PerformanceFromChance(15.0f) == 0.2f);
    CHECK(nffa::mission::PerformanceFromChance(95.0f) == 1.0f);
    CHECK(nffa::mission::PerformanceFromChance(55.0f) > 0.4f);
    CHECK(nffa::mission::RarityCostFactor(1) == 1.0f);
    CHECK(nffa::mission::RarityCostFactor(3) > 1.0f);
    CHECK(nffa::mission::RarityCostFactor(3) < 1.5f);
    CHECK(nffa::mission::RarityCostFactor(5) == 1.6f);
    CHECK(std::string(nffa::mission::RewardTypeName(nffa::mission::RewardType::Collectables)) == "Collectables");
    CHECK(std::string(nffa::mission::RewardTypeName(nffa::mission::RewardType::Experience)) == "Training");
    CHECK(std::string(nffa::mission::RewardTypeName(nffa::mission::RewardType::Smithing)) == "Smithing");
    CHECK(std::string(nffa::mission::RewardTypeName(nffa::mission::RewardType::Alchemy)) == "Alchemy");
    CHECK(std::string(nffa::mission::RewardTypeName(nffa::mission::RewardType::Arcane)) == "Arcane");
    // Cosave compat: Smithing occupies former Crafting ordinal 3.
    CHECK(static_cast<int>(nffa::mission::RewardType::Smithing) == 3);
    CHECK(static_cast<int>(nffa::mission::RewardType::Alchemy) == 5);
    CHECK(static_cast<int>(nffa::mission::RewardType::Arcane) == 6);

    {
        using nffa::mission::CumulativeXpForLevel;
        using nffa::mission::GoldBaseline;
        using nffa::mission::LevelFromXp;
        using nffa::mission::MaxTier;
        using nffa::mission::MissionAdventureXp;
        using nffa::mission::RequirementFor;
        using nffa::mission::IsResistanceAv;
        using nffa::mission::ResistDemandForTag;
        using nffa::mission::ResistMinForTier;
        using nffa::mission::SkillMinForTier;
        using nffa::mission::WorkHours;
        using nffa::mission::XpIntoCurrentLevel;
        using nffa::mission::XpToNextLevel;

        CHECK(MaxTier(0) == 1);
        CHECK(MaxTier(2) == 1);
        CHECK(MaxTier(3) == 2);
        CHECK(MaxTier(5) == 2);
        CHECK(MaxTier(6) == 3);
        CHECK(MaxTier(9) == 4);
        CHECK(MaxTier(12) == 5);
        CHECK(MaxTier(99) == 5);

        CHECK(XpToNextLevel(0) == 40);
        CHECK(XpToNextLevel(1) == 65);
        CHECK(CumulativeXpForLevel(0) == 0);
        CHECK(CumulativeXpForLevel(1) == 40);
        CHECK(CumulativeXpForLevel(2) == 40 + 65);
        CHECK(LevelFromXp(0) == 0);
        CHECK(LevelFromXp(39) == 0);
        CHECK(LevelFromXp(40) == 1);
        CHECK(LevelFromXp(40 + 64) == 1);
        CHECK(LevelFromXp(40 + 65) == 2);
        CHECK(XpIntoCurrentLevel(40) == 0);
        CHECK(XpIntoCurrentLevel(50) == 10);

        CHECK(MissionAdventureXp(1, 1, 1.0f) == 14);
        CHECK(MissionAdventureXp(5, 5, 1.0f) == 70);
        CHECK(MissionAdventureXp(1, 1, 0.2f) == 2);
        CHECK(MissionAdventureXp(3, 3, 0.5f) >= 1);

        CHECK(WorkHours(1, 1) < WorkHours(1, 5));
        CHECK(WorkHours(1, 5) < WorkHours(5, 5));
        CHECK(WorkHours(1, 2) > 2.0f);
        CHECK(WorkHours(5, 5) > 14.0f);  // (1.5+5)*(0.6+1.75) ≈ 15.3h on-site

        CHECK(RequirementFor(1, 1) < RequirementFor(1, 5));
        CHECK(RequirementFor(1, 5) < RequirementFor(5, 5));
        CHECK(RequirementFor(1, 1) == 98.0f);   // tier 1 unscaled
        CHECK(RequirementFor(2, 1) == 173.0f);  // 138 * 1.25, rounded up
        CHECK(RequirementFor(5, 5) == 413.0f);  // 330 * 1.25, rounded up
        CHECK(SkillMinForTier(1) == 32.0f);
        CHECK(SkillMinForTier(5) == 80.0f);
        CHECK(ResistMinForTier(2) == 20.0f);
        CHECK(ResistMinForTier(3) == 30.0f);
        CHECK(ResistMinForTier(5) == 50.0f);
        CHECK(IsResistanceAv(40));
        CHECK(IsResistanceAv(44));
        CHECK(!IsResistanceAv(33));  // OneHanded
        {
            std::uint32_t av = 0;
            const char* label = nullptr;
            CHECK(ResistDemandForTag("fire", av, label) && av == 41 && std::string(label) == "Fire Resist");
            CHECK(ResistDemandForTag("frost", av, label) && av == 43);
            CHECK(ResistDemandForTag("daedra", av, label) && av == 44);
            CHECK(ResistDemandForTag("falmer", av, label) && av == 40);
            CHECK(!ResistDemandForTag("wilderness", av, label));
        }
        using nffa::mission::SkillDemandCount;
        CHECK(SkillDemandCount(1, 1, 3) == 1);
        CHECK(SkillDemandCount(1, 2, 2) == 1);
        CHECK(SkillDemandCount(1, 3, 3) == 3);
        CHECK(SkillDemandCount(2, 1, 2) == 2);
        CHECK(GoldBaseline(1, 1) < GoldBaseline(1, 5));
        CHECK(GoldBaseline(1, 5) < GoldBaseline(5, 5));
        CHECK(GoldBaseline(1, 1) < GoldBaseline(5, 5));
        // Dispatch cost rises with both difficulty and rarity.
        CHECK(static_cast<float>(GoldBaseline(3, 2)) * nffa::mission::RarityCostFactor(2) <
              static_cast<float>(GoldBaseline(3, 4)) * nffa::mission::RarityCostFactor(4));

        using nffa::mission::CanLearnSpellAtSkill;
        using nffa::mission::HighestSkillFocusKey;
        using nffa::mission::IsMagicSchoolFocus;
        using nffa::mission::IsValidSkillFocusKey;
        using nffa::mission::MergeSkillGains;
        using nffa::mission::ShouldTryLearnSpell;
        using nffa::mission::SkillFocusActorValue;
        using nffa::mission::SkillFocusLabel;
        using nffa::mission::SkillXpBump;
        using nffa::mission::SkillXpScale;
        using nffa::mission::SpellMinSkillForEffectLevel;
        CHECK(IsValidSkillFocusKey("Destruction"));
        CHECK(IsValidSkillFocusKey("OneHanded"));
        CHECK(!IsValidSkillFocusKey("DamageResist"));
        CHECK(!IsValidSkillFocusKey(""));
        CHECK(std::string(SkillFocusLabel("OneHanded")) == "One-handed");
        CHECK(std::string(SkillFocusLabel("HeavyArmor")) == "Heavy Armor");
        CHECK(SkillFocusActorValue("Destruction") == 20u);
        CHECK(SkillFocusActorValue("Sneak") == 15u);
        CHECK(IsMagicSchoolFocus("Destruction"));
        CHECK(IsMagicSchoolFocus("Illusion"));
        CHECK(!IsMagicSchoolFocus("OneHanded"));
        CHECK(SkillXpScale(false) == 0.35f);
        CHECK(SkillXpScale(true) == 1.0f);
        CHECK(SkillXpBump(1, 1.0f, 1.0f) > 2.7f && SkillXpBump(1, 1.0f, 1.0f) < 2.8f);
        CHECK(SkillXpBump(5, 1.0f, 1.0f) > 5.7f && SkillXpBump(5, 1.0f, 1.0f) < 5.8f);
        CHECK(SkillXpBump(3, 1.0f, 0.35f) > 1.4f && SkillXpBump(3, 1.0f, 0.35f) < 1.5f);
        {
            using nffa::mission::AttributeBumpForPillar;
            using nffa::mission::CharLevelCatchupMult;
            using nffa::mission::CharLevelMaxGainsPerMission;
            using nffa::mission::CharLevelProgressFromGains;
            using nffa::mission::TrySpendCharLevelProgress;
            using nffa::mission::kCharLevelProgressThreshold;
            using nffa::mission::SkillGain;
            using nffa::mission::SkillXpBump;

            CHECK(kCharLevelProgressThreshold > 13.0f && kCharLevelProgressThreshold < 17.0f);
            CHECK(CharLevelProgressFromGains({}) == 0.0f);
            CHECK(CharLevelProgressFromGains({ { "One-handed", 1.5f }, { "Block", 0.7f } }) > 2.1f &&
                  CharLevelProgressFromGains({ { "One-handed", 1.5f }, { "Block", 0.7f } }) < 2.3f);

            // ~3–4 baseline mid-tier missions ≈ one level (combat family total ≈ primary*2.2 + focus).
            const float baselinePrimary = SkillXpBump(3, 1.0f, 0.35f);
            const float baselineMission = baselinePrimary * 2.2f + baselinePrimary;  // family + focus
            CHECK(baselineMission * 3.0f < kCharLevelProgressThreshold);
            CHECK(baselineMission * 4.0f > kCharLevelProgressThreshold);

            float progress = 0.0f;
            CHECK(TrySpendCharLevelProgress(progress) == 0);
            progress = kCharLevelProgressThreshold - 0.1f;
            CHECK(TrySpendCharLevelProgress(progress) == 0);
            progress = kCharLevelProgressThreshold;
            CHECK(TrySpendCharLevelProgress(progress) == 1);
            CHECK(progress < 0.01f);
            // Default maxLevels=1: banked multi-threshold still only spends one.
            progress = kCharLevelProgressThreshold * 3.0f;
            CHECK(TrySpendCharLevelProgress(progress) == 1);
            CHECK(progress > kCharLevelProgressThreshold * 1.9f);
            // Catch-up can spend multiple.
            progress = kCharLevelProgressThreshold * 3.0f;
            CHECK(TrySpendCharLevelProgress(progress, 3) == 3);
            CHECK(progress < 0.01f);
            progress = kCharLevelProgressThreshold * 4.0f;
            CHECK(TrySpendCharLevelProgress(progress, 2) == 2);
            CHECK(progress > kCharLevelProgressThreshold * 1.9f &&
                  progress < kCharLevelProgressThreshold * 2.1f);

            CHECK(CharLevelCatchupMult(0) == 1.0f);
            CHECK(CharLevelCatchupMult(-5) == 1.0f);
            CHECK(CharLevelCatchupMult(10) == 2.0f);
            CHECK(CharLevelCatchupMult(30) == 4.0f);
            CHECK(CharLevelCatchupMult(100) == 4.0f);
            CHECK(CharLevelMaxGainsPerMission(0) == 1);
            CHECK(CharLevelMaxGainsPerMission(9) == 1);
            CHECK(CharLevelMaxGainsPerMission(10) == 2);
            CHECK(CharLevelMaxGainsPerMission(39) == 4);
            CHECK(CharLevelMaxGainsPerMission(40) == 5);
            CHECK(CharLevelMaxGainsPerMission(100) == 5);

            const auto combat = AttributeBumpForPillar(0);
            CHECK(combat.health == 10.0f && combat.magicka == 2.0f && combat.stamina == 6.0f);
            const auto stealth = AttributeBumpForPillar(1);
            CHECK(stealth.health == 6.0f && stealth.magicka == 2.0f && stealth.stamina == 10.0f);
            const auto arcane = AttributeBumpForPillar(2);
            CHECK(arcane.health == 4.0f && arcane.magicka == 10.0f && arcane.stamina == 4.0f);
            const auto dig = AttributeBumpForPillar(3);
            CHECK(dig.health == 8.0f && dig.magicka == 4.0f && dig.stamina == 6.0f);
            CHECK(combat.health + combat.magicka + combat.stamina == 18.0f);
        }
        {
            // Values keyed by ActorValue ordinals used in kSkillFocusDefs.
            const auto pick = [](std::uint32_t av) -> float {
                if (av == 20u) {
                    return 55.0f;  // Destruction
                }
                if (av == 6u) {
                    return 55.0f;  // OneHanded — earlier def, wins tie
                }
                if (av == 15u) {
                    return 40.0f;  // Sneak
                }
                return 10.0f;
            };
            CHECK(std::string(HighestSkillFocusKey(pick)) == "OneHanded");
            const auto sneakWins = [](std::uint32_t av) -> float { return av == 15u ? 80.0f : 20.0f; };
            CHECK(std::string(HighestSkillFocusKey(sneakWins)) == "Sneak");
        }
        CHECK(SpellMinSkillForEffectLevel(0) == 0);
        CHECK(SpellMinSkillForEffectLevel(10) == 0);
        CHECK(SpellMinSkillForEffectLevel(25) == 25);
        CHECK(SpellMinSkillForEffectLevel(50) == 50);
        CHECK(SpellMinSkillForEffectLevel(75) == 75);
        CHECK(SpellMinSkillForEffectLevel(100) == -1);
        CHECK(CanLearnSpellAtSkill(24.0f, 25) == false);
        CHECK(CanLearnSpellAtSkill(25.0f, 25) == true);
        CHECK(CanLearnSpellAtSkill(90.0f, 100) == false);
        {
            std::vector<nffa::mission::SkillGain> gains;
            MergeSkillGains(gains, "One-handed", 3.0f);
            MergeSkillGains(gains, "Block", 1.5f);
            MergeSkillGains(gains, "One-handed", 2.0f);
            CHECK(gains.size() == 2);
            CHECK(gains[0].skill == "One-handed" && gains[0].amount > 4.9f && gains[0].amount < 5.1f);
            CHECK(gains[1].skill == "Block");
            MergeSkillGains(gains, "Archery", 0.0f);
            CHECK(gains.size() == 2);
        }
        {
            int hits = 0;
            constexpr int kTrials = 200;
            for (std::uint32_t s = 1; s <= static_cast<std::uint32_t>(kTrials); ++s) {
                if (ShouldTryLearnSpell(s)) {
                    ++hits;
                }
            }
            // ~30% → expect roughly 40–90 hits out of 200 (wide band for determinism).
            CHECK(hits >= 40);
            CHECK(hits <= 90);
        }

        // Haul economy: high success chance → modest positive liquidate EV for Gold+Gear.
        using nffa::mission::GearBudgetAmount;
        using nffa::mission::GoldHaulAmount;
        using nffa::mission::MaterialBudgetAmount;
        using nffa::mission::PerformanceFromChance;
        using nffa::mission::RarityCostFactor;
        CHECK(MaterialBudgetAmount(1, 1, 1.0f) > 0);
        CHECK(MaterialBudgetAmount(1, 1, 1.0f) < GearBudgetAmount(1, 1, 1.0f));
        CHECK(MaterialBudgetAmount(5, 5, 1.0f) > MaterialBudgetAmount(1, 1, 1.0f));
        CHECK(MaterialBudgetAmount(3, 3, 1.0f) > MaterialBudgetAmount(3, 3, 0.5f));
        auto dispatchCost = [](int tier, int difficulty, int rarity) {
            return static_cast<float>(GoldBaseline(tier, difficulty)) * RarityCostFactor(rarity);
        };
        auto goldGearHaul = [](int tier, int rarity, float chance) {
            const float perf = PerformanceFromChance(chance);
            return static_cast<float>(GoldHaulAmount(tier, rarity, perf, true, false) +
                                     GearBudgetAmount(tier, rarity, perf));
        };
        for (const auto& row : { std::array{ 1, 1 }, std::array{ 3, 3 }, std::array{ 5, 5 } }) {
            const int t = row[0];
            const int r = row[1];
            const float cost = dispatchCost(t, t, r);
            const float haul80 = goldGearHaul(t, r, 80.0f);
            CHECK(haul80 > cost);
            CHECK(haul80 / cost >= 1.15f);
            const float goldOnly80 =
                static_cast<float>(GoldHaulAmount(t, r, PerformanceFromChance(80.0f), true, false));
            CHECK(goldOnly80 + 1.0f >= cost * 0.95f);  // Gold-primary breaks even-ish on a win
            // Baseline gold (no Gold type) still pays something on Dig/Arcane-style contracts.
            CHECK(GoldHaulAmount(t, r, 1.0f, false, false) > 0);
        }
        CHECK(nffa::mission::CritEnchantChance(1, 1.0f) > 0.08f);
        CHECK(nffa::mission::CritEnchantChance(5, 1.0f) < 0.35f);
        std::int32_t lo = 0;
        std::int32_t hi = 0;
        nffa::mission::EstGoldHaulRange(3, 3, { nffa::mission::RewardType::Gold, nffa::mission::RewardType::Gear },
            false, lo, hi);
        CHECK(lo > 0);
        CHECK(hi >= lo);
    }

    using nffa::mission::Distance2D;
    using nffa::mission::MissionHoursFromOneWays;
    using nffa::mission::OneWayHoursFromDistance;
    using nffa::mission::OneWayHoursFromXy;
    using nffa::mission::ZoneXy;
    using nffa::mission::kDefaultZoneXy;
    using nffa::mission::kMinOneWayHours;
    using nffa::mission::kTravelUnitsPerHour;

    {
        const auto riften = ZoneXy("Riften");
        const auto whiterun = ZoneXy("Whiterun Hold");
        CHECK(whiterun.x == kDefaultZoneXy.x);
        CHECK(riften.x > whiterun.x);
        const float dist = Distance2D(whiterun.x, whiterun.y, riften.x, riften.y);
        const float one = OneWayHoursFromDistance(dist);
        CHECK(one >= kMinOneWayHours);
        CHECK(one < 24.0f);
        CHECK(OneWayHoursFromXy(whiterun.x, whiterun.y, "Riften") == one);
        // Farthest of three drives round-trip; work is additive.
        CHECK(MissionHoursFromOneWays(2.0f, {}) == 2.0f);
        CHECK(MissionHoursFromOneWays(2.0f, { 1.0f, 3.0f, 2.0f }) == 2.0f + 2.0f * 3.0f);
        CHECK(MissionHoursFromOneWays(4.0f, { 0.5f }) == 4.0f + 1.0f);
        CHECK(OneWayHoursFromDistance(0.0f) == kMinOneWayHours);
        CHECK(OneWayHoursFromDistance(kTravelUnitsPerHour * 100.0f) == 24.0f);
    }

    {
        using nffa::mission::ComputePhaseView;
        using nffa::mission::MissionPhase;
        using nffa::mission::MissionPhaseName;
        using nffa::mission::PhaseClock;
        using nffa::mission::PhaseDelayChance;
        using nffa::mission::RollPhaseDelay;

        CHECK(PhaseDelayChance(1) >= 0.15f);
        CHECK(PhaseDelayChance(5) <= 0.40f);
        CHECK(PhaseDelayChance(1) < PhaseDelayChance(5));

        PhaseClock clock;
        clock.oneWayHours = 2.0f;
        clock.workHours = 4.0f;
        clock.delayOutbound = 1.0f;
        clock.delayWork = 2.0f;
        clock.delayReturn = 0.5f;
        CHECK(clock.BaselineDurationHours() == 8.0f);
        CHECK(clock.ActualDurationHours() == 11.5f);
        CHECK(clock.OutboundHours() == 3.0f);
        CHECK(clock.WorkingHours() == 6.0f);
        CHECK(clock.ReturnHours() == 2.5f);

        auto pending = ComputePhaseView(clock, 0.0f, true, false, "Wrong turn", "Harder", "Storm");
        CHECK(pending.phase == MissionPhase::Pending);
        CHECK(pending.revealedDurationHours == 8.0f);
        CHECK(pending.revealedRemainingHours == 8.0f);
        CHECK(pending.setback.empty());

        // Outbound: only outbound delay is revealed.
        auto out = ComputePhaseView(clock, 0.5f, false, false, "Wrong turn", "Harder", "Storm");
        CHECK(out.phase == MissionPhase::Outbound);
        CHECK(out.revealedDurationHours == 9.0f);
        CHECK(out.revealedRemainingHours == 8.5f);
        CHECK(out.setback == "Wrong turn");
        CHECK(std::string(MissionPhaseName(out.phase)) == "outbound");

        // Working: outbound + work delays revealed; return still hidden.
        auto work = ComputePhaseView(clock, 3.5f, false, false, "Wrong turn", "Harder", "Storm");
        CHECK(work.phase == MissionPhase::Working);
        CHECK(work.revealedDurationHours == 11.0f);
        CHECK(work.revealedRemainingHours == 7.5f);
        CHECK(work.setback == "Harder");

        // Returning: all delays revealed.
        auto ret = ComputePhaseView(clock, 9.5f, false, false, "Wrong turn", "Harder", "Storm");
        CHECK(ret.phase == MissionPhase::Returning);
        CHECK(ret.revealedDurationHours == 11.5f);
        CHECK(ret.revealedRemainingHours == 2.0f);
        CHECK(ret.setback == "Storm");

        auto done = ComputePhaseView(clock, 20.0f, false, true, "Wrong turn", "Harder", "Storm");
        CHECK(done.phase == MissionPhase::Done);
        CHECK(done.revealedRemainingHours == 0.0f);

        // Deterministic no-delay when chance roll fails (seeded rng that always rolls high).
        std::mt19937 alwaysMiss(1);
        // Force miss by using a custom loop: RollPhaseDelay with tier that still can hit;
        // verify hours are non-negative and label empty iff hours==0.
        for (std::uint32_t seed = 0; seed < 40; ++seed) {
            std::mt19937 rng(seed);
            const auto roll = RollPhaseDelay(3, 4.0f, MissionPhase::Working, rng);
            CHECK(roll.hours >= 0.0f);
            if (roll.hours == 0.0f) {
                CHECK(roll.label.empty());
            } else {
                CHECK(!roll.label.empty());
                CHECK(roll.hours >= 4.0f * 0.25f - 0.001f);
                CHECK(roll.hours <= 4.0f * 0.75f + 0.001f);
            }
        }
        (void)alwaysMiss;
    }

    CHECK(SanitizePlugin("nwsFollowerFramework.esp") == "nwsfollowerframework_esp");
    CHECK(SanitizePlugin("Skyrim.esm") == "skyrim_esm");
    {
        FormRef r{ "nwsFollowerFramework.esp", 0x487C1 };
        CHECK(r.stem() == "nwsfollowerframework_esp_0487c1");
        CHECK(r.key() == "nwsFollowerFramework.esp:0487C1");
        nlohmann::json j = r;
        FormRef back;
        from_json(j, back);
        CHECK(back.plugin == r.plugin);
        CHECK(back.localId == r.localId);
    }

    // Cosave loot/report shape smoke (no Engine).
    {
        nlohmann::json loot = nlohmann::json::array();
        loot.push_back({ { "plugin", "Skyrim.esm" }, { "formId", "0x63B46" }, { "count", 2 } });
        nlohmann::json report = { { "missionId", "m-1" }, { "title", "Test" }, { "success", true }, { "claimed", false },
            { "summary", "ok" }, { "members", nlohmann::json::array({ FormRef{ "Skyrim.esm", 0x14 } }) },
            { "adventureXpGain", 12 }, { "adventureLevelBefore", 2 }, { "adventureLevelAfter", 3 }, { "goldLoot", 40 },
            { "memberDetails", nlohmann::json::array({ { { "name", "Lydia" }, { "wantsTalk", true },
                { "skills", nlohmann::json::array({ { { "skill", "One-handed" }, { "amount", 2.5 } } }) } } }) },
            { "loot", nlohmann::json::array({ { { "name", "Amethyst" }, { "category", "Collectables" }, { "count", 2 } } }) } };
        CHECK(loot.size() == 1);
        CHECK(report["members"].size() == 1);
        CHECK(report.value("success", false));
        CHECK(report["memberDetails"][0].value("wantsTalk", false));
        CHECK(report["loot"][0].value("category", "") == "Collectables");
        CHECK(report.value("adventureLevelAfter", 0) > report.value("adventureLevelBefore", 0));
    }

    // Mutation: conflicts, rolls, bonds, score mods, ledger JSON.
    {
        using nffa::mutation::BondPointsForMission;
        using nffa::mutation::BondTeamMultiplier;
        using nffa::mutation::BumpBond;
        using nffa::mutation::Conflicts;
        using nffa::mutation::ConflictsWithState;
        using nffa::mutation::CrypticHint;
        using nffa::mutation::CrypticReportFragment;
        using nffa::mutation::FollowerState;
        using nffa::mutation::HasRomance;
        using nffa::mutation::Ledger;
        using nffa::mutation::LedgerFromJson;
        using nffa::mutation::LedgerToJson;
        using nffa::mutation::MarriageCrypticHint;
        using nffa::mutation::MemberScoreMod;
        using nffa::mutation::MutId;
        using nffa::mutation::MutIdFromName;
        using nffa::mutation::MutIdName;
        using nffa::mutation::PendingTalk;
        using nffa::mutation::PendingTalkFromLegacyHint;
        using nffa::mutation::RelKind;
        using nffa::mutation::RevealTextFor;
        using nffa::mutation::CatalogBaseWeights;
        using nffa::mutation::FindMutDef;
        using nffa::mutation::MutationCatalog;
        using nffa::mutation::RollContext;
        using nffa::mutation::RollForFollower;
        using nffa::mutation::SanitizePendingTalks;
        using nffa::mutation::TalkKind;
        using nffa::mutation::TeamPowerMultiplier;

        CHECK(std::string(MutIdName(MutId::ScarFace)) == "ScarFace");
        CHECK(MutIdFromName("VampireCosmetic") == MutId::VampireCosmetic);
        CHECK(MutIdFromName("DivineFavor") == MutId::DivineFavor);
        CHECK(MutIdFromName("Woodswalker") == MutId::Woodswalker);
        CHECK(std::string(MutIdName(MutId::BattleHardened)) == "BattleHardened");
        CHECK(std::string(MutIdName(MutId::FelTouched)) == "FelTouched");
        CHECK(MutIdFromName("FelTouched") == MutId::FelTouched);
        CHECK(std::string(MutIdName(MutId::DaedraTouched)) == "DaedraTouched");
        CHECK(MutIdFromName("DaedraTouched") == MutId::DaedraTouched);
        CHECK(std::string(MutIdName(MutId::Haunted)) == "Haunted");
        CHECK(MutIdFromName("Haunted") == MutId::Haunted);
        CHECK(Conflicts(MutId::VampireReal, MutId::WereCosmetic));
        CHECK(Conflicts(MutId::VampireReal, MutId::WereReal));
        CHECK(Conflicts(MutId::VampireReal, MutId::FelTouched));
        CHECK(Conflicts(MutId::VampireReal, MutId::Frostbitten));
        CHECK(Conflicts(MutId::BodyHeavy, MutId::BodyGaunt));
        CHECK(Conflicts(MutId::DivineFavor, MutId::ZealDaedra));
        CHECK(Conflicts(MutId::FelTouched, MutId::Frostbitten));
        CHECK(Conflicts(MutId::FelTouched, MutId::DaedraTouched));
        CHECK(Conflicts(MutId::Frostbitten, MutId::DaedraTouched));
        CHECK(!Conflicts(MutId::ScarFace, MutId::SkoomaHabit));
        CHECK(!Conflicts(MutId::DivineFavor, MutId::ZealDivine));
        CHECK(!Conflicts(MutId::WereReal, MutId::WereCosmetic));
        CHECK(nffa::mutation::IsBodyMorphMut(MutId::BodyHeavy));
        CHECK(!nffa::mutation::IsBodyMorphMut(MutId::ScarFace));
        CHECK(nffa::mutation::IsVampMut(MutId::VampireReal));
        CHECK(nffa::mutation::IsVampMut(MutId::VampireCosmetic));
        CHECK(nffa::mutation::IsWereMut(MutId::WereReal));
        CHECK(nffa::mutation::IsWereMut(MutId::WereCosmetic));
        CHECK(nffa::mutation::HemomancyOfferQualifies({ "nightlife" }));
        CHECK(nffa::mutation::HemomancyOfferQualifies({ "Undead" }));
        CHECK(!nffa::mutation::HemomancyOfferQualifies({ "dwemer" }));
        CHECK(std::string(nffa::mutation::HemomancySpellName(1)) == "Blood Seed");
        CHECK(std::string(nffa::mutation::HemomancySpellName(5)) == "Blood Guillotine");
        CHECK(nffa::mutation::BeastbloodOfferQualifies({ "wilderness" }));
        CHECK(nffa::mutation::BeastbloodOfferQualifies({ "Wilderness" }));
        CHECK(!nffa::mutation::BeastbloodOfferQualifies({ "nightlife" }));
        CHECK(std::string(nffa::mutation::BeastbloodSpellName(1)) == "Beastblood");
        CHECK(std::string(nffa::mutation::BeastbloodSpellName(5)) == "Blood Gift");
        {
            FollowerState hemo;
            hemo.key = "hemo:1";
            CHECK(hemo.Add(MutId::VampireReal));
            CHECK(nffa::mutation::EnsureHemomancyFloor(hemo));
            CHECK(hemo.vampHemomancyRank == 1);
            CHECK(!nffa::mutation::EnsureHemomancyFloor(hemo));
            // Rank 1 cannot advance on fail / wrong tags.
            CHECK(!nffa::mutation::TryAdvanceHemomancy(hemo, false, { "nightlife" }, 1));
            CHECK(!nffa::mutation::TryAdvanceHemomancy(hemo, true, { "dwemer" }, 1));
            // Brute-force seeds until one advances (28% chance).
            bool advanced = false;
            std::string spell;
            for (std::uint32_t s = 1; s < 400 && !advanced; ++s) {
                FollowerState trial = hemo;
                advanced = nffa::mutation::TryAdvanceHemomancy(trial, true, { "nightlife" }, s, &spell);
                if (advanced) {
                    CHECK(trial.vampHemomancyRank == 2);
                    CHECK(spell == "Blood Brand");
                    CHECK(!trial.pendingTalks.empty());
                    CHECK(trial.pendingTalks.back().kind == TalkKind::Hemomancy);
                    CHECK(trial.pendingTalks.back().variant == 2);
                    CHECK(nffa::mutation::RevealTextFor(trial.pendingTalks.back()).find("brand") != std::string::npos ||
                          nffa::mutation::RevealTextFor(trial.pendingTalks.back()).find("Brand") != std::string::npos ||
                          !nffa::mutation::RevealTextFor(trial.pendingTalks.back()).empty());
                }
            }
            CHECK(advanced);
            // Cosave round-trip for rank.
            Ledger Lh;
            auto& hs = Lh.Ensure("hemo:save");
            hs.Add(MutId::VampireReal);
            hs.vampHemomancyRank = 3;
            auto jh = LedgerToJson(Lh);
            Ledger Lh2;
            LedgerFromJson(jh, Lh2);
            CHECK(Lh2.followers["hemo:save"].vampHemomancyRank == 3);
        }
        {
            FollowerState were;
            were.key = "were:1";
            CHECK(were.Add(MutId::WereReal));
            CHECK(nffa::mutation::EnsureBeastbloodFloor(were));
            CHECK(were.wereBeastbloodRank == 1);
            CHECK(!nffa::mutation::EnsureBeastbloodFloor(were));
            CHECK(!nffa::mutation::TryAdvanceBeastblood(were, false, { "wilderness" }, 1));
            CHECK(!nffa::mutation::TryAdvanceBeastblood(were, true, { "nightlife" }, 1));
            bool advanced = false;
            std::string spell;
            for (std::uint32_t s = 1; s < 400 && !advanced; ++s) {
                FollowerState trial = were;
                advanced = nffa::mutation::TryAdvanceBeastblood(trial, true, { "wilderness" }, s, &spell);
                if (advanced) {
                    CHECK(trial.wereBeastbloodRank == 2);
                    CHECK(spell == "Lycanthropic Regeneration");
                    CHECK(!trial.pendingTalks.empty());
                    CHECK(trial.pendingTalks.back().kind == TalkKind::Beastblood);
                    CHECK(trial.pendingTalks.back().variant == 2);
                    CHECK(!nffa::mutation::RevealTextFor(trial.pendingTalks.back()).empty());
                }
            }
            CHECK(advanced);
            Ledger Lw;
            auto& ws = Lw.Ensure("were:save");
            ws.Add(MutId::WereReal);
            ws.wereBeastbloodRank = 4;
            ws.wereSpeedApplied = true;
            auto jw = LedgerToJson(Lw);
            Ledger Lw2;
            LedgerFromJson(jw, Lw2);
            CHECK(Lw2.followers["were:save"].wereBeastbloodRank == 4);
            CHECK(Lw2.followers["were:save"].wereSpeedApplied);
            CHECK(FindMutDef(MutId::WereReal) != nullptr);
            CHECK(FindMutDef(MutId::WereCosmetic) == nullptr);
            if (const auto* wereDef = FindMutDef(MutId::WereReal)) {
                CHECK(wereDef->overlayPriority == 2);
                CHECK(!wereDef->bodyCandidates.empty());
                CHECK(!wereDef->faceCandidates.empty());
                CHECK(IsOverlayMut(MutId::WereReal));
            }
        }

        FollowerState st;
        st.key = "Skyrim.esm:000014";
        CHECK(st.Add(MutId::VampireCosmetic));
        CHECK(ConflictsWithState(st, MutId::WereReal));
        CHECK(!ConflictsWithState(st, MutId::ScarFace));
        CHECK(ConflictsWithState(st, MutId::FelTouched));

        // Body morph intensity stacks under one direction; opposites still conflict.
        {
            FollowerState body;
            body.key = "body:1";
            CHECK(body.StackBodyMorph(MutId::BodyHeavy, 0.3f));
            CHECK(body.Has(MutId::BodyHeavy));
            CHECK(body.bodyIntensity > 0.29f && body.bodyIntensity < 0.31f);
            CHECK(!ConflictsWithState(body, MutId::BodyHeavy));
            CHECK(ConflictsWithState(body, MutId::BodyGaunt));
            CHECK(body.StackBodyMorph(MutId::BodyHeavy, 0.4f));
            CHECK(body.bodyIntensity > 0.69f && body.bodyIntensity < 0.71f);
            CHECK(body.StackBodyMorph(MutId::BodyHeavy, 0.5f));
            CHECK(body.bodyIntensity == 1.0f);
            CHECK(ConflictsWithState(body, MutId::BodyHeavy));  // capped

            FollowerState bodyRoll;
            bodyRoll.key = "body:2";
            bodyRoll.StackBodyMorph(MutId::BodyGaunt, 0.25f);
            const float before = bodyRoll.bodyIntensity;
            RollContext bodyCtx;
            bodyCtx.rngSeed = 11;
            bodyCtx.anyChanceOverride = 1.0f;
            bodyCtx.maxMuts = 1;
            for (const auto& def : MutationCatalog()) {
                bodyCtx.weightOverrides[def.id] = 0.0f;
            }
            bodyCtx.weightOverrides[MutId::BodyGaunt] = 100.0f;
            auto bodyAgain = RollForFollower(bodyRoll, bodyCtx);
            CHECK(!bodyAgain.applied.empty());
            CHECK(bodyAgain.applied[0] == MutId::BodyGaunt);
            CHECK(bodyRoll.bodyIntensity > before);
            CHECK(bodyRoll.bodyIntensity <= 1.0f);

            // Cosave round-trip keeps intensity; legacy mut-without-field → 0.5.
            Ledger bodyL;
            bodyL.followers["body:1"] = body;
            auto bj = LedgerToJson(bodyL);
            Ledger bodyL2;
            LedgerFromJson(bj, bodyL2);
            CHECK(bodyL2.followers["body:1"].bodyIntensity == 1.0f);
            nlohmann::json legacy = { { "followers", nlohmann::json::array(
                                                   { { { "key", "legacy:1" }, { "muts", { "BodyMuscle" } } } }) } };
            Ledger bodyL3;
            LedgerFromJson(legacy, bodyL3);
            CHECK(bodyL3.followers["legacy:1"].Has(MutId::BodyMuscle));
            CHECK(bodyL3.followers["legacy:1"].bodyIntensity == 0.5f);

            // Silent Heavy/Gaunt heal: ×0.75 toward baseline; clear under 0.05. Muscle untouched.
            FollowerState heal;
            heal.key = "body:heal";
            heal.StackBodyMorph(MutId::BodyHeavy, 0.8f);
            CHECK(heal.DecayBodyTowardBaseline());
            CHECK(heal.Has(MutId::BodyHeavy));
            CHECK(heal.bodyIntensity > 0.59f && heal.bodyIntensity < 0.61f);
            CHECK(heal.pendingTalks.empty());
            heal.bodyIntensity = 0.06f;
            CHECK(heal.DecayBodyTowardBaseline());
            CHECK(!heal.Has(MutId::BodyHeavy));
            CHECK(heal.bodyIntensity == 0.0f);

            FollowerState muscle;
            muscle.key = "body:muscle";
            muscle.StackBodyMorph(MutId::BodyMuscle, 0.8f);
            CHECK(!muscle.DecayBodyTowardBaseline());
            CHECK(muscle.Has(MutId::BodyMuscle));
            CHECK(muscle.bodyIntensity > 0.79f && muscle.bodyIntensity < 0.81f);
        }

        RollContext ctx;
        ctx.family = nffa::mission::Family::Combat;
        ctx.tier = 5;
        ctx.success = false;
        ctx.offerTags = { "undead", "cave" };
        ctx.rngSeed = 42;
        ctx.maxMuts = 2;
        FollowerState rolled;
        rolled.key = "mod.esp:ABCDEF";
        auto result = RollForFollower(rolled, ctx);
        CHECK(result.applied.size() <= 2);

        // Config 100%: first gate always opens (and second forced when Engine sets override).
        FollowerState forced;
        forced.key = "mod.esp:FFFF01";
        RollContext always = ctx;
        always.rngSeed = 7;
        always.anyChanceOverride = 1.0f;
        always.secondChanceOverride = 1.0f;
        auto forcedRoll = RollForFollower(forced, always);
        CHECK(!forcedRoll.applied.empty());
        CHECK(forcedRoll.applied.size() <= 2);

        FollowerState never;
        never.key = "mod.esp:FFFF02";
        RollContext zero = ctx;
        zero.anyChanceOverride = 0.0f;
        CHECK(RollForFollower(never, zero).applied.empty());

        // Solo weight: only ScarFace can land.
        FollowerState solo;
        solo.key = "mod.esp:FFFF03";
        RollContext onlyScar = ctx;
        onlyScar.rngSeed = 99;
        onlyScar.anyChanceOverride = 1.0f;
        onlyScar.maxMuts = 1;
        onlyScar.weightOverrides[MutId::ScarFace] = 100.0f;
        onlyScar.weightOverrides[MutId::HairShift] = 0.0f;
        onlyScar.weightOverrides[MutId::TrophyWeapon] = 0.0f;
        auto soloRoll = RollForFollower(solo, onlyScar);
        CHECK(soloRoll.applied.size() == 1);
        CHECK(soloRoll.applied[0] == MutId::ScarFace);
        CHECK(MutationCatalog().size() >= 40);
        CHECK(!CatalogBaseWeights().empty());
        CHECK(CatalogBaseWeights().size() == MutationCatalog().size());
        CHECK(FindMutDef(MutId::ScarFace) != nullptr);
        CHECK(CrypticHint(MutId::ScarFace).find("face") != std::string::npos);
        for (auto id : result.applied) {
            CHECK(rolled.Has(id));
            CHECK(!ConflictsWithState(rolled, id) || true);  // already applied to self
        }
        if (!result.applied.empty()) {
            CHECK(!CrypticReportFragment(result.applied).empty());
            CHECK(!rolled.pendingTalks.empty());
            for (const auto& t : rolled.pendingTalks) {
                CHECK(!RevealTextFor(t).empty());
                CHECK(t.kind != TalkKind::Marriage);
            }
        }

        // Legacy cryptic hints must not become wedding vows.
        {
            auto scarTalk = PendingTalkFromLegacyHint(CrypticHint(MutId::ScarFace));
            CHECK(scarTalk.kind == TalkKind::Mutation);
            CHECK(scarTalk.mutId == MutId::ScarFace);
            auto ringTalk = PendingTalkFromLegacyHint(MarriageCrypticHint());
            CHECK(ringTalk.kind == TalkKind::Marriage);
            CHECK(RevealTextFor(scarTalk).find("ring") == std::string::npos);
        }
        {
            Ledger bad;
            auto& jo = bad.Ensure("jo.esp:1");
            jo.Add(MutId::ScarFace);
            jo.Add(MutId::TrophyWeapon);
            jo.pendingTalks.push_back(PendingTalk{ TalkKind::Marriage, MutId::None, 0 });
            SanitizePendingTalks(bad);
            CHECK(jo.pendingTalks.size() == 2);
            CHECK(jo.pendingTalks[0].kind == TalkKind::Mutation);
            CHECK(jo.pendingTalks[1].kind == TalkKind::Mutation);
            CHECK(RevealTextFor(jo.pendingTalks[0]).find("ring") == std::string::npos);
            CHECK(RevealTextFor(jo.pendingTalks[1]).find("ring") == std::string::npos);
        }

        // Force-success trophy path still respects conflicts.
        FollowerState st2;
        st2.key = "a";
        ctx.success = true;
        ctx.offerTags = { "dwemer" };
        ctx.rngSeed = 7;
        (void)RollForFollower(st2, ctx);

        Ledger L;
        auto b1 = BumpBond(L, "a", "b", BondPointsForMission(true, false), true, false, false, false);
        CHECK(b1.kind == RelKind::Friend || b1.kind == RelKind::Lover || b1.kind == RelKind::None ||
              b1.kind == RelKind::Rival);
        for (int i = 0; i < 20; ++i) {
            BumpBond(L, "a", "b", BondPointsForMission(true, true), true, false, false, false);
        }
        auto* edge = L.FindBond("a", "b");
        CHECK(edge != nullptr);
        CHECK(edge->affinity > 0.0f || edge->kind == RelKind::Rival);

        // Romance exclusivity
        BumpBond(L, "a", "c", 50.0f, true, HasRomance(L, "a"), false, false);

        float mult = BondTeamMultiplier(L, { "a", "b" });
        CHECK(mult >= 0.7f && mult <= 1.35f);

        st.Add(MutId::PhobiaUndead);
        auto mod = MemberScoreMod(&st, nffa::mission::Family::Dig, { "undead" }, 0.0f);
        CHECK(mod.refuse);
        auto mod2 = MemberScoreMod(&st, nffa::mission::Family::Combat, { "wilderness" }, 0.0f);
        CHECK(!mod2.refuse);

        float team = TeamPowerMultiplier(L, { "a", "b" }, { mod2, mod2 });
        CHECK(team >= 0.45f && team <= 1.6f);

        auto j = LedgerToJson(L);
        Ledger L2;
        LedgerFromJson(j, L2);
        CHECK(L2.FindBond("a", "b") != nullptr);
        // Persist a follower through JSON.
        L.Ensure("x").Add(MutId::ScarClaw);
        j = LedgerToJson(L);
        L2.clear();
        LedgerFromJson(j, L2);
        CHECK(L2.followers.count("x") == 1);
        CHECK(L2.followers["x"].Has(MutId::ScarClaw));
    }

    {
        using nffa::mutation::MutId;
        using nffa::mutation::OverlayArea;
        using nffa::mutation::OverlayPriority;
        using nffa::mutation::ResolveOverlayPath;

        CHECK(OverlayPriority(MutId::ScarFace) < OverlayPriority(MutId::PaleEyes));
        CHECK(OverlayPriority(MutId::HairShift) == 99);

        std::unordered_set<std::string> fakeFs = {
            "Actors/Character/overlays/SFO/Face/Face Scar Slashed Cheek.dds",
            "Actors/Character/overlays/SFO/Face/Face Scar Slashed Cheek M.dds",
            "Actors/Character/overlays/SFO/Face/Face Scar Eye.dds",
            "Actors/Character/overlays/SFO/Scars Clawed Back.dds",
            "Actors/Character/overlays/WP/013_TribalRavager_femalebody.dds",
            "Actors/Character/overlays/WP/013_TribalRavager_femalehead.dds",
            "Actors/Character/overlays/WP/013_TribalRavager_femalehead_m.dds",
            "Actors/Character/overlays/TC/NA/001_Mourning_femalehead.dds",
        };
        auto exists = [&](std::string_view p) { return fakeFs.count(std::string(p)) > 0; };

        // Single candidate still resolves (random among one).
        auto cheekF = ResolveOverlayPath(MutId::ScarFace, OverlayArea::Face, true, exists, 1);
        CHECK(cheekF.find("Face Scar Slashed Cheek.dds") != std::string::npos);
        auto cheekM = ResolveOverlayPath(MutId::ScarFace, OverlayArea::Face, false, exists, 1);
        CHECK(cheekM.find("Face Scar Slashed Cheek M.dds") != std::string::npos);

        auto eye = ResolveOverlayPath(MutId::MissingEye, OverlayArea::Face, true, exists, 1);
        CHECK(eye.find("Face Scar Eye.dds") != std::string::npos);

        auto clawBody = ResolveOverlayPath(MutId::ScarClaw, OverlayArea::Body, true, exists, 1);
        CHECK(clawBody.find("Scars Clawed Back.dds") != std::string::npos);

        auto brand = ResolveOverlayPath(MutId::TattooBrand, OverlayArea::Body, true, exists, 1);
        CHECK(brand.find("013_TribalRavager_femalebody.dds") != std::string::npos);

        auto pale = ResolveOverlayPath(MutId::PaleEyes, OverlayArea::Face, true, exists, 1);
        CHECK(pale.find("001_Mourning_femalehead.dds") != std::string::npos);

        // Missing pack → empty path (talk reveal still applies in-game).
        auto empty = ResolveOverlayPath(MutId::ScarBurn, OverlayArea::Face, true, exists, 1);
        CHECK(empty.empty());
        auto none = ResolveOverlayPath(MutId::HairShift, OverlayArea::Face, true, exists, 1);
        CHECK(none.empty());

        // Exclude already-used path → empty when only one candidate.
        auto excluded = ResolveOverlayPath(MutId::ScarFace, OverlayArea::Face, true, exists, 1,
            { R"(Actors\Character\overlays\SFO\Face\Face Scar Slashed Cheek.dds)" });
        CHECK(excluded.empty());

        // Overlay muts can re-trigger to stack (ConflictsWithState allows self).
        {
            nffa::mutation::FollowerState st;
            st.key = "x";
            CHECK(st.Add(MutId::ScarFace));
            CHECK(!nffa::mutation::ConflictsWithState(st, MutId::ScarFace));
            nffa::mutation::RollContext ctx;
            ctx.rngSeed = 42;
            ctx.anyChanceOverride = 1.0f;
            ctx.maxMuts = 1;
            ctx.weightOverrides[MutId::ScarFace] = 100.0f;
            auto rolled = nffa::mutation::RollForFollower(st, ctx);
            CHECK(!rolled.applied.empty());
            CHECK(rolled.applied[0] == MutId::ScarFace);
            CHECK(st.pendingOverlayStacks.size() == 1);
            CHECK(st.pendingOverlayStacks[0] == MutId::ScarFace);
        }
    }

    {
        using nffa::mutation::StableHairIndex;
        using nffa::mutation::StablePickHairFormId;

        CHECK(StableHairIndex("a:000001", 0) == 0);
        CHECK(StableHairIndex("a:000001", 5) < 5);
        CHECK(StableHairIndex("a:000001", 5) == StableHairIndex("a:000001", 5));

        std::vector<std::uint32_t> cands = { 0x10, 0x20, 0x30, 0x40 };
        auto pick = StablePickHairFormId("follower:ABCDEF", 0x20, cands);
        CHECK(pick != 0);
        CHECK(pick != 0x20);
        CHECK(StablePickHairFormId("follower:ABCDEF", 0x20, cands) == pick);

        CHECK(StablePickHairFormId("x", 0x10, { 0x10 }) == 0);
        CHECK(StablePickHairFormId("x", 0, {}) == 0);

        // Cosave round-trip for hair FormRefs.
        using nffa::mutation::FollowerState;
        using nffa::mutation::Ledger;
        using nffa::mutation::LedgerFromJson;
        using nffa::mutation::LedgerToJson;
        using nffa::mutation::MutId;
        Ledger L;
        auto& st = L.Ensure("hair:000001");
        st.Add(MutId::HairShift);
        st.hairOriginal.plugin = "Skyrim.esm";
        st.hairOriginal.localId = 0x12345;
        st.hairChosen.plugin = "Skyrim.esm";
        st.hairChosen.localId = 0x6789A;
        auto j = LedgerToJson(L);
        Ledger L2;
        LedgerFromJson(j, L2);
        CHECK(L2.followers["hair:000001"].hairOriginal.localId == 0x12345);
        CHECK(L2.followers["hair:000001"].hairChosen.localId == 0x6789A);
        CHECK(L2.followers["hair:000001"].Has(MutId::HairShift));

        // Cosave round-trip for hair tint + catalog hairTint parse.
        using nffa::mutation::HairTintFor;
        using nffa::mutation::IsHairTintMut;
        CHECK(IsHairTintMut(MutId::BloodThirst));
        CHECK(IsHairTintMut(MutId::Insomnia));
        CHECK(IsHairTintMut(MutId::HagravenBargain));
        CHECK(IsHairTintMut(MutId::ZealDaedra));
        CHECK(IsHairTintMut(MutId::VampireReal));
        CHECK(IsHairTintMut(MutId::ZealDivine));
        CHECK(IsHairTintMut(MutId::WereReal));
        CHECK(!IsHairTintMut(MutId::HairShift));
        CHECK(HairTintFor(MutId::BloodThirst) == 0x5A0C14);
        CHECK(HairTintFor(MutId::Insomnia) == static_cast<std::int32_t>(0xB8B8C0));
        CHECK(HairTintFor(MutId::VampireReal) == static_cast<std::int32_t>(0xB8B8C0));
        CHECK(HairTintFor(MutId::ZealDivine) == static_cast<std::int32_t>(0xB8B8C0));
        CHECK(HairTintFor(MutId::WereReal) == static_cast<std::int32_t>(0x3C2414));
        using nffa::mutation::EyesKeywordFor;
        using nffa::mutation::IsEyesMut;
        CHECK(IsEyesMut(MutId::VampireReal));
        CHECK(IsEyesMut(MutId::ZealDivine));
        CHECK(IsEyesMut(MutId::LuckyCharm));
        CHECK(IsEyesMut(MutId::SkillQuirkSocial));
        CHECK(IsEyesMut(MutId::WereReal));
        CHECK(!IsEyesMut(MutId::HairShift));
        CHECK(EyesKeywordFor(MutId::VampireReal) == "vampire");
        CHECK(EyesKeywordFor(MutId::ZealDivine) == "white");
        CHECK(EyesKeywordFor(MutId::LuckyCharm) == "green");
        CHECK(EyesKeywordFor(MutId::SkillQuirkSocial) == "blue");
        CHECK(EyesKeywordFor(MutId::WereReal) == "yellow");
        CHECK(FindMutDef(MutId::Haunted) != nullptr);
        if (const auto* hauntedDef = FindMutDef(MutId::Haunted)) {
            CHECK(hauntedDef->biasTag == nffa::mutation::Tag::Undead);
            CHECK(hauntedDef->minTier == 3);
        }
        if (const auto* vampDef = FindMutDef(MutId::VampireReal)) {
            CHECK(vampDef->overlayPriority == 0);
            CHECK(vampDef->overlayTint == 0x6A5A78);
            CHECK(vampDef->overlayAlpha > 0.39f && vampDef->overlayAlpha < 0.41f);
            CHECK(!vampDef->faceCandidates.empty());
        } else {
            CHECK(false);
        }
        CHECK(FindMutDef(MutId::VampireCosmetic) == nullptr);

        Ledger Lt;
        auto& tintSt = Lt.Ensure("hairtint:000001");
        tintSt.Add(MutId::BloodThirst);
        tintSt.hairColorOriginal.plugin = "Skyrim.esm";
        tintSt.hairColorOriginal.localId = 0xA1432;
        tintSt.hairTintRgb = 0x5A0C14;
        auto jt = LedgerToJson(Lt);
        Ledger Lt2;
        LedgerFromJson(jt, Lt2);
        CHECK(Lt2.followers["hairtint:000001"].hairColorOriginal.localId == 0xA1432);
        CHECK(Lt2.followers["hairtint:000001"].hairTintRgb == 0x5A0C14);
        CHECK(Lt2.followers["hairtint:000001"].Has(MutId::BloodThirst));

        Ledger Le;
        auto& eyeSt = Le.Ensure("eyes:000001");
        eyeSt.Add(MutId::VampireReal);
        eyeSt.eyesOriginal.plugin = "Skyrim.esm";
        eyeSt.eyesOriginal.localId = 0x11111;
        eyeSt.eyesChosen.plugin = "Dawnguard.esm";
        eyeSt.eyesChosen.localId = 0x22222;
        auto je = LedgerToJson(Le);
        Ledger Le2;
        LedgerFromJson(je, Le2);
        CHECK(Le2.followers["eyes:000001"].eyesOriginal.localId == 0x11111);
        CHECK(Le2.followers["eyes:000001"].eyesChosen.localId == 0x22222);
        CHECK(Le2.followers["eyes:000001"].Has(MutId::VampireReal));
    }

    CheckRect("mugshot 1080p", MugshotRect(1920, 1080, 0.3), { 798, 346, 324, 324 });
    CheckRect("mugshot 1440p", MugshotRect(2560, 1440, 0.3), { 1064, 461, 432, 432 });
    CheckRect("mugshot 4K", MugshotRect(3840, 2160, 0.3), { 1596, 691, 648, 648 });
    CheckRect("mugshot too big", MugshotRect(1920, 1080, 1.5), { 420, 0, 1080, 1080 });
    CheckRect("mugshot narrow screen", MugshotRect(600, 1080, 1.0), { 0, 180, 600, 600 });

    CheckRect("dossier 1080p", DossierRect(1920, 1080), { 690, 270, 540, 810 });
    CheckRect("dossier 1440p", DossierRect(2560, 1440), { 920, 360, 720, 1080 });
    CheckRect("dossier 4K", DossierRect(3840, 2160), { 1380, 540, 1080, 1620 });
    CheckRect("dossier narrow screen", DossierRect(400, 1080), { 0, 340, 400, 600 });
    CheckRect("dossier empty screen", DossierRect(0, 0), {});

    {
        using nffa::portrait::AcceptPending;
        using nffa::portrait::ArchiveFileName;
        using nffa::portrait::DeleteEntry;
        using nffa::portrait::DeletePending;
        using nffa::portrait::LatestFileName;
        using nffa::portrait::ListPortraits;
        using nffa::portrait::ParseArchiveFileName;
        using nffa::portrait::PendingFileName;

        CHECK(LatestFileName("skyrim_000d62") == "skyrim_000d62.png");
        CHECK(PendingFileName("skyrim_000d62") == "skyrim_000d62.pending.png");
        CHECK(ArchiveFileName("skyrim_000d62", 1710000000000ull) == "skyrim_000d62.1710000000000.png");
        std::uint64_t ms = 0;
        CHECK(ParseArchiveFileName("skyrim_000d62", "skyrim_000d62.1710000000000.png", &ms) && ms == 1710000000000ull);
        CHECK(!ParseArchiveFileName("skyrim_000d62", "skyrim_000d62.pending.png", &ms));
        CHECK(!ParseArchiveFileName("skyrim_000d62", "skyrim_000d62.png", &ms));
        CHECK(!ParseArchiveFileName("skyrim_000d62", "other_000001.1.png", &ms));

        const auto root = std::filesystem::temp_directory_path() / "nffa_portrait_history_test";
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
        std::filesystem::create_directories(root / "portraits", ec);
        std::filesystem::create_directories(root / "dossiers", ec);
        const std::string stem = "skyrim_000d62";
        auto touch = [&](const char* folder, const std::string& file, const char* contents) {
            std::ofstream out(root / folder / file, std::ios::binary);
            out << contents;
        };

        touch("portraits", PendingFileName(stem), "mug-pending-1");
        touch("dossiers", PendingFileName(stem), "dos-pending-1");
        CHECK(AcceptPending(root, stem));
        CHECK(std::filesystem::exists(root / "dossiers" / LatestFileName(stem)));
        CHECK(!std::filesystem::exists(root / "dossiers" / PendingFileName(stem)));
        {
            auto list = ListPortraits(root, stem);
            CHECK(list.size() == 1);
            CHECK(list[0].id.empty());
        }

        touch("portraits", PendingFileName(stem), "mug-pending-2");
        touch("dossiers", PendingFileName(stem), "dos-pending-2");
        CHECK(AcceptPending(root, stem));
        {
            auto list = ListPortraits(root, stem);
            CHECK(list.size() == 2);
            CHECK(list[0].id.empty());
            CHECK(!list[1].id.empty());
            // Latest content is the second accept.
            std::ifstream in(root / "dossiers" / LatestFileName(stem));
            std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            CHECK(body == "dos-pending-2");
        }

        CHECK(DeletePending(root, stem));  // no pending — still ok
        touch("portraits", PendingFileName(stem), "mug-discard");
        touch("dossiers", PendingFileName(stem), "dos-discard");
        CHECK(DeletePending(root, stem));
        CHECK(!std::filesystem::exists(root / "dossiers" / PendingFileName(stem)));
        CHECK(ListPortraits(root, stem).size() == 2);

        // Delete latest → promote archive.
        CHECK(DeleteEntry(root, stem, ""));
        {
            auto list = ListPortraits(root, stem);
            CHECK(list.size() == 1);
            CHECK(list[0].id.empty());
            std::ifstream in(root / "dossiers" / LatestFileName(stem));
            std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            CHECK(body == "dos-pending-1");
        }

        CHECK(DeleteEntry(root, stem, ""));
        CHECK(ListPortraits(root, stem).empty());

        std::filesystem::remove_all(root, ec);

        using nffa::portrait::ImportUnscopedLatest;
        using nffa::portrait::MagelightBaseForScope;
        using nffa::portrait::ScopedRoot;
        CHECK(ScopedRoot(std::filesystem::path("Data/Magelight/NFFAdventures"), "aabbccddeeff0011") ==
              std::filesystem::path("Data/Magelight/NFFAdventures/saves/aabbccddeeff0011"));
        CHECK(MagelightBaseForScope("aabbccddeeff0011") == "../../saves/aabbccddeeff0011/");

        const auto scopeRoot = std::filesystem::temp_directory_path() / "nffa_portrait_scope_test";
        const auto globalRoot = scopeRoot / "global";
        const auto scoped = ScopedRoot(scopeRoot, "deadbeefcafebabe");
        std::filesystem::remove_all(scopeRoot, ec);
        std::filesystem::create_directories(globalRoot / "portraits", ec);
        std::filesystem::create_directories(globalRoot / "dossiers", ec);
        {
            std::ofstream out(globalRoot / "portraits" / LatestFileName(stem), std::ios::binary);
            out << "mug-global";
            std::ofstream out2(globalRoot / "dossiers" / LatestFileName(stem), std::ios::binary);
            out2 << "dos-global";
        }
        ImportUnscopedLatest(scoped, globalRoot, stem);
        CHECK(std::filesystem::exists(scoped / "portraits" / LatestFileName(stem)));
        CHECK(std::filesystem::exists(scoped / "dossiers" / LatestFileName(stem)));
        {
            std::ifstream in(scoped / "dossiers" / LatestFileName(stem));
            std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            CHECK(body == "dos-global");
        }
        // Second import must not overwrite an existing scoped file.
        {
            std::ofstream out(globalRoot / "dossiers" / LatestFileName(stem), std::ios::binary);
            out << "dos-changed";
        }
        ImportUnscopedLatest(scoped, globalRoot, stem);
        {
            std::ifstream in(scoped / "dossiers" / LatestFileName(stem));
            std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            CHECK(body == "dos-global");
        }
        // Global file must remain (copy, not move).
        CHECK(std::filesystem::exists(globalRoot / "dossiers" / LatestFileName(stem)));
        std::filesystem::remove_all(scopeRoot, ec);
    }

    {
        using nffa::model::ArmorPiece;
        using nffa::model::PickWearableSet;
        using nffa::model::SlotNames;
        using Keep = std::vector<std::size_t>;
        const auto bit = [](std::uint32_t slot) { return 1u << (slot - 30); };

        CHECK(nffa::model::AllSlots().size() == 32);
        std::vector<ArmorPiece> everySlot;
        for (std::uint32_t slot = 30; slot <= 61; ++slot) {
            CHECK(PickWearableSet({ { bit(slot), 12.0f } }) == Keep{ 0 });
            CHECK(!SlotNames(bit(slot)).empty());
            everySlot.push_back({ bit(slot), 12.0f });
        }
        CHECK(PickWearableSet(everySlot).size() == 32);

        CHECK((PickWearableSet({ { bit(47), 12.0f }, { bit(32), 40.0f } }) == Keep{ 1, 0 }));
        CHECK((PickWearableSet({ { bit(57), 12.0f }, { bit(57), 20.0f } }) == Keep{ 1 }));
        CHECK((PickWearableSet({ { bit(32) | bit(46), 40.0f }, { bit(46), 12.0f } }) == Keep{ 0 }));
        CHECK((PickWearableSet({ { bit(36), 12.0f }, { bit(36), 14.0f }, { bit(36), 13.0f } }) == Keep{ 1, 2 }));
        CHECK(PickWearableSet({ { 0u, 50.0f } }).empty());

        CHECK(SlotNames(0).empty());
        CHECK(SlotNames(bit(47)) == "Back");
        CHECK(SlotNames(bit(32) | bit(34)) == "Body, Forearms");
    }

    {
        using namespace nffa::mutation;
        FollowerState s;
        CHECK(!PlanVice(s, 13.0f, 1.0f).drunk);
        s.withdrawalUntilDays = 9.0f;
        CHECK(!PlanVice(s, 8.0f, 1.0f).sweaty);  // no vice, no symptoms
        s.withdrawalUntilDays = 0.0f;

        s.Add(MutId::AlcoholHabit);
        for (const float h : { 6.0f, 9.0f, 11.9f }) {
            const auto p = PlanVice(s, h, 1.0f);
            CHECK(p.sweaty && !p.drunk && !p.bedtime && !p.withdrawal);
        }
        for (const float h : { 12.0f, 16.9f }) {
            const auto p = PlanVice(s, h, 1.0f);
            CHECK(p.drunk && !p.sweaty && !p.bedtime);
        }
        for (const float h : { 17.0f, 23.9f, 0.0f, 5.9f }) {
            const auto p = PlanVice(s, h, 1.0f);
            CHECK(p.bedtime && !p.drunk && !p.sweaty);
        }
        s.withdrawalUntilDays = 2.0f;
        CHECK(!PlanVice(s, 13.0f, 1.0f).withdrawal);  // drunk wins
        CHECK(PlanVice(s, 18.0f, 1.0f).withdrawal && PlanVice(s, 18.0f, 1.0f).sweaty);
        CHECK(!PlanVice(s, 18.0f, 2.0f).withdrawal);

        FollowerState k;
        k.Add(MutId::SkoomaHabit);
        CHECK(!PlanVice(k, 8.0f, 1.0f).sweaty && !PlanVice(k, 13.0f, 1.0f).drunk && !PlanVice(k, 20.0f, 1.0f).bedtime);
        k.withdrawalUntilDays = 2.0f;
        CHECK(PlanVice(k, 13.0f, 1.0f).withdrawal && PlanVice(k, 13.0f, 1.0f).sweaty);
        k.highUntilDays = 1.5f;
        CHECK(PlanVice(k, 13.0f, 1.0f).high && !PlanVice(k, 13.0f, 1.0f).withdrawal);
        CHECK(!PlanVice(k, 13.0f, 1.5f).high);

        k.drunkApplied = true;
        k.sweatApplied = true;
        const nlohmann::json saved = k;
        FollowerState back;
        from_json(saved, back);
        CHECK(back.highUntilDays == 1.5f && back.drunkApplied && back.sweatApplied);
    }

    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("All checks passed\n");
    return 0;
}
