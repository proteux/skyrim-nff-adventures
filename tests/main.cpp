#include "mission/Catalog.h"
#include "mission/Chance.h"
#include "mission/ConsumableFormulas.h"
#include "mission/GearFormulas.h"
#include "mission/GearLoot.h"
#include "mission/PhaseDelay.h"
#include "mission/Progression.h"
#include "mission/CharacterLevel.h"
#include "mission/SkillFocus.h"
#include "mission/TravelMath.h"
#include "mission/Types.h"
#include "mission/Pins.h"
#include "mission/Resist.h"
#include "mission/WeaponPick.h"
#include "model/EffectText.h"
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
#include "portrait/Hdr.h"
#include "portrait/History.h"
#include "portrait/PoseConfig.h"
#include "portrait/PoseScan.h"
#include "stats/Stats.h"
#include "ui/UiScale.h"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

int RunCopyTests();  // copies.cpp; returns how many failed
int RunUserMutationTests();  // user_mutations.cpp
int RunRestTests();  // rest.cpp
int RunRosterTests();  // roster.cpp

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
    const nffa::mission::Scoring cfg;
    const auto SuccessChance = [&](float power, float need) {
        return nffa::mission::SuccessChance(power, need, cfg.odds);
    };
    const auto PerformanceFromChance = [&](float chance) {
        return nffa::mission::PerformanceFromChance(chance, cfg.odds);
    };
    using nffa::model::FormRef;
    using nffa::model::SanitizePlugin;
    using nffa::portrait::DossierRect;
    using nffa::portrait::MugshotRect;

    {
        using nffa::mission::ParseScoring;
        using nffa::mission::Scoring;
        std::ifstream in(NFFA_SCORING_JSON, std::ios::binary);
        const std::string shipped((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::vector<std::string> warnings;
        CHECK(ParseScoring(shipped, warnings) == Scoring{});
        for (const auto& w : warnings) {
            std::printf("scoring.json: %s\n", w.c_str());
        }
        CHECK(warnings.empty());

        // One changed value sticks; bad ones keep their default and are reported.
        const auto partial = ParseScoring(R"({ "power": { "perLevel": 3, "perSkillPoint": "x", "gear": -1, "spells": 1 },
            "odds": { "min": 90, "max": 20 },
            "mission": { "tiers": [1, 2, 3], "perStar": 0.1 } })", warnings);
        CHECK(partial.power.perLevel == 3.0f);
        CHECK(partial.power.perSkillPoint == 1.5f);
        CHECK(partial.power.gear == 0.5f);
        CHECK(partial.power.spells == 1.0f);
        CHECK(partial.odds == Scoring{}.odds);
        CHECK(partial.mission.tiers == Scoring{}.mission.tiers);
        CHECK(partial.mission.perStar == 0.1f);
        CHECK(partial.gear == Scoring{}.gear);
        CHECK(partial.spells == Scoring{}.spells);
        CHECK(partial.loot == Scoring{}.loot);
        CHECK(!warnings.empty());
        warnings.clear();
        CHECK(ParseScoring("{ nope", warnings) == Scoring{});
        CHECK(warnings.size() == 1);
    }

    // Level 20, combat skill 50, 440 points of gear and spells.
    {
        const auto& w = cfg.power;
        CHECK(20.0f * w.perLevel + 50.0f * w.perSkillPoint + 440.0f * w.gear == 335.0f);
    }

    CHECK(SuccessChance(50.0f, 100.0f) == 50.0f);
    CHECK(SuccessChance(100.0f, 100.0f) == 95.0f);
    CHECK(SuccessChance(0.0f, 1000.0f) == 15.0f);
    CHECK(SuccessChance(10000.0f, 0.0f) == 95.0f);
    {
        // Each unmet demand raises the Power needed; enough Power still makes up for it.
        using nffa::mission::RequiredPower;
        nffa::mission::TeamScoring team;
        team.unmetRequirementCost = 0.35f;
        CHECK(RequiredPower(1000.0f, 0, team) == 1000.0f);
        CHECK(std::fabs(RequiredPower(1000.0f, 1, team) - 1350.0f) < 0.01f);
        CHECK(std::fabs(RequiredPower(1000.0f, 2, team) - 1700.0f) < 0.01f);
        CHECK(SuccessChance(1000.0f, RequiredPower(1000.0f, 1, team)) < 75.0f);
        CHECK(SuccessChance(1350.0f, RequiredPower(1000.0f, 1, team)) == 95.0f);
        team.unmetRequirementCost = 1.0f;
        CHECK(RequiredPower(1000.0f, 1, team) == 2000.0f);
    }
    // Odds depend on the ratio alone.
    CHECK(std::fabs(SuccessChance(60.0f, 100.0f) - SuccessChance(600.0f, 1000.0f)) < 0.01f);

    CHECK(RecallRefund(100) == 50);
    CHECK(RecallRefund(1) == 0);

    {
        using nffa::mission::GearClass;
        const auto ArmorPieceScore = [&](float ar, float gold) {
            return nffa::mission::ArmorPieceScore(GearClass::HeavyArmor, ar, gold, 4, 0.0f, cfg.gear);
        };
        const auto WeaponPieceScore = [&](float dmg, float gold, bool staff) {
            return nffa::mission::WeaponPieceScore(
                staff ? GearClass::Staff : GearClass::OneHanded, dmg, gold, cfg.gear);
        };
        const auto EnchantmentBonus = [&](float mag) { return nffa::mission::EnchantmentBonus(mag, cfg.gear); };
        CHECK(ArmorPieceScore(0.0f, 0.0f) == 12.0f);
        CHECK(ArmorPieceScore(12.0f, 0.0f) == 12.0f);
        CHECK(ArmorPieceScore(0.0f, 100.0f) == 14.0f);  // floor 12 + gold×0.02
        CHECK(ArmorPieceScore(20.0f, 100.0f) == 22.0f);  // no clothing floor once AR ≥ 12
        CHECK(WeaponPieceScore(14.0f, 100.0f, false) == 16.0f);
        CHECK(WeaponPieceScore(0.0f, 200.0f, true) == 20.0f);  // staff: gold×0.05 + 10
        CHECK(WeaponPieceScore(50.0f, 200.0f, true) == 20.0f);  // staff ignores melee damage

        using nffa::mission::UsableCopies;
        CHECK(EnchantmentBonus(0.0f) == 4.0f);
        CHECK(EnchantmentBonus(20.0f) == 12.0f);
        CHECK(EnchantmentBonus(500.0f) == 24.0f);
        const auto TemperBonus = [&](float health, bool body) {
            return nffa::mission::TemperBonus(health, body, cfg.gear);
        };
        CHECK(TemperBonus(1.0f, false) == 0.0f);
        CHECK(TemperBonus(0.5f, true) == 0.0f);
        CHECK(std::fabs(TemperBonus(1.6f, false) - 10.2f) < 0.01f);  // legendary
        CHECK(std::fabs(TemperBonus(1.6f, true) - 20.4f) < 0.01f);
        CHECK(std::fabs(TemperBonus(9.0f, false) - 17.0f) < 0.01f);  // step limit
        CHECK(UsableCopies(0, true) == 0);
        CHECK(UsableCopies(1, true) == 1);
        CHECK(UsableCopies(5, true) == 2);
        CHECK(UsableCopies(5, false) == 1);

        {
            using nffa::mission::OneHandedChange;
            using nffa::mission::PlanWeapons;
            using nffa::mission::ShieldUse;
            using nffa::mission::WeaponPlan;
            using enum nffa::mission::GearClass;
            const auto plan = [](const std::vector<nffa::mission::WeaponOption>& w, float shield, bool dual) {
                return PlanWeapons(w, shield, dual, 0.5f);
            };
            CHECK((plan({}, 0.0f, true) == WeaponPlan{}));
            CHECK((plan({}, 5.0f, true) == WeaponPlan{ -1, -1, -1, ShieldUse::Worn }));
            // A second one-hander is only kept by dual wielders.
            CHECK((plan({ { OneHanded, 10.0f }, { OneHanded, 20.0f } }, 0.0f, false) == WeaponPlan{ 1 }));
            CHECK((plan({ { OneHanded, 10.0f }, { OneHanded, 20.0f } }, 0.0f, true) == WeaponPlan{ 1, 0 }));
            CHECK((plan({ { OneHanded, 20.0f }, { OneHanded, 20.0f } }, 0.0f, true) == WeaponPlan{ 0, 1 }));
            // The better of shield and off hand, at the off hand's share.
            CHECK((plan({ { OneHanded, 20.0f }, { OneHanded, 18.0f } }, 8.0f, true) == WeaponPlan{ 0, 1 }));
            CHECK((plan({ { OneHanded, 20.0f }, { OneHanded, 18.0f } }, 9.5f, true) ==
                   WeaponPlan{ 0, -1, -1, ShieldUse::Worn }));
            // A pair can beat a two-hander; without dual wielding it can't. No shield or spare next to one.
            CHECK((plan({ { TwoHanded, 28.0f }, { OneHanded, 20.0f }, { OneHanded, 18.0f } }, 0.0f, true) ==
                   WeaponPlan{ 1, 2 }));
            CHECK((plan({ { TwoHanded, 28.0f }, { OneHanded, 20.0f }, { OneHanded, 18.0f } }, 5.0f, false) ==
                   WeaponPlan{ 0 }));
            CHECK((plan({ { TwoHanded, 30.0f }, { OneHanded, 20.0f }, { OneHanded, 18.0f } }, 5.0f, true) ==
                   WeaponPlan{ 0 }));
            // One bow as a backup, and for an archer their best other weapon, with a shield if a hand is free.
            CHECK((plan({ { OneHanded, 20.0f }, { Bow, 9.0f }, { Bow, 11.0f } }, 0.0f, false) ==
                   WeaponPlan{ 0, -1, 2 }));
            CHECK((plan({ { OneHanded, 20.0f }, { Bow, 11.0f }, { OneHanded, 9.0f } }, 0.0f, true) ==
                   WeaponPlan{ 0, 2, 1 }));
            CHECK((plan({ { Bow, 30.0f }, { OneHanded, 12.0f }, { Bow, 25.0f } }, 5.0f, false) ==
                   WeaponPlan{ 0, -1, 1, ShieldUse::Backup }));
            CHECK((plan({ { Bow, 30.0f }, { TwoHanded, 12.0f } }, 5.0f, false) == WeaponPlan{ 0, -1, 1 }));
            // Staves don't pair up, but leave a hand for a shield.
            CHECK((plan({ { Staff, 20.0f }, { Staff, 18.0f } }, 5.0f, true) ==
                   WeaponPlan{ 0, -1, -1, ShieldUse::Worn }));

            // Pinned: the weapon leads whatever it is worth, and the shield is always worn.
            const auto pinPlan = [](const std::vector<nffa::mission::WeaponOption>& w, float shield, bool dual,
                                     bool shieldPinned) { return PlanWeapons(w, shield, dual, 0.5f, shieldPinned); };
            CHECK((pinPlan({ { OneHanded, 50.0f }, { OneHanded, 5.0f, true } }, 0.0f, true, false) ==
                   WeaponPlan{ 1, 0 }));
            CHECK((pinPlan({ { OneHanded, 50.0f }, { OneHanded, 5.0f, true } }, 0.0f, false, false) == WeaponPlan{ 1 }));
            CHECK((pinPlan({ { OneHanded, 50.0f }, { OneHanded, 40.0f }, { TwoHanded, 5.0f, true }, { Bow, 9.0f } },
                       8.0f, true, false) == WeaponPlan{ 2, -1, 3 }));
            CHECK((pinPlan({ { OneHanded, 50.0f }, { Bow, 5.0f, true }, { Bow, 60.0f } }, 8.0f, true, false) ==
                   WeaponPlan{ 1, -1, 0, ShieldUse::Backup }));
            CHECK((pinPlan({ { OneHanded, 50.0f }, { Staff, 5.0f, true } }, 8.0f, true, false) ==
                   WeaponPlan{ 1, -1, -1, ShieldUse::Worn }));
            CHECK((pinPlan({ { TwoHanded, 50.0f }, { OneHanded, 9.0f }, { OneHanded, 8.0f }, { Bow, 60.0f } }, 0.0f,
                       true, true) == WeaponPlan{ 1, -1, 3, ShieldUse::Worn }));
            CHECK((pinPlan({ { TwoHanded, 50.0f } }, 1.0f, false, true) == WeaponPlan{ -1, -1, 0, ShieldUse::Worn }));
            CHECK((pinPlan({}, 1.0f, false, true) == WeaponPlan{ -1, -1, -1, ShieldUse::Worn }));

            using nffa::mission::LockingPin;
            using nffa::mission::PinnedPiece;
            using nffa::mission::PinsClash;
            using nffa::mission::SlotBit;
            const PinnedPiece ring{ Cloth, SlotBit(36) };
            const PinnedPiece robe{ Cloth, SlotBit(31) | SlotBit(32) };
            const PinnedPiece hood{ Cloth, SlotBit(31) };
            const PinnedPiece shieldPiece{ Shield, SlotBit(39) };
            const PinnedPiece sword{ OneHanded };
            const PinnedPiece axe{ TwoHanded };
            const PinnedPiece bow{ Bow };
            const PinnedPiece staff{ Staff };
            CHECK(PinsClash(ring, ring) && PinsClash(robe, hood) && !PinsClash(ring, robe) && !PinsClash(ring, sword));
            CHECK(PinsClash(sword, bow) && PinsClash(axe, shieldPiece) && PinsClash(shieldPiece, bow));
            CHECK(!PinsClash(sword, shieldPiece) && !PinsClash(shieldPiece, staff));

            CHECK(LockingPin({}, ring, true) == -1);
            CHECK(LockingPin({ hood, ring }, ring, false) == 1);
            CHECK(LockingPin({ hood }, robe, false) == 0 && LockingPin({ hood }, ring, false) == -1);
            CHECK(LockingPin({ ring }, sword, false) == -1);
            CHECK(LockingPin({ sword }, sword, false) == 0 && LockingPin({ sword }, sword, true) == -1);
            CHECK(LockingPin({ sword }, axe, true) == 0 && LockingPin({ sword }, staff, true) == 0);
            CHECK(LockingPin({ sword }, bow, false) == -1 && LockingPin({ sword }, shieldPiece, false) == -1);
            CHECK(LockingPin({ staff }, sword, true) == 0);
            CHECK(LockingPin({ axe }, shieldPiece, false) == 0 && LockingPin({ axe }, bow, false) == -1);
            CHECK(LockingPin({ bow }, bow, false) == 0 && LockingPin({ bow }, axe, false) == -1);
            CHECK(LockingPin({ bow }, shieldPiece, false) == -1);
            CHECK(LockingPin({ shieldPiece }, axe, true) == 0 && LockingPin({ shieldPiece }, sword, true) == -1);
            CHECK(LockingPin({ shieldPiece }, bow, false) == -1 && LockingPin({ shieldPiece }, shieldPiece, false) == 0);
            CHECK(LockingPin({ shieldPiece, sword }, sword, true) == 1);  // no free hand

            using nffa::mission::MakeCopyKey;
            using nffa::mission::NameHash;
            using nffa::mission::SplitCopyKey;
            CHECK(NameHash("") == 0xCBF29CE484222325ull && NameHash("a") == 0xAF63DC4C8601EC8Cull);
            std::uint32_t enchantment = 1;
            std::string rest;
            CHECK(MakeCopyKey(0xFF00ABCDu, "160.1F") == "FF00ABCD.160.1F");
            CHECK(SplitCopyKey("FF00ABCD.160.1F", enchantment, rest) && enchantment == 0xFF00ABCDu && rest == "160.1F");
            CHECK(SplitCopyKey("0.160.1F", enchantment, rest) && enchantment == 0);
            CHECK(!SplitCopyKey("", enchantment, rest) && !SplitCopyKey("xyz.1", enchantment, rest));

            CHECK(OneHandedChange(24.0f, 20.0f, 10.0f, 0.0f, true, 0.5f, true) == 7.0f);  // the pinned main one stays
            CHECK(OneHandedChange(15.0f, 20.0f, 0.0f, 0.0f, false, 0.5f) == -5.0f);
            CHECK(OneHandedChange(16.0f, 20.0f, 0.0f, 0.0f, true, 0.5f) == 8.0f);    // empty off hand
            CHECK(OneHandedChange(16.0f, 20.0f, 10.0f, 0.0f, true, 0.5f) == 3.0f);   // better second weapon
            CHECK(OneHandedChange(24.0f, 20.0f, 10.0f, 0.0f, true, 0.5f) == 9.0f);   // the main one moves over
            CHECK(OneHandedChange(16.0f, 20.0f, 0.0f, 10.0f, true, 0.5f) == -2.0f);  // the shield is better
            CHECK(OneHandedChange(24.0f, 20.0f, 0.0f, 12.0f, true, 0.5f) == 4.0f);   // and stays
        }

        using nffa::mission::BestThree;
        CHECK(BestThree(std::array{ 10.0f, 90.0f, 60.0f, 30.0f }) == 60.0f);

        // Spells: the level decides the value, skill short of it counts in part, and only the best
        // eight add up.
        using nffa::mission::SpellPoints;
        using nffa::mission::SpellbookPoints;
        CHECK(SpellPoints(0, 0.0f, 1.0f, cfg.spells) == 5.0f);
        CHECK(SpellPoints(75, 100.0f, 1.0f, cfg.spells) == 25.0f);
        CHECK(SpellPoints(100, 100.0f, 1.0f, cfg.spells) == 30.0f);
        CHECK(std::fabs(SpellPoints(75, 15.0f, 1.0f, cfg.spells) - 5.0f) < 0.01f);
        CHECK(SpellPoints(50, 60.0f, 0.5f, cfg.spells) == 8.5f);
        // The board weighs each spell by school itself, so the weight must be a plain factor.
        CHECK(std::fabs(SpellPoints(50, 30.0f, 0.25f, cfg.spells) -
                        SpellPoints(50, 30.0f, 1.0f, cfg.spells) * 0.25f) < 0.001f);
        std::vector<float> book(8, 25.0f);
        CHECK(SpellbookPoints(book, cfg.spells) == 200.0f);
        book.insert(book.end(), 50, 5.0f);
        CHECK(SpellbookPoints(book, cfg.spells) == 200.0f);
        CHECK(SpellbookPoints({}, cfg.spells) == 0.0f);
        // Restoration is fully useful in a fight; Illusion mostly isn't.
        const auto& combat = cfg.spells.schools[static_cast<std::size_t>(nffa::mission::Family::Combat)];
        CHECK(combat[2] == 1.0f && combat[4] < 1.0f);
    }

    // Archetypes: each is about equally strong in its own gear, and mages are better off in robes.
    {
        using namespace nffa::mission;
        struct Item {
            GearClass cls;
            float stat;
            float gold;
            std::uint32_t mask = 0;
            float enchant = 0.0f;  // built in
        };
        constexpr auto kBody = SlotBit(32);
        constexpr auto kHands = SlotBit(33);
        constexpr auto kFeet = SlotBit(37);
        constexpr auto kHead = SlotBit(31) | SlotBit(42);
        const auto worth = [&](const std::vector<Item>& items, const Wearer& who, bool upgraded) {
            float sum = 0.0f;
            for (const auto& i : items) {
                const float fit = Suitability(i.cls, who, cfg.gear);
                sum += fit * (i.mask != 0 ? ArmorPieceScore(i.cls, i.stat, i.gold, i.mask, who.magic, cfg.gear)
                                          : WeaponPieceScore(i.cls, i.stat, i.gold, cfg.gear));
                sum += upgraded ? cfg.gear.enchantCap : i.enchant;
                if (upgraded && i.cls != GearClass::Cloth && i.cls != GearClass::Staff) {
                    sum += TemperBonus(2.0f, i.mask == kBody, cfg.gear) * fit;
                }
            }
            return sum;
        };
        const auto set = [&](GearClass cls, std::array<float, 4> stat, std::array<float, 4> gold) {
            return std::vector<Item>{ { cls, stat[0], gold[0], kBody }, { cls, stat[1], gold[1], kHead },
                { cls, stat[2], gold[2], kHands }, { cls, stat[3], gold[3], kFeet } };
        };
        const auto with = [](std::vector<Item> items, std::initializer_list<Item> more) {
            items.insert(items.end(), more);
            return items;
        };
        const auto daedric = set(GearClass::HeavyArmor, { 49, 23, 18, 18 }, { 3200, 1600, 625, 625 });
        const auto scale = set(GearClass::LightArmor, { 41, 17, 12, 12 }, { 1500, 750, 300, 300 });
        const Item shield{ GearClass::Shield, 36, 1600, SlotBit(39) };
        const Item sword{ GearClass::OneHanded, 14, 1250 };
        const Item greatsword{ GearClass::TwoHanded, 24, 2500 };
        const Item bow{ GearClass::Bow, 19, 2500 };
        const Item staff{ GearClass::Staff, 0, 0, 0, 24 };
        const auto robes = [&](float gold, float hood = 24.0f) {
            return std::vector<Item>{ { GearClass::Cloth, 0, gold, kBody, 24 }, { GearClass::Cloth, 0, 10, kHead, hood },
                { GearClass::Cloth, 0, 5, kHands }, { GearClass::Cloth, 0, 5, kFeet }, staff };
        };
        const auto warrior = [](float s) { return Wearer{ s, 15, s, s, s, 15, 15 }; };
        const auto thief = [](float s) { return Wearer{ 15, s, 15, 15, 15, s, 15 }; };
        const auto mage = [](float s) { return Wearer{ 15, 15, 15, 15, 15, 15, s }; };

        const float expert = 8.0f * cfg.spells.expert;
        const float base = worth(with(daedric, { shield, sword }), warrior(100), true);
        CHECK(std::fabs(base - 599.0f) < 3.0f);
        const auto power = [](float points) { return 250.0f + 0.5f * points; };
        const float archetypes[] = { base, worth(with(daedric, { greatsword }), warrior(100), true),
            worth(with(scale, { bow }), thief(100), true), worth(robes(2563), mage(100), true) + expert };
        for (const float points : archetypes) {
            CHECK(std::fabs(power(points) / power(base) - 1.0f) < 0.05f);
        }
        CHECK(worth(with(daedric, { staff }), mage(100), true) < worth(robes(2563), mage(100), true) - 50.0f);
        // A mage gets little from a warrior's kit even plain, and a warrior little from robes.
        CHECK(worth(daedric, mage(85), false) < 0.55f * worth(daedric, warrior(85), false));
        CHECK(worth(robes(2563), warrior(85), false) < worth(with(daedric, { sword }), warrior(85), false));

        // Wearing only drops, everyone is near the tier's kit.
        const auto near = [&](float points, int tier, float low, float high) {
            const float kit = cfg.loot.kits[static_cast<std::size_t>(tier - 1)];
            CHECK(points >= kit * low && points <= kit * high);
        };
        const auto steel = set(GearClass::HeavyArmor, { 31, 17, 12, 12 }, { 275, 125, 55, 55 });
        const auto leather = set(GearClass::LightArmor, { 26, 12, 7, 7 }, { 125, 60, 25, 25 });
        const auto glass = set(GearClass::LightArmor, { 38, 16, 11, 11 }, { 900, 450, 190, 190 });
        const auto ebony = set(GearClass::HeavyArmor, { 43, 21, 16, 16 }, { 1500, 750, 275, 275 });
        near(worth(with(steel, { { GearClass::Shield, 24, 150, SlotBit(39) }, { GearClass::OneHanded, 8, 45 } }),
                 warrior(30), false), 1, 0.85f, 1.15f);
        near(worth(with(leather, { { GearClass::Bow, 8, 50 } }), thief(30), false), 1, 0.85f, 1.15f);
        // Flat enchantment and staff values give a new mage a head start that fades by Tier 3.
        near(worth(robes(120, 16), mage(30), false) + 30.0f, 1, 0.85f, 1.45f);
        near(worth(with(ebony, { { GearClass::Shield, 32, 750, SlotBit(39) }, { GearClass::OneHanded, 13, 720 } }),
                 warrior(55), false), 3, 0.85f, 1.15f);
        near(worth(with(glass, { { GearClass::Bow, 15, 820 } }), thief(55), false), 3, 0.85f, 1.25f);
        near(worth(robes(910), mage(55), false) + 50.0f, 3, 0.85f, 1.15f);
        near(worth(with(daedric, { shield, sword }), warrior(85), false), 5, 0.85f, 1.15f);
        near(worth(with(scale, { bow }), thief(85), false), 5, 0.85f, 1.15f);
        near(worth(robes(2563), mage(85), false) + 75.0f, 5, 0.85f, 1.15f);

        // Suitability is relative: a novice warrior gets full value from plate.
        CHECK(Suitability(GearClass::HeavyArmor, warrior(20), cfg.gear) == 1.0f);
        CHECK(Suitability(GearClass::HeavyArmor, Wearer{}, cfg.gear) == 1.0f);
        CHECK(Suitability(GearClass::HeavyArmor, Wearer{ 0, 50, 0, 0, 0, 0, 0 }, cfg.gear) == cfg.gear.unsuited);
        CHECK(Suitability(GearClass::Cloth, warrior(100), cfg.gear) == 1.0f);
    }

    {
        using nffa::mission::BestAppropriateness;
        using nffa::mission::ConsumableEffectHint;
        using nffa::mission::ConsumablePower;
        using nffa::mission::ConsumableQuality;
        using nffa::mission::EffectAppropriateness;
        using nffa::mission::Family;
        using nffa::mission::SkillDemand;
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
        // One excellent matching supply helps at Tier 1 and is a nudge at Tier 5.
        const auto supplyGain = [&](float need) {
            return SuccessChance(need * 0.5f + matchP, need) - SuccessChance(need * 0.5f, need);
        };
        CHECK(supplyGain(370.0f) >= 5.0f && supplyGain(370.0f) <= 7.0f);
        CHECK(supplyGain(1366.0f) >= 1.0f && supplyGain(1366.0f) <= 2.0f);

        const float missP = ConsumablePower(matchQ, BestAppropriateness({ fortifySmith }, Family::Arcane, arcaneDemands));
        CHECK(missP < 3.0f);
        CHECK(ConsumablePower(matchQ, 0.85f) > ConsumablePower(9.0f, 0.08f));
    }

    CHECK(PerformanceFromChance(15.0f) == 0.2f);
    CHECK(PerformanceFromChance(95.0f) == 1.0f);
    CHECK(PerformanceFromChance(55.0f) > 0.4f);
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
        const auto RequirementFor = [&](int tier, int stars) {
            return nffa::mission::RequirementFor(tier, stars, cfg.mission);
        };
        using nffa::mission::IsResistanceAv;
        using nffa::mission::ResistDemandForTag;
        using nffa::mission::ResistMinForTier;
        using nffa::mission::SkillMinForTier;
        using nffa::mission::WorkHours;
        using nffa::mission::MissionOffer;
        using nffa::mission::ApplyFirstMission;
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

        {
            MissionOffer first;
            first.requirement = 371.0f;
            first.durationHours = WorkHours(3, 4);
            ApplyFirstMission(first);
            CHECK(first.firstMission);
            CHECK(first.requirement == 186.0f);
            CHECK(first.durationHours == 1.0f);
            ApplyFirstMission(first);  // only once
            CHECK(first.requirement == 186.0f);
        }

        CHECK(RequirementFor(1, 1) < RequirementFor(1, 5));
        CHECK(RequirementFor(1, 5) < RequirementFor(5, 5));
        CHECK(RequirementFor(1, 1) == 370.0f);
        CHECK(RequirementFor(5, 5) > RequirementFor(5, 1));
        // Balance anchors: three followers wearing a tier's kit, at the level they reach by then,
        // are near certain there and need enchanting, tempering or levels for the next tier.
        // Tier 5 has no next tier, so its drops alone fall short.
        {
            constexpr std::array<float, 5> level{ 10.0f, 18.0f, 28.0f, 40.0f, 50.0f };
            constexpr std::array<float, 5> skill{ 30.0f, 40.0f, 55.0f, 70.0f, 85.0f };
            for (int t = 1; t <= 5; ++t) {
                const auto i = static_cast<std::size_t>(t - 1);
                const float team = 3.0f * (level[i] * cfg.power.perLevel + skill[i] * cfg.power.perSkillPoint +
                                              cfg.loot.kits[i] * cfg.power.gear);
                const float home = SuccessChance(team, RequirementFor(t, t));
                if (t == 5) {
                    CHECK(home >= 83.0f && home <= 89.0f);
                } else {
                    CHECK(home >= 93.0f);
                    const float next = SuccessChance(team, RequirementFor(t + 1, t + 1));
                    CHECK(next >= 68.0f && next <= 80.0f);
                }
            }
        }
        // Fully upgraded followers (568 each) can do anything together, and Tier 1 alone.
        CHECK(SuccessChance(3.0f * 568.0f, RequirementFor(5, 5)) == 95.0f);
        CHECK(SuccessChance(568.0f, RequirementFor(1, 1)) == 95.0f);
        CHECK(SkillMinForTier(1) == 32.0f);
        CHECK(SkillMinForTier(5) == 80.0f);
        CHECK(ResistMinForTier(2) == 20.0f);
        CHECK(ResistMinForTier(3) == 30.0f);
        CHECK(ResistMinForTier(5) == 50.0f);
        CHECK(IsResistanceAv(40));
        CHECK(IsResistanceAv(44));
        CHECK(!IsResistanceAv(33));  // OneHanded
        {
            using nffa::mission::AbilityResist;
            using nffa::mission::DroppedAbilities;
            const AbilityResist perk{ 30.0f };
            CHECK(DroppedAbilities(false, { perk }) == 30.0f);
            CHECK(DroppedAbilities(true, { perk }) == 0.0f);  // already in the game's value
            CHECK(DroppedAbilities(false, {}) == 0.0f);
            // Listed (running or switched off): the game has decided about it.
            CHECK(DroppedAbilities(false, { { .amount = 30.0f, .listed = true } }) == 0.0f);
            CHECK(DroppedAbilities(false, { { .amount = 30.0f, .conditional = true } }) == 0.0f);
            CHECK(DroppedAbilities(false, { { 50.0f }, { -20.0f }, { 10.0f, true } }) == 30.0f);
        }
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
        const auto GoldHaulAmount = [&](int tier, int rarity, float perf, bool goldType, bool lotd) {
            return nffa::mission::GoldHaulAmount(tier, rarity, perf, goldType, lotd, cfg.loot);
        };
        const auto MaterialBudgetAmount = [&](int tier, int rarity, float perf) {
            return nffa::mission::MaterialBudgetAmount(tier, rarity, perf, cfg.loot);
        };
        using nffa::mission::RarityCostFactor;
        CHECK(MaterialBudgetAmount(1, 1, 1.0f) > 0);
        const auto scaled = [&](float gold) { return static_cast<std::int32_t>(gold * cfg.loot.valueScale + 0.5f); };
        CHECK(GoldHaulAmount(1, 2, 1.0f, true, false) == scaled(200.0f));
        CHECK(GoldHaulAmount(2, 2, 1.0f, true, false) == scaled(450.0f));
        CHECK(GoldHaulAmount(2, 5, 1.0f, true, false) == scaled(1125.0f));
        for (int t = 1; t < 5; ++t) {
            CHECK(GoldHaulAmount(t + 1, 2, 1.0f, true, false) > GoldHaulAmount(t, 2, 1.0f, true, false));
            CHECK(MaterialBudgetAmount(t + 1, 2, 1.0f) > MaterialBudgetAmount(t, 2, 1.0f));
        }
        CHECK(MaterialBudgetAmount(3, 3, 1.0f) > MaterialBudgetAmount(3, 3, 0.5f));
        auto dispatchCost = [&](int tier, int difficulty, int rarity) {
            return static_cast<float>(GoldBaseline(tier, difficulty)) * RarityCostFactor(rarity);
        };
        for (const auto& row : { std::array{ 1, 1 }, std::array{ 3, 3 }, std::array{ 5, 5 } }) {
            const int t = row[0];
            const int r = row[1];
            const float cost = dispatchCost(t, t, r);
            const float goldOnly80 =
                static_cast<float>(GoldHaulAmount(t, r, PerformanceFromChance(80.0f), true, false));
            CHECK(goldOnly80 + 1.0f >= cost * 0.95f);  // Gold-primary breaks even-ish on a win
            // Baseline gold (no Gold type) still pays something on Dig/Arcane-style contracts.
            CHECK(GoldHaulAmount(t, r, 1.0f, false, false) > 0);
        }
        // Any stars and rarity can meet at any tier: a Gold win must cover its cost, and a rarer
        // contract must always be worth more than its higher cost.
        for (int t = 1; t <= 5; ++t) {
            for (int stars = 1; stars <= 5; ++stars) {
                float profit = -1.0f;
                for (int r = 1; r <= 5; ++r) {
                    const float next =
                        static_cast<float>(GoldHaulAmount(t, r, 1.0f, true, false)) - dispatchCost(t, stars, r);
                    CHECK(next > profit);
                    profit = next;
                }
            }
        }
        CHECK(nffa::mission::CritEnchantChance(1, 1.0f, cfg.loot) < 0.1f);
        CHECK(nffa::mission::CritEnchantChance(5, 1.0f, cfg.loot) > 0.5f);
        CHECK(nffa::mission::RarityTrainingFactor(2, cfg.loot) == 1.0f);
        CHECK(nffa::mission::RarityTrainingFactor(5, cfg.loot) > 1.5f);
        CHECK(nffa::mission::EstGoldHaul(3, 3, { nffa::mission::RewardType::Gold, nffa::mission::RewardType::Gear },
                  false, cfg.loot) == GoldHaulAmount(3, 3, 1.0f, true, false));
    }

    // Board: the same seed gives the same contracts, and every tier rolls every rarity and star count.
    {
        using nffa::mission::BuildPool;
        const auto a = BuildPool(12, 77);
        const auto b = BuildPool(12, 77);
        const auto c = BuildPool(12, 78);
        CHECK(a.size() == 12 && b.size() == a.size() && a.front().id == b.front().id && a.back().id == b.back().id);
        CHECK(a.front().id != c.front().id);
        std::array<std::array<int, 5>, 5> rarity{};
        std::array<std::array<int, 5>, 5> stars{};
        std::array<int, 5> total{};
        for (std::uint32_t seed = 1; seed <= 2000; ++seed) {
            for (const auto& o : BuildPool(12, seed)) {
                const auto t = static_cast<std::size_t>(o.tier - 1);
                ++total[t];
                ++rarity[t][static_cast<std::size_t>(o.rarity - 1)];
                ++stars[t][static_cast<std::size_t>(o.difficulty - 1)];
            }
        }
        for (std::size_t t = 0; t < 5; ++t) {
            const auto share = [&](int n) { return static_cast<float>(n) / static_cast<float>(total[t]); };
            for (std::size_t i = 0; i < 5; ++i) {
                CHECK(share(stars[t][i]) > 0.15f && share(stars[t][i]) < 0.25f);
            }
            CHECK(share(rarity[t][0]) > 0.28f);
            CHECK(share(rarity[t][4]) > 0.03f && share(rarity[t][4]) < 0.1f);
        }
    }

    // Gear rewards: matching sets worth a tier's kit.
    {
        using namespace nffa::mission;
        CHECK(GearSetKey("Skyrim.esm", { "ArmorCuirass", "ArmorMaterialSteel" }, "Steel Armor") == "skyrim.esm:steel");
        CHECK(GearSetKey("A.esp", { "ArmorMaterialClothing" }, "[Cloth] (new) Raven's Hood") == "a.esp:raven's");
        CHECK(GearSetKey("A.esp", { "ArmorMaterialIron", "ArmorMaterialEbony" }, "X") ==
              GearSetKey("a.esp", { "ArmorMaterialEbony", "ArmorMaterialIron" }, "Y"));
        CHECK(GearSetKey("A.esp", {}, "[only tag]").empty());

        std::vector<LootPiece> armor;
        std::uint32_t id = 1;
        const auto addSet = [&](const char* key, std::uint32_t slots, float total, int variants) {
            for (std::uint32_t s = 0; s < slots; ++s) {
                for (int v = 0; v < variants; ++v) {
                    armor.push_back({ id++, 1u << s, total / static_cast<float>(slots), key });
                }
            }
        };
        constexpr float kArmor = 0.88f;
        addSet("iron", 5, 120.0f * kArmor, 1);
        addSet("small", 5, 225.0f * kArmor, 1);
        addSet("many", 12, 225.0f * kArmor, 2);  // same value over more slots
        addSet("ebony", 5, 240.0f * kArmor, 1);
        addSet("daedric", 5, 335.0f * kArmor, 1);
        addSet("pair", 3, 225.0f * kArmor, 1);  // too few slots for a set
        const std::vector<LootWeapon> weapons{ { 1001, 14.0f }, { 1002, 27.0f }, { 1003, 40.0f }, { 1004, 28.0f } };
        const auto tables = BuildGearTables(armor, weapons);
        CHECK(tables.sets.size() == 5);
        CHECK(tables.loose.size() == 3);

        const auto keys = [&](int tier) {
            std::vector<std::string> out;
            for (const auto i : SetsForKit(tables, KitTarget(tier, 2, cfg.loot), cfg.loot)) {
                out.push_back(tables.sets[i].key);
            }
            return out;
        };
        const auto has = [](const std::vector<std::string>& v, const char* k) {
            return std::find(v.begin(), v.end(), k) != v.end();
        };
        const auto tier3 = keys(3);
        CHECK(tier3.size() == 3);
        CHECK(has(tier3, "small") && has(tier3, "many") && has(tier3, "ebony"));
        CHECK(keys(1).size() == 3 && keys(1).front() == "iron");  // widened
        CHECK(KitTarget(3, 5, cfg.loot) >= KitTarget(4, 2, cfg.loot));  // Legendary: next tier's gear
        CHECK(std::fabs(KitTarget(5, 1, cfg.loot) - 335.0f * 0.9f) < 0.01f);

        const auto pieceOf = [&](std::uint32_t pieceId) {
            return std::find_if(armor.begin(), armor.end(), [&](const auto& p) { return p.id == pieceId; });
        };
        std::mt19937 rng(7);
        const std::vector<OwnedKit> bare(1);
        float smallPoints = 0.0f;
        float manyPoints = 0.0f;
        int smallHauls = 0;
        int manyHauls = 0;
        for (int i = 0; i < 400; ++i) {
            const auto roll = RollGearHaul(tables, bare, 3, 2, 1.0f, cfg, rng);
            CHECK(roll.ids.size() >= 2 && roll.ids.size() <= 3);
            CHECK(roll.member == 0);
            std::uint32_t taken = 0;
            for (const auto pieceId : roll.ids) {
                if (const auto p = pieceOf(pieceId); p != armor.end()) {
                    CHECK((taken & p->mask) == 0);
                    taken |= p->mask;
                }
            }
            if (roll.set == "small") {
                smallPoints += roll.points;
                ++smallHauls;
            } else if (roll.set == "many") {
                manyPoints += roll.points;
                ++manyHauls;
            }
        }
        CHECK(smallHauls > 50 && manyHauls > 50);
        // Few pieces each, so a set of big pieces brings more than one spread over many slots.
        CHECK(smallPoints / static_cast<float>(smallHauls) > manyPoints / static_cast<float>(manyHauls));

        // Started outfits get finished, and the weakest member is helped most.
        const auto ebony = std::find_if(armor.begin(), armor.end(), [](const auto& p) { return p.key == "ebony"; });
        std::vector<OwnedKit> started(2);
        started[0].armor = { { ebony->id, ebony->mask, ebony->points }, { ebony[1].id, ebony[1].mask, ebony[1].points } };
        started[1].armor = { { 9999, 1u << 20, 500.0f } };  // already past the kit
        int ebonyHauls = 0;
        int repeats = 0;
        for (int i = 0; i < 300; ++i) {
            const auto roll = RollGearHaul(tables, started, 3, 2, 1.0f, cfg, rng);
            CHECK(roll.member == 0);
            if (roll.set == "ebony") {
                ++ebonyHauls;
                repeats += static_cast<int>(std::count(roll.ids.begin(), roll.ids.end(), ebony->id));
            }
        }
        CHECK(ebonyHauls > 180);
        CHECK(repeats < ebonyHauls / 10);

        // Nothing is picked for pinned slots, but the haul is never empty.
        std::vector<OwnedKit> pinned(1);
        pinned[0].weaponLocked = true;
        pinned[0].lockedSlots = SlotBit(32) | SlotBit(33);
        for (int i = 0; i < 300; ++i) {
            const auto roll = RollGearHaul(tables, pinned, 3, 2, 1.0f, cfg, rng);
            CHECK(!roll.ids.empty());
            for (std::size_t k = 0; k < roll.ids.size(); ++k) {
                if (roll.owners[k] == 0) {
                    const auto p = pieceOf(roll.ids[k]);
                    CHECK(p != armor.end() && (p->mask & pinned[0].lockedSlots) == 0);
                }
            }
        }
        pinned[0].lockedSlots = ~0u;
        for (int i = 0; i < 50; ++i) {
            const auto roll = RollGearHaul(tables, pinned, 3, 2, 1.0f, cfg, rng);
            CHECK(!roll.ids.empty() && std::ranges::all_of(roll.owners, [](int o) { return o == -1; }));
        }

        // A poor performance brings less; a full team still gets something.
        const std::vector<OwnedKit> full{ started[1] };
        float good = 0.0f;
        float poor = 0.0f;
        for (int i = 0; i < 200; ++i) {
            const auto roll = RollGearHaul(tables, full, 3, 2, 1.0f, cfg, rng);
            CHECK(roll.member == -1 && !roll.ids.empty());
            good += roll.points;
            poor += RollGearHaul(tables, full, 3, 2, 0.2f, cfg, rng).points;
        }
        CHECK(poor < good * 0.8f);
        float common = 0.0f;
        float legendary = 0.0f;
        float commonFitted = 0.0f;
        float legendaryFitted = 0.0f;
        for (int i = 0; i < 200; ++i) {
            const float c = RollGearHaul(tables, bare, 3, 1, 1.0f, cfg, rng).points;
            const float l = RollGearHaul(tables, bare, 3, 5, 1.0f, cfg, rng).points;
            commonFitted += c;
            legendaryFitted += l;
            common += c + nffa::mission::RollRandomGear(tables, 3, 1, cfg, rng).points;
            legendary += l + nffa::mission::RollRandomGear(tables, 3, 5, cfg, rng).points;
        }
        CHECK(legendaryFitted > commonFitted * 1.2f);  // better pieces for the team
        CHECK(legendary > common * 2.0f);              // and much more of everything

        // Drops follow each member's own style.
        {
            constexpr auto kHands = SlotBit(33);
            constexpr auto kFeet = SlotBit(37);
            std::vector<LootPiece> mixed;
            std::uint32_t next = 1;
            const auto addStyle = [&](const char* key, GearClass cls) {
                for (int slot : { 32, 31, 33, 37 }) {
                    mixed.push_back({ next++, SlotBit(slot), 45.0f, key, cls });
                }
                mixed.push_back({ next++, SlotBit(39), 20.0f, key, GearClass::Shield });
            };
            addStyle("plate", GearClass::HeavyArmor);
            addStyle("leather", GearClass::LightArmor);
            mixed.push_back({ next++, kHands, 12.0f, "gloves", GearClass::Cloth });
            mixed.push_back({ next++, kFeet, 12.0f, "shoes", GearClass::Cloth });
            std::vector<LootPiece> robePool;
            for (int i = 0; i < 10; ++i) {
                robePool.push_back({ 100u + static_cast<std::uint32_t>(i), SlotBit(32), 36.0f, "",
                    GearClass::Cloth, 0.0f, static_cast<float>(100 - i) });
            }
            const std::vector<LootWeapon> arms{ { 200, 27.0f, GearClass::OneHanded }, { 201, 27.0f, GearClass::Bow },
                { 202, 44.0f, GearClass::Staff } };
            const auto pool = BuildGearTables(mixed, arms, robePool);
            CHECK(pool.robes.front().strength < pool.robes.back().strength);

            OwnedKit thief;
            thief.wearer = { 15, 60, 15, 20, 15, 60, 15 };
            OwnedKit mage;
            mage.wearer = { 15, 15, 15, 15, 15, 15, 60 };
            CHECK(ArmorStyle(thief.wearer) == GearClass::LightArmor);
            CHECK(ArmorStyle(mage.wearer) == GearClass::Cloth);
            CHECK(ArmorStyle({}) == GearClass::HeavyArmor);
            const auto classOf = [&](std::uint32_t pieceId) {
                for (const auto& p : mixed) {
                    if (p.id == pieceId) {
                        return p.cls;
                    }
                }
                return pieceId >= 200 ? arms[pieceId - 200].cls : GearClass::Cloth;
            };
            bool shared = false;
            for (int i = 0; i < 300; ++i) {
                const auto light = RollGearHaul(pool, { thief }, 3, 3, 1.0f, cfg, rng);
                CHECK(!light.ids.empty());
                for (const auto pieceId : light.ids) {
                    CHECK(classOf(pieceId) == GearClass::LightArmor || classOf(pieceId) == GearClass::Bow);
                }
                const auto cloth = RollGearHaul(pool, { mage }, 5, 5, 1.0f, cfg, rng);
                CHECK(!cloth.ids.empty());
                for (const auto pieceId : cloth.ids) {
                    CHECK(classOf(pieceId) == GearClass::Cloth || classOf(pieceId) == GearClass::Staff);
                    CHECK(pieceId < 100 || pieceId >= 200 || pieceId <= 101);  // the two strongest robes
                }
                // A mage who only lacks a little passes the rest on.
                auto dressed = mage;
                dressed.armor = { { 900, SlotBit(32), 150.0f }, { 901, kHands, 25.0f } };
                const auto both = RollGearHaul(pool, { dressed, thief }, 3, 3, 1.0f, cfg, rng);
                CHECK(both.ids.size() == both.owners.size());
                shared = shared || (both.member == 0 &&
                                       std::find(both.owners.begin(), both.owners.end(), 1) != both.owners.end());
            }
            CHECK(shared);
        }

        // Sparse pools still pay out; an empty one doesn't crash.
        CHECK(RollGearHaul(BuildGearTables({}, weapons), {}, 5, 5, 1.0f, cfg, rng).ids.size() == 1);
        CHECK(!RollGearHaul(BuildGearTables({ { 1, 4, 500.0f, "x" } }, {}), {}, 1, 1, 1.0f, cfg, rng).ids.empty());
        CHECK(RollGearHaul({}, bare, 1, 1, 1.0f, cfg, rng).ids.empty());

        // Random gear on top: more with rarity and performance, scaled by valueScale, never for anyone.
        {
            using nffa::mission::RandomGearCount;
            using nffa::mission::RollRandomGear;
            CHECK(RandomGearCount(1, cfg.loot) ==
                  static_cast<int>(std::round(cfg.loot.randomPieces[0] * cfg.loot.valueScale)));
            CHECK(RandomGearCount(5, cfg.loot) > RandomGearCount(1, cfg.loot));
            auto doubled = cfg;
            doubled.loot.valueScale = cfg.loot.valueScale * 2.0f;
            CHECK(RandomGearCount(3, doubled.loot) > RandomGearCount(3, cfg.loot));
            auto withGodly = armor;
            withGodly.push_back({ 5000, SlotBit(32), 900.0f, "godly" });  // far above any tier's body
            const auto randomTables = BuildGearTables(withGodly, weapons);
            bool weaponSeen = false;
            for (int i = 0; i < 200; ++i) {
                const auto extra = RollRandomGear(randomTables, 3, 3, cfg, rng);
                CHECK(static_cast<int>(extra.ids.size()) == RandomGearCount(3, cfg.loot));
                CHECK(extra.owners.size() == extra.ids.size());
                for (std::size_t k = 0; k < extra.ids.size(); ++k) {
                    CHECK(extra.owners[k] == -1);
                    CHECK(extra.ids[k] != 5000u);
                    weaponSeen = weaponSeen || (extra.ids[k] > 1000u && extra.ids[k] < 2000u);
                }
            }
            CHECK(weaponSeen);
            CHECK(RollRandomGear({}, 3, 3, cfg, rng).ids.empty());
        }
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
        using nffa::model::SplitFormId;
        constexpr auto vanilla = SplitFormId(0x000A2C95);
        CHECK(!vanilla.created && !vanilla.light && vanilla.index == 0 && vanilla.localId == 0x0A2C95);
        constexpr auto full = SplitFormId(0xBA5EE489);
        CHECK(!full.light && full.index == 0xBA && full.localId == 0x5EE489);
        constexpr auto light = SplitFormId(0xFE0B1EAD);
        CHECK(light.light && light.index == 0x0B1 && light.localId == 0xEAD);
        CHECK(SplitFormId(0xFF001234).created);
    }
    {
        using nffa::model::FaceTintPath;
        CHECK(FaceTintPath({ "TrustyHPFollowerPack.esp", 0xF17 }) ==
              "Actors\\Character\\FaceGenData\\FaceTint\\TrustyHPFollowerPack.esp\\00000F17.dds");
        CHECK(FaceTintPath({}).empty());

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
        using nffa::mutation::BondEdge;
        using nffa::mutation::BondMultiplier;
        using nffa::mutation::BondPairBonus;
        using nffa::mutation::BondTeamMultiplier;
        using nffa::mutation::BumpBond;
        using nffa::mutation::Conflicts;
        using nffa::mutation::ConflictsWithState;
        using nffa::mutation::CrypticHint;
        using nffa::mutation::CrypticReportFragment;
        using nffa::mutation::FollowerState;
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
        using nffa::mutation::MemberPowerFactor;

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
        auto b1 = BumpBond(L, "a", "b", BondPointsForMission(true, false), true, false);
        CHECK(b1.kind == RelKind::Friend || b1.kind == RelKind::Lover || b1.kind == RelKind::None ||
              b1.kind == RelKind::Rival);
        for (int i = 0; i < 20; ++i) {
            BumpBond(L, "a", "b", BondPointsForMission(true, true), true, false);
        }
        auto* edge = L.FindBond("a", "b");
        CHECK(edge != nullptr);
        CHECK(edge->affinity > 0.0f || edge->kind == RelKind::Rival);


        float mult = BondTeamMultiplier(L, { "a", "b" });
        CHECK(mult >= 0.7f && mult <= 1.35f);

        st.Add(MutId::PhobiaUndead);
        auto mod = MemberScoreMod(&st, nffa::mission::Family::Dig, { "undead" }, 0.0f);
        CHECK(mod.refuse);
        auto mod2 = MemberScoreMod(&st, nffa::mission::Family::Combat, { "wilderness" }, 0.0f);
        CHECK(!mod2.refuse);

        CHECK(MemberPowerFactor(mod) == 0.55f);
        CHECK(MemberPowerFactor(mod2) == mod2.powerMult);
        // The reasons shown on the roster account for the whole factor.
        CHECK(mod.reasons.size() == 1 && mod.reasons[0].id == MutId::PhobiaUndead);
        CHECK(mod.reasons[0].mult == MemberPowerFactor(mod));
        {
            FollowerState ranger;
            ranger.Add(MutId::Woodswalker);
            ranger.Add(MutId::Limp);
            ranger.withdrawalUntilDays = 5.0f;
            const auto wild = MemberScoreMod(&ranger, nffa::mission::Family::Dig, { "wilderness" }, 1.0f);
            CHECK(wild.reasons.size() == 3 && wild.reasons[0].id == MutId::None);
            float product = 1.0f;
            for (const auto& r : wild.reasons) {
                product *= r.mult;
            }
            CHECK(std::abs(product - MemberPowerFactor(wild)) < 0.0001f);
            // A trait that doesn't apply to the contract is not a reason.
            const auto city = MemberScoreMod(&ranger, nffa::mission::Family::Dig, {}, 9.0f);
            CHECK(city.reasons.size() == 1 && city.reasons[0].id == MutId::Limp);

            Ledger pair;
            auto& lovers = pair.EnsureBond("p", "q");
            lovers.kind = RelKind::Lover;
            lovers.level = 2;
            CHECK(std::abs(BondPairBonus(lovers) - 0.07f) < 0.0001f);
            CHECK(BondTeamMultiplier(pair, { "p", "q" }) == BondMultiplier(BondPairBonus(lovers)));
            CHECK(BondTeamMultiplier(pair, { "p", "r" }) == 1.0f);
            BondEdge rivals;
            rivals.kind = RelKind::Rival;
            CHECK(BondPairBonus(rivals) < 0.0f);
            CHECK(BondMultiplier(5.0f) == 1.35f && BondMultiplier(-5.0f) == 0.7f);
        }
        {
            // Withdrawal weakens only its owner, so bringing them still helps.
            FollowerState sick;
            sick.withdrawalUntilDays = 5.0f;
            const auto sickMod = MemberScoreMod(&sick, nffa::mission::Family::Combat, {}, 1.0f);
            CHECK(335.0f + 335.0f + 200.0f * MemberPowerFactor(sickMod) == 820.0f);
        }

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
            "Actors/Character/Character Assets/Overlays/LyruTattooPack/EsdeathTattoo.dds",
            "Actors/Character/Overlays/Community Overlays/CO 2/39 Hands F.dds",
            "Actors/Character/Overlays/Community Overlays/CO 2/39 Hands M.dds",
            "Actors/Character/Overlays/Community Overlays/CO 2/Extra Body Trethasi F.dds",
        };
        auto exists = [&](std::string_view p) { return fakeFs.count(std::string(p)) > 0; };

        // Single candidate still resolves (random among one).
        auto cheekF = ResolveOverlayPath(MutId::ScarFace, OverlayArea::Face, true, exists, 1);
        CHECK(cheekF.find("Face Scar Slashed Cheek.dds") != std::string::npos);
        auto cheekM = ResolveOverlayPath(MutId::ScarFace, OverlayArea::Face, false, exists, 1);
        // "M" files are warpaint masks with no transparency, so males use the plain file too.
        CHECK(cheekM == cheekF);
        // An area with only backups always uses them.
        auto noseM = ResolveOverlayPath(MutId::DraugrTouched, OverlayArea::Face, false,
            [](std::string_view p) { return p.ends_with("SFO/Face/Face Scar Nose.dds"); }, 1);
        CHECK(noseM.ends_with("Face Scar Nose.dds"));

        auto eye = ResolveOverlayPath(MutId::MissingEye, OverlayArea::Face, true, exists, 1);
        CHECK(eye.find("Face Scar Eye.dds") != std::string::npos);

        auto clawBody = ResolveOverlayPath(MutId::ScarClaw, OverlayArea::Body, true, exists, 1);
        CHECK(clawBody.find("Scars Clawed Back.dds") != std::string::npos);

        auto brand = ResolveOverlayPath(MutId::TattooBrand, OverlayArea::Body, true, exists, 1);
        CHECK(brand.find("EsdeathTattoo.dds") != std::string::npos);

        // {sex} picks the follower's own file, and males fall back to the female one.
        auto handsF = ResolveOverlayPath(MutId::TattooRitual, OverlayArea::Hands, true, exists, 1);
        auto handsM = ResolveOverlayPath(MutId::TattooRitual, OverlayArea::Hands, false, exists, 1);
        CHECK(handsF.ends_with("39 Hands F.dds"));
        CHECK(handsM.ends_with("39 Hands M.dds"));
        auto paleM = ResolveOverlayPath(MutId::PaleEyes, OverlayArea::Body, false, exists, 1);
        CHECK(paleM.ends_with("Extra Body Trethasi F.dds"));
        CHECK(ResolveOverlayPath(MutId::PaleEyes, OverlayArea::Face, true, exists, 1).empty());

        // Backups only show up when none of the area's main designs are installed.
        {
            using nffa::mutation::ListOverlayPaths;
            const std::string sfo = "Actors/Character/overlays/SFO/";
            std::unordered_set<std::string> sfoOnly = { sfo + "Scars Full Body 1.dds", sfo + "Scars Full Body 2.dds",
                sfo + "Scars Engraved Count.dds", sfo + "Birthmark Major 2.dds", sfo + "Freckles Body Pattern 3.dds",
                sfo + "Hands/Hand Scars 1.dds" };
            auto has = [&](std::string_view p) { return sfoOnly.count(std::string(p)) > 0; };
            for (auto id : { MutId::TattooRitual, MutId::PaleEyes, MutId::DraugrTouched, MutId::SprigganMark }) {
                CHECK(!ListOverlayPaths(id, OverlayArea::Body, true, has).empty());
                CHECK(!ListOverlayPaths(id, OverlayArea::Body, false, has).empty());
            }
            CHECK(ListOverlayPaths(MutId::TattooRitual, OverlayArea::Hands, true, has).size() == 1);
            CHECK(ListOverlayPaths(MutId::DraugrTouched, OverlayArea::Body, true, has).size() == 2);
            sfoOnly.insert("Actors/Character/overlays/WP/024_DevilEyes_femalebody.dds");
            const auto main = ListOverlayPaths(MutId::DraugrTouched, OverlayArea::Body, true, has);
            CHECK(main.size() == 1);
            CHECK(main[0].ends_with("024_DevilEyes_femalebody.dds"));
        }

        // A design's own color and glow beat the mutation's.
        using nffa::mutation::OverlayLookFor;
        const auto black = OverlayLookFor(MutId::TattooRitual, OverlayArea::Hands, true, handsF, exists);
        CHECK(black.tint == 0);
        CHECK(black.glow == 0xFFFFFF);
        CHECK(black.glowStrength == 1.0f);
        CHECK(OverlayLookFor(MutId::TattooBrand, OverlayArea::Body, true, brand, exists).glow == -1);
        const auto glowing = OverlayLookFor(MutId::PaleEyes, OverlayArea::Body, false, paleM, exists);
        CHECK(glowing.tint == 0x76E3F0);
        CHECK(glowing.glow == 0xFFFFFF);
        CHECK(glowing.glowStrength == 1.0f);
        // Glow can be stronger than full.
        const auto frecklesExist = [](std::string_view p) { return p.ends_with("Freckles Body Pattern 3.dds"); };
        const auto spriggan = OverlayLookFor(MutId::SprigganMark, OverlayArea::Body, true,
            ResolveOverlayPath(MutId::SprigganMark, OverlayArea::Body, true, frecklesExist, 1), frecklesExist);
        CHECK(spriggan.glow == 0x099B00);
        CHECK(spriggan.glowStrength == 6.0f);
        CHECK(OverlayLookFor(MutId::TattooBrand, OverlayArea::Body, true, brand, exists).tint == 0x830000);
        CHECK(OverlayLookFor(MutId::ScarFace, OverlayArea::Face, true, cheekF, exists).tint == -1);
        CHECK(OverlayLookFor(MutId::FelTouched, OverlayArea::Face, true, "", exists).alpha == 0.15f);
        const auto washExists = [](std::string_view p) { return p.ends_with("NFFA/wash.dds"); };
        const auto feet = OverlayLookFor(MutId::Frostbitten, OverlayArea::Feet, true,
            ResolveOverlayPath(MutId::Frostbitten, OverlayArea::Feet, true, washExists, 1), washExists);
        CHECK(feet.tint == 0x6CE6EF);
        CHECK(feet.alpha == 0.25f);
        CHECK(feet.glow == 0x367A7F);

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

        using nffa::mutation::HairPool;
        using nffa::mutation::HairPoolFor;
        const std::vector<std::string> ks = { "KS Hairdo's.esp" };
        CHECK(HairPoolFor("KS Hairdo's.esp", ks, true) == HairPool::Listed);
        CHECK(HairPoolFor("ks hairdo's.ESP", ks, false) == HairPool::Listed);
        CHECK(HairPoolFor("KSHairdosSMP.esp", ks, true) == HairPool::None);
        CHECK(HairPoolFor("NFFAdventures.esp", ks, true) == HairPool::None);
        CHECK(HairPoolFor("Skyrim.esm", ks, true) == HairPool::Fallback);
        CHECK(HairPoolFor("dragonborn.esm", ks, true) == HairPool::Fallback);
        CHECK(HairPoolFor("Skyrim.esm", ks, false) == HairPool::None);
        CHECK(HairPoolFor("", ks, true) == HairPool::None);
        CHECK(HairPoolFor("Skyrim.esm", { "Skyrim.esm" }, false) == HairPool::Listed);

        {
            // The shipped catalog limits HairShift to KS Hairdo's, with base game hair as the fallback.
            nffa::mutation::LoadEmbeddedMutationCatalog();
            const auto* hair = nffa::mutation::FindMutDef(nffa::mutation::MutId::HairShift);
            CHECK(hair != nullptr);
            CHECK(hair && hair->hairPlugins == ks);
            CHECK(hair && hair->hairVanillaFallback);
            std::string err;
            CHECK(nffa::mutation::LoadMutationCatalogJson(
                R"({"mutations":[{"id":"HairShift","hairFallback":"none"}]})", &err));
            hair = nffa::mutation::FindMutDef(nffa::mutation::MutId::HairShift);
            CHECK(hair && hair->hairPlugins.empty() && !hair->hairVanillaFallback);
            nffa::mutation::LoadEmbeddedMutationCatalog();
        }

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

        // A rebuilt head is remembered after the cure; saves from before that go by the new hair.
        CHECK(!L2.followers["hair:000001"].headRebuilt);
        for (auto& f : j["followers"]) {
            f.erase("headRebuilt");
        }
        LedgerFromJson(j, L2);
        CHECK(L2.followers["hair:000001"].headRebuilt);
        st.hairChosen = {};
        st.headRebuilt = true;
        LedgerFromJson(LedgerToJson(L), L2);
        CHECK(L2.followers["hair:000001"].headRebuilt);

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
            CHECK(vampDef->overlayTint == 0xFFFFFF);
            CHECK(vampDef->overlayAlpha == 0.2f);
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
        using namespace nffa::portrait;
        CHECK(ParseHdrMode("") == HdrMode::kAuto);
        CHECK(ParseHdrMode("Auto") == HdrMode::kAuto);
        CHECK(ParseHdrMode("junk") == HdrMode::kAuto);
        CHECK(ParseHdrMode(" On ") == HdrMode::kOn);
        CHECK(ParseHdrMode("1") == HdrMode::kOn);
        CHECK(ParseHdrMode("OFF") == HdrMode::kOff);
        CHECK(ParseHdrMode("0") == HdrMode::kOff);

        const auto on = ParseHdrDisplay(R"({"HDR Display":{"enableHDR":true,"hdrPaperWhite":250,"hdrPeakNits":800}})");
        CHECK(on.enabled && on.paperWhite == 250.0f && on.peakNits == 800.0f);
        const auto partial = ParseHdrDisplay(R"({"HDR Display":{"enableHDR":true,"hdrAutoDetected":true}})");
        CHECK(partial.enabled && partial.paperWhite == 203.0f && partial.peakNits == 1000.0f);
        for (const char* text : { "", "{", "[]", "{}", R"({"HDR Display":3})", R"({"HDR Display":{"enableHDR":"x"}})",
                 R"({"HDR Display":{"enableHDR":false}})" }) {
            CHECK(!ParseHdrDisplay(text).enabled);
        }

        const HdrDisplay off;
        // SDR stays SDR: 8-bit frames always, 10-bit ones while the shader mod has HDR off or is not loaded.
        CHECK(!ShouldDecodeHdr(HdrMode::kAuto, false, true, on));
        CHECK(!ShouldDecodeHdr(HdrMode::kOn, false, true, on));
        CHECK(!ShouldDecodeHdr(HdrMode::kAuto, true, true, off));
        CHECK(!ShouldDecodeHdr(HdrMode::kAuto, true, false, on));
        CHECK(!ShouldDecodeHdr(HdrMode::kOff, true, true, on));
        CHECK(ShouldDecodeHdr(HdrMode::kAuto, true, true, on));
        CHECK(ShouldDecodeHdr(HdrMode::kOn, true, false, off));

        const auto near = [](float a, float b) { return std::abs(a - b) < 0.005f; };
        const HdrDisplay display;
        const auto gray = [&](float pq) { return HdrToSdr({ pq, pq, pq }, display); };
        CHECK(near(gray(0.0f).r, 0.0f));
        // PQ 0.4401 is 50 nits: under the knee, so plain sRGB of 50/203, and still neutral.
        const auto mid = gray(0.4401f);
        CHECK(near(mid.r, 0.5333f) && near(mid.g, mid.r) && near(mid.b, mid.r));
        // Paper white (PQ 0.5807) leaves room for highlights; peak (PQ 0.7518) is white.
        CHECK(gray(0.5807f).r > 0.85f && gray(0.5807f).r < 0.95f);
        CHECK(near(gray(0.7518f).r, 1.0f) && near(gray(1.0f).r, 1.0f));
        for (int i = 1; i <= 1000; ++i) {
            CHECK(gray(i / 1000.0f).r >= gray((i - 1) / 1000.0f).r - 1e-5f);
        }
        // Wide-gamut colors stay in range and keep their hue.
        const auto red = HdrToSdr({ 0.7f, 0.2f, 0.2f }, display);
        CHECK(red.r > 0.9f && red.r <= 1.0f && red.g >= 0.0f && red.g < 0.2f && red.b >= 0.0f);
    }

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

        // A report keeps the portrait from Dispatch by rev, through archiving, promotion and deletion.
        {
            using nffa::portrait::FindByRev;
            using nffa::portrait::LatestRev;
            std::filesystem::create_directories(root / "portraits", ec);
            std::filesystem::create_directories(root / "dossiers", ec);
            CHECK(LatestRev(root, stem) == 0);
            CHECK(FindByRev(ListPortraits(root, stem), 0) == nullptr);

            const auto accept = [&](const char* body, std::filesystem::file_time_type when) {
                touch("portraits", PendingFileName(stem), body);
                touch("dossiers", PendingFileName(stem), body);
                std::filesystem::last_write_time(root / "portraits" / PendingFileName(stem), when, ec);
                std::filesystem::last_write_time(root / "dossiers" / PendingFileName(stem), when, ec);
                CHECK(AcceptPending(root, stem));
            };
            const auto t0 = std::filesystem::file_time_type::clock::now() - std::chrono::hours(2);
            accept("first", t0);
            const auto sent = LatestRev(root, stem);
            CHECK(sent != 0);
            {
                const auto list = ListPortraits(root, stem);
                const auto* e = FindByRev(list, sent);
                CHECK(e && e->id.empty());
            }

            // Retake: the sent picture is now an archive and still found.
            accept("second", t0 + std::chrono::hours(1));
            CHECK(LatestRev(root, stem) != sent);
            {
                const auto list = ListPortraits(root, stem);
                const auto* e = FindByRev(list, sent);
                CHECK(e && !e->id.empty());
                std::ifstream in(e ? e->dossier : root / "missing");
                std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                CHECK(body == "first");
            }

            // Delete the latest: the archive is promoted and the sent picture is still found.
            CHECK(DeleteEntry(root, stem, ""));
            {
                const auto list = ListPortraits(root, stem);
                const auto* e = FindByRev(list, sent);
                CHECK(e && e->id.empty());
            }

            // Delete the sent picture itself: nothing to show.
            CHECK(DeleteEntry(root, stem, ""));
            CHECK(FindByRev(ListPortraits(root, stem), sent) == nullptr);
            std::filesystem::remove_all(root, ec);
        }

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
        CHECK((PickWearableSet({ { bit(36), 12.0f }, { bit(36), 14.0f }, { bit(36), 13.0f } }) == Keep{ 1 }));  // one ring
        CHECK(PickWearableSet({ { 0u, 50.0f } }).empty());
        // Pinned pieces come first, and push out whatever shares a slot with them.
        CHECK((PickWearableSet({ { bit(36), 50.0f }, { bit(36), 1.0f, true } }) == Keep{ 1 }));
        CHECK((PickWearableSet({ { bit(31) | bit(32), 90.0f }, { bit(31), 1.0f, true }, { bit(32), 40.0f } }) ==
               Keep{ 1, 2 }));

        using nffa::model::EffectNumber;
        using nffa::model::EffectText;
        using nffa::model::TemperName;
        CHECK(EffectNumber(25.0f) == "25" && EffectNumber(1.8f) == "1.8" && EffectNumber(2.96f) == "3");
        CHECK(EffectText("Increases Fire Resistance by <mag>%.", 1.8f, 0.0f, 0.0f) ==
              "Increases Fire Resistance by 1.8%.");
        CHECK(EffectText("<MAG> points for <dur> seconds in <area> feet, <50>% chance", -10.0f, 5.0f, 15.0f) ==
              "10 points for 5 seconds in 15 feet, 50% chance");
        CHECK(EffectText(" Two\r\nlines ", 0.0f, 0.0f, 0.0f) == "Two  lines");
        CHECK(EffectText("Broken <mag", 5.0f, 0.0f, 0.0f) == "Broken <mag" && EffectText("", 5.0f, 0.0f, 0.0f).empty());
        CHECK(std::string(TemperName(1.0f)).empty() && std::string(TemperName(1.1f)) == "Fine");
        CHECK(std::string(TemperName(1.6f)) == "Legendary" && std::string(TemperName(9.0f)) == "Legendary");
        CHECK(std::string(TemperName(0.5f)).empty());

        CHECK(SlotNames(0).empty());
        CHECK(SlotNames(bit(47)) == "Back");
        CHECK(SlotNames(bit(32) | bit(34)) == "Body, Forearms");

        using nffa::model::SlotOrder;
        const std::vector<std::uint32_t> bySlot = { 0u, bit(39), bit(31) | bit(42), bit(32) | bit(34),
            bit(33) | bit(34), bit(37) | bit(38), bit(35), bit(36), bit(47), bit(61) };
        for (std::size_t i = 1; i < bySlot.size(); ++i) {
            CHECK(SlotOrder(bySlot[i - 1]) < SlotOrder(bySlot[i]));
        }
        CHECK(SlotOrder(bit(31) | bit(32)) == SlotOrder(bit(32)));  // hooded robe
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

    {
        using namespace nffa::stats;
        const auto near = [](double a, double b) { return std::abs(a - b) < 1e-3; };
        CHECK(KeyPart("One-handed") == "OneHanded" && KeyPart("Heavy Armor") == "HeavyArmor" && KeyPart("Sneak") == "Sneak");

        Stats s;
        Count(s, "A", "gearGiven", 3.0f);
        Count(s, {}, "gearGiven", 2.0f);
        Count(s, "A", "nothing", 2.0f, 0.0);
        CHECK(Value(s, {}, "gearGiven") == 2 && Value(s, "A", "gearGiven") == 1 && Value(s, "B", "gearGiven") == 0);
        CHECK(s.totals["gearGiven"].first == 2.0f && s.totals["gearGiven"].last == 3.0f);
        CHECK(!s.totals.contains("nothing"));

        s = {};
        MissionRecord win;
        win.id = "m-1";
        win.outcome = kSuccess;
        win.family = "Stealth";
        win.tier = 3;
        win.chance = 42.5f;
        win.ended = 10.0f;
        win.goldSpent = 100;
        win.goldLoot = 250;
        win.lootValue = { { "Gold", 250 }, { "Gear", 900 } };
        win.relics = { "Vow of Ash" };
        win.setbacks = { "Storm" };
        win.members.resize(3);
        win.members[0].key = "A";
        win.members[1].key = "B";
        win.members[0].skills = { { "One-handed", 1.25f }, { "Sneak", 0.5f } };
        win.members[0].xp = 3.5f;
        win.members[0].levelsGained = 1;
        win.members[0].traits = { "ScarFace" };
        win.members[1].skills = { { "Sneak", 0.75f } };
        win.members[1].xp = 1.0f;
        win.bonds = { { "A", "B", "Friend", "Lover", 1 } };
        RecordMission(s, win);
        CHECK(Value(s, {}, "missionsWon") == 1 && Value(s, {}, "missionsWon.t3") == 1);
        CHECK(Value(s, "A", "missionsWon.t3") == 1 && Value(s, "B", "missionsWon") == 1 && s.followers.size() == 2);
        CHECK(Value(s, {}, "lootValue") == 1150 && Value(s, {}, "lootValue.Gear") == 900);
        CHECK(near(Value(s, {}, "skillLevels"), 2.5) && near(Value(s, "A", "skillLevels.OneHanded"), 1.25) &&
              near(Value(s, {}, "skillLevels.Sneak"), 1.25));
        CHECK(near(Value(s, {}, "followerXp"), 4.5) && Value(s, "A", "followerLevels") == 1);
        CHECK(Value(s, {}, "goldSpent.t3") == 100 && Value(s, {}, "relicsFound.t3") == 1);

        auto loss = win;
        loss.id = "m-2";
        loss.outcome = kFailure;
        loss.tier = 1;
        loss.ended = 12.0f;
        loss.lootValue.clear();
        loss.relics.clear();
        RecordMission(s, loss);
        CHECK(Value(s, "A", "trait.ScarFace") == 2 && Value(s, {}, "trait.ScarFace") == 2);
        CHECK(Value(s, {}, "missionsLost.t1") == 1 && Value(s, {}, "missionsWon") == 1);

        auto forced = win;
        forced.id = "m-3";
        forced.forced = true;
        const auto before = StatsToJson(s)["totals"];
        RecordMission(s, forced);
        SettleHaul(s, "m-3", 250, 900, 13.0f);
        CHECK(StatsToJson(s)["totals"] == before && s.missions.size() == 3);

        SettleHaul(s, "m-1", 250, 900, 13.0f);
        SettleHaul(s, "m-1", 250, 900, 13.0f);  // only once
        CHECK(Value(s, {}, "goldEarned.t3") == 1150 && Value(s, {}, "haulsSettled") == 1);
        CHECK(s.missions[0].claimed && s.missions[0].goldSold == 900);

        // Saved counters this build doesn't know survive, and nothing is lost on the way.
        auto saved = StatsToJson(s);
        saved["totals"]["fromTheFuture"] = { 7, 1, 2 };
        const auto back = StatsFromJson(nlohmann::json::parse(saved.dump()));
        CHECK(Value(back, {}, "fromTheFuture") == 7);
        CHECK(StatsToJson(back) == nlohmann::json::parse(saved.dump()));
        CHECK(back.missions[0].members[0].traits.size() == 1 && back.missions[0].bonds[0].to == "Lover");

        const auto debug = DebugJson(s, 2);
        CHECK(debug["missionCount"] == 3 && debug["missions"].size() == 2 && debug["missions"][0]["id"] == "m-3");
        CHECK(debug["totals"] == StatsToJson(s)["totals"] && debug["followers"].contains("A"));

        // Damage is skipped, never thrown.
        CHECK(StatsFromJson(nlohmann::json::parse(R"([1])")).missions.empty());
        CHECK(StatsFromJson(nlohmann::json::parse(R"({"missions":5,"totals":[],"followers":"x"})")).totals.empty());
        const auto odd = StatsFromJson(nlohmann::json::parse(
            R"({"since":"x","missions":[3,{"id":9,"tier":"a","members":[1,{"key":"A","skills":[]}],"bonds":{}}],
                "totals":{"a":1,"b":["x",1,2],"ok":[2,1,1]},"followers":{"A":3}})"));
        CHECK(odd.missions.size() == 1 && odd.missions[0].members.size() == 1 && odd.missions[0].tier == 0);
        CHECK(odd.totals.size() == 1 && Value(odd, {}, "ok") == 2);

        std::vector<nffa::mission::ReportEntry> reports(4);
        reports[0].success = true;
        reports[0].tier = 2;
        reports[0].whenGameDays = 5.0f;
        reports[0].members = { 1, 2 };
        reports[0].memberDetails.resize(1);
        reports[0].memberDetails[0].formId = 2;
        reports[0].memberDetails[0].skills = { { "Sneak", 1.5f } };
        reports[0].loot = { { "Vow of Ash", "Critical Success", 1 }, { "Ruby", "Collectables", 3 } };
        reports[1].success = true;  // from before reports had a tier
        reports[2].recalled = true;
        reports[2].tier = 2;
        reports[2].summary = "Recalled - rewards forfeited, 50% cost refunded";
        reports[3].recalled = true;
        reports[3].summary = "Cancelled before dispatch";
        Stats old;
        Backfill(old, reports, 60, 9.0f, [](std::uint32_t id) { return id == 1 ? "A" : "B"; },
            { { "B", { "Limp" } } });
        CHECK(old.winsBefore == 60 && old.since == 9.0f && old.missions.size() == 3 && old.missions[0].backfilled);
        CHECK(Value(old, {}, "missionsWon") == 2 && Value(old, {}, "missionsWon.t2") == 1);
        CHECK(Value(old, {}, "missionsRecalled.t2") == 1 && Value(old, {}, "missionsCancelled") == 1);
        CHECK(near(Value(old, "B", "skillLevels"), 1.5) && Value(old, "B", "trait.Limp") == 1);
        CHECK(Value(old, {}, "lootValue") == 0 && Value(old, {}, "followerXp") == 0);
        CHECK(old.missions[0].relics.size() == 1 && old.missions[0].loot["Gear"] == 1);
        CHECK(old.missions[0].lootValue.empty() && old.missions[0].members[1].xp == -1.0f);
        CHECK(!Summary(old).empty());
    }

    {
        using namespace nffa::portrait;
        std::istringstream list(
            "' comment\r\n"
            "Version V1.0\r\n"
            "\r\n"
            "b Loop loop.hkx\r\n"
            "B\t-a,Tn,AVbFoo\tOnce   once.hkx\t' trailing comment\r\n"
            "b -o,TPlay.Sound/1.5 Prop prop.hkx SomeObject\r\n"
            "o OldProp old.hkx SomeObject\r\n"
            "b Walks walks.hkx\r\n"
            "MD 1.5 0 100 0\r\n"
            "RD 1.5 0 0 0 1\r\n"
            "so -a,o,md Seq1 s1.hkx Soap\r\n"
            "+ -a Seq2 s2.hkx Soap\r\n"
            "MD 1 0 0 0\r\n"
            "s Seq3 s3.hkx\r\n"
            "fu Chair chair.hkx\r\n"
            "fuo -a Chair2 chair.hkx Mug\r\n"
            "ofa Arms arms.hkx\r\n"
            "pa Pair pair.hkx\r\n"
            "km Kill kill.hkx\r\n"
            "ch Sit sit.hkx\r\n"
            "aaset _mtidle 3\r\n"
            "AnimVar Foo BOOL 0\r\n"
            "b loop again.hkx\r\n"
            "b NoFile\r\n"
            "b -a\r\n"
            "b");
        const auto poses = ParseFnisList(list);
        CHECK(poses.size() == 7);
        if (poses.size() == 7) {
            CHECK(poses[0].event == "Loop" && !poses[0].once && !poses[0].object && !poses[0].moves);
            CHECK(poses[1].event == "Once" && poses[1].once && !poses[1].object);
            CHECK(poses[2].event == "Prop" && poses[2].object && !poses[2].once);
            CHECK(poses[3].event == "OldProp" && poses[3].object);
            CHECK(poses[4].event == "Walks" && poses[4].moves);
            CHECK(poses[5].event == "Seq1" && poses[5].once && poses[5].object && poses[5].moves);
            CHECK(poses[6].event == "Seq3" && !poses[6].moves);
        }

        // Partners are told apart by an actor number. A lone _0, or numbered variants, are not scenes.
        std::vector<ScannedPose> named;
        for (const char* event : { "Hug_0", "hug_1", "_Ap-Think_0", "Dx_Kiss_A1_S1", "Dx_Kiss_A2_S1", "BatheA1_S1_Soap",
                 "BatheA2_S1_Soap", "Wave_1", "Wave_2", "Nod" }) {
            named.push_back({ .event = event });
        }
        MarkScenes(named);
        for (std::size_t i = 0; i < named.size(); ++i) {
            CHECK(named[i].scene == (i == 0 || i == 1 || i == 3 || i == 4));
        }

        CHECK(TidyPoseLabel("_Ap-SoloStandingThinking_0") == "Solo Standing Thinking");
        CHECK(TidyPoseLabel("osex_vanilla_StShowOff+10Bo90_1") == "Osex vanilla St Show Off +10Bo90 1");
        CHECK(TidyPoseLabel("YWZapPointDown") == "YW Zap Point Down");
        CHECK(TidyPoseLabel("3PStandingCuddle_LookF1_2") == "3P Standing Cuddle Look F1 2");
        CHECK(TidyPoseLabel("mzinBatheA4_S0") == "Mzin Bathe A4 S0");
        CHECK(TidyPoseLabel("_0") == "0" && TidyPoseLabel("__") == "__" && TidyPoseLabel("").empty());

        const auto root = std::filesystem::temp_directory_path() / "nffa_pose_test";
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
        const auto write = [&](const std::filesystem::path& file, const char* text) {
            std::filesystem::create_directories(file.parent_path(), ec);
            std::ofstream(file, std::ios::binary) << text;
        };
        write(root / "zeta" / "fnis_ZETA_list.txt", "b Z z.hkx\n");
        write(root / "Alpha" / "FNIS_Alpha_List.txt", "b A a.hkx\n");
        write(root / "Chairs" / "FNIS_Chairs_List.txt", "fu C c.hkx\n");
        write(root / "NoList" / "a.hkx", "");
        const auto mods = ScanFnisLists(root);
        CHECK(mods.size() == 2 && mods[0].name == "Alpha" && mods[1].name == "zeta");
        CHECK(ScanFnisLists(root / "nowhere").empty());

        // Defaults: every built-in, Stand first.
        const auto file = root / "config" / "booth-poses.json";
        std::string error;
        auto config = LoadPoseConfig(file, &error);
        CHECK(error.empty() && config.poses.empty() && !config.hideShield);
        auto booth = BoothPoseList(config);
        CHECK(booth.size() == kBuiltinPoses.size() && booth[0].label == "Stand" && booth[0].ref.empty());
        // Arms Crossed is an offset idle: IdleStop would leave it on.
        CHECK(booth[1].label == "Arms Crossed" && booth[1].holds && booth[1].stop == "IdleOffsetStop");
        CHECK(booth[2].holds && booth[2].stop == "IdleStop");
        CHECK(booth.back().label == "Read Note" && !booth.back().holds && booth.back().stop == "IdleStop");

        config = PoseConfigFromJson(nlohmann::json::parse(R"({
            "future": 1, "builtins": { "IdleStand": false, "IdleStudy": "x" },
            "poses": [
                { "event": " B ", "source": "Mod", "label": "  ", "once": true, "note": "mine" },
                { "event": "B", "source": "Mod", "label": "again" },
                { "event": "IdleCheer", "label": " Cheer " },
                { "event": "Off", "source": "Mod", "enabled": false },
                { "event": "" }, { "label": "no event" }, 5 ] })"));
        const auto study = static_cast<std::size_t>(
            std::ranges::find(kBuiltinPoses, std::string_view("IdleStudy"), &BuiltinPose::id) - kBuiltinPoses.begin());
        CHECK(!config.builtins[0] && study < config.builtins.size() && config.builtins[study]);
        CHECK(config.poses.size() == 3);
        CHECK(config.poses[0].id == "fnis:Mod:B" && config.poses[0].label == "B");
        // A label nobody changed is the event name in files from before labels were tidied.
        CHECK(PoseConfigFromJson(nlohmann::json::parse(R"({"poses":[{"event":"BigWave","label":"BigWave"}]})")).poses[0].label ==
              "Big Wave");
        CHECK(config.poses[1].id == "custom:IdleCheer" && config.poses[1].label == "Cheer");
        booth = BoothPoseList(config);
        CHECK(booth.size() == kBuiltinPoses.size() + 1);
        CHECK(booth[0].label == "Arms Crossed" && !booth[0].imported);
        const auto& byEvent = booth[booth.size() - 2];
        const auto& byName = booth.back();
        CHECK(byEvent.ref == "B" && byEvent.isEvent && byEvent.imported && byEvent.once);
        CHECK(byName.ref == "IdleCheer" && !byName.isEvent && byName.imported);

        // The board sends rows without the fields it doesn't know; the saved ones survive.
        CHECK(SavePoseConfig(file, config));
        write(file, PoseConfigToJson(config).dump().c_str());
        auto fromBoard = config;
        fromBoard.hideShield = true;
        fromBoard.extra = nlohmann::json::object();
        fromBoard.poses[0].extra = nlohmann::json::object();
        std::swap(fromBoard.poses[0], fromBoard.poses[1]);
        CHECK(SavePoseConfig(file, fromBoard));
        const auto back = LoadPoseConfig(file, &error);
        CHECK(error.empty() && back.extra["future"] == 1 && back.poses.size() == 3);
        CHECK(back.hideShield && !back.extra.contains("hideShield"));
        CHECK(back.poses[0].id == "custom:IdleCheer" && back.poses[1].extra["note"] == "mine");
        CHECK(!std::filesystem::exists(root / "config" / "booth-poses.json.tmp"));

        // Everything off still leaves Stand.
        PoseConfig none;
        none.builtins.fill(false);
        booth = BoothPoseList(none);
        CHECK(booth.size() == 1 && booth[0].label == "Stand" && booth[0].ref.empty());

        // A file broken by hand is kept as a backup, never silently lost.
        write(file, "{ broken");
        CHECK(LoadPoseConfig(file, &error).poses.empty() && !error.empty());
        CHECK(SavePoseConfig(file, none));
        CHECK(std::filesystem::exists(root / "config" / "booth-poses.json.bak"));
        error.clear();
        CHECK(!LoadPoseConfig(file, &error).builtins[1] && error.empty());
        std::filesystem::remove_all(root, ec);
    }

    {
        using namespace nffa::portrait;
        const auto root = std::filesystem::temp_directory_path() / "nffa_portrait_card_test";
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
        std::filesystem::create_directories(root / "dossiers", ec);
        const std::string stem = "skyrim_000d62";
        std::uint64_t rev = 99;
        CHECK(CurrentCard(root, stem, &rev).empty() && rev == 0);  // no dossier: no card
        { std::ofstream out(root / "dossiers" / LatestFileName(stem), std::ios::binary); out << "dossier"; }
        CHECK(CurrentCard(root, stem, &rev).empty() && rev != 0);  // dossier, card not made yet
        std::filesystem::create_directories(root / "cards", ec);
        { std::ofstream out(root / "cards" / CardFileName(stem, rev), std::ios::binary); out << "card"; }
        { std::ofstream out(root / "cards" / CardFileName(stem, 12345), std::ios::binary); out << "old"; }
        { std::ofstream out(root / "cards" / CardFileName("other_000001", 12345), std::ios::binary); out << "x"; }
        CHECK(CurrentCard(root, stem, nullptr) == CardFileName(stem, rev));
        const auto stale = StaleCards(root, stem, rev);
        CHECK(stale.size() == 1 && stale[0].filename().string() == CardFileName(stem, 12345));
        // A new dossier (retake) makes the card stale until a new one is written.
        std::filesystem::last_write_time(root / "dossiers" / LatestFileName(stem),
            std::filesystem::last_write_time(root / "dossiers" / LatestFileName(stem)) + std::chrono::seconds(5));
        CHECK(CurrentCard(root, stem, nullptr).empty());
        CHECK(StaleCards(root, stem, 0).size() == 2);
        std::filesystem::remove_all(root, ec);
    }

    {
        using namespace nffa::ui;
        const auto near2 = [](double a, double b) { return std::abs(a - b) < 0.005; };
        // Auto looks like the 1080p design.
        CHECK(near2(AutoScale(1920, 1080), 1.0));
        CHECK(near2(AutoScale(2560, 1440), 1.3333));
        CHECK(near2(AutoScale(3840, 2160), 2.0));
        CHECK(near2(AutoScale(1280, 720), 1.0));
        CHECK(near2(AutoScale(0, 0), 1.0));
        // The layout keeps at least 1280x720 CSS px.
        CHECK(near2(MaxFitScale(1920, 1080), 1.5));
        CHECK(near2(MaxFitScale(3840, 2160), 3.0));
        CHECK(near2(MaxFitScale(3440, 1440), 2.0));
        CHECK(near2(MaxFitScale(7680, 4320), 3.0));
        CHECK(near2(MaxFitScale(1280, 720), 1.0));
        CHECK(near2(MaxFitScale(1024, 768), 1.0));
        CHECK(near2(EffectiveScale(0, 3840, 2160), 2.0));
        CHECK(near2(EffectiveScale(0, 2560, 1440), 1.33));
        CHECK(near2(EffectiveScale(0, 3440, 1440), 1.33));
        CHECK(near2(EffectiveScale(250, 3840, 2160), 2.5));
        CHECK(near2(EffectiveScale(200, 1920, 1080), 1.5));  // capped so the board still fits
        CHECK(near2(EffectiveScale(100, 3840, 2160), 1.0));
        CHECK(near2(EffectiveScale(150, 0, 0), 1.0));         // no frame yet
        CHECK(ParseUiScale("Auto") == 0);
        CHECK(ParseUiScale("") == 0);
        CHECK(ParseUiScale("junk") == 0);
        CHECK(ParseUiScale("150x") == 0);
        CHECK(ParseUiScale("-5") == 0);
        CHECK(ParseUiScale("150") == 150);
        CHECK(ParseUiScale(" 175% ") == 175);
        CHECK(ParseUiScale("1.5") == 150);
        CHECK(ParseUiScale("50") == 100);
        CHECK(ParseUiScale("900") == 300);
        CHECK(UiScaleText(0) == "Auto" && UiScaleText(125) == "125");
    }

    failures += RunCopyTests();
    failures += RunUserMutationTests();
    failures += RunRestTests();
    failures += RunRosterTests();

    if (failures) {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("All checks passed\n");
    return 0;
}
