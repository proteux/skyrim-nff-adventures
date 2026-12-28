// Follower energy, tavern leave, R&R trips and cures. Run from main.cpp.
#include "mission/Inns.h"
#include "mission/Rest.h"
#include "mission/Stamina.h"
#include "mutation/Bonds.h"
#include "mutation/Cures.h"
#include "mutation/CatalogData.h"
#include "mutation/Roll.h"
#include "mutation/State.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <optional>
#include <random>
#include <iterator>
#include <set>
#include <string>

namespace {
    int failures = 0;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            ++failures; \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        } \
    } while (0)

    using namespace nffa;

    void TestStatsOnce() {
        using mutation::MutId;
        mutation::FollowerState s;
        s.Add(MutId::Limp);
        CHECK(s.TakeUnappliedStats() == std::vector{ MutId::Limp });
        s.Add(MutId::FelTouched);
        s.Add(MutId::ScarFace);
        CHECK(s.TakeUnappliedStats() == std::vector{ MutId::FelTouched });  // the limp doesn't count twice
        CHECK(s.TakeUnappliedStats().empty());

        nlohmann::json j = s;
        const auto loaded = j.get<mutation::FollowerState>();
        CHECK(loaded.statsApplied == s.statsApplied);

        // Saves from before this was tracked applied each at least once.
        j.erase("statsApplied");
        auto old = j.get<mutation::FollowerState>();
        CHECK(old.TakeUnappliedStats().empty());
        mutation::CureEffects fx;
        CHECK(mutation::CureState(old, MutId::Limp, fx));
        CHECK(fx.undoStats.size() == 1 && fx.undoStats[0].delta == -8.0f);
    }

    void TestLostStats() {
        using mutation::MutId;
        mutation::FollowerState s;
        s.Add(MutId::WereReal);
        s.Add(MutId::Limp);
        s.Add(MutId::FelTouched);
        s.Add(MutId::SkillQuirkCombat);
        const auto wiped = [](std::uint32_t) { return 0.0f; };
        CHECK(s.LostStats(wiped).empty());  // nothing applied yet

        s.TakeUnappliedStats();
        s.wereSpeedApplied = true;
        const auto lost = s.LostStats(wiped);
        CHECK(lost.size() == 2);  // the lesson is learned, not a stat to put back
        for (const auto& t : lost) {
            CHECK(t.delta == (t.actorValue == 30 ? 12.0f : 25.0f));  // limp and werewolf speed share one
        }
        CHECK(s.LostStats([](std::uint32_t av) { return av == 30 ? 12.0f : 25.0f; }).empty());
        // Only fire resistance went.
        const auto fire = s.LostStats([](std::uint32_t av) { return av == 30 ? 12.0f : 0.0f; });
        CHECK(fire.size() == 1 && fire[0].actorValue == 41);
    }

    void TestCursedWeapons() {
        using mutation::MutId;
        // Each is handed out once; with none left, the curse isn't rolled, even when Config asks for it.
        mutation::Ledger ledger;
        mutation::RollContext ctx;
        ctx.tier = 3;
        ctx.success = true;
        ctx.maxMuts = 1;
        ctx.anyChanceOverride = 1.0f;
        for (const auto& def : mutation::MutationCatalog()) {
            ctx.weightOverrides[def.id] = def.id == MutId::CursedTrophy ? 1.0f : 0.0f;
        }
        std::set<std::uint32_t> seen;
        for (std::size_t i = 0; i < mutation::kCursedWeapons.size(); ++i) {
            ctx.rngSeed = static_cast<std::uint32_t>(i);
            ctx.cursedTaken = mutation::CursedTaken(ledger);
            CHECK(ctx.cursedTaken.size() == i);
            auto& s = ledger.Ensure("mod.esp:" + std::to_string(i));
            CHECK(mutation::RollForFollower(s, ctx).applied.size() == 1);
            CHECK(s.gear.size() == 1 && s.gear[0].cursed && !s.gear[0].given);
            CHECK(s.gear[0].plugin == mutation::kCursedPlugin && seen.insert(s.gear[0].localId).second);
            CHECK(i >= 3 || s.gear[0].localId <= 0x922);  // tier 3 starts with the glass ones
        }
        ctx.cursedTaken = mutation::CursedTaken(ledger);
        mutation::FollowerState late;
        CHECK(mutation::RollForFollower(late, ctx).applied.empty() && late.gear.empty());

        // The curse follows the weapon, and each carrier talks about it once.
        mutation::FollowerState s;
        CHECK(!s.SyncCurse(false, 0));
        CHECK(s.SyncCurse(true, 0) && s.Has(MutId::CursedTrophy) && s.pendingTalks.size() == 1);
        CHECK(!s.SyncCurse(true, 0));
        CHECK(s.SyncCurse(false, 0) && !s.Has(MutId::CursedTrophy) && s.pendingTalks.empty());
        CHECK(s.SyncCurse(true, 0) && s.pendingTalks.size() == 1);  // never got to say it
        s.pendingTalks.clear();
        CHECK(s.SyncCurse(false, 0));
        nlohmann::json j = s;
        s = j.get<mutation::FollowerState>();
        CHECK(s.SyncCurse(true, 0) && s.pendingTalks.empty());

        // Handed over once: a save remembers it, and older saves count as handed over.
        mutation::GearDelta g;
        j = g;
        CHECK(!j.get<mutation::GearDelta>().given);
        g.given = true;
        j = g;
        CHECK(j.get<mutation::GearDelta>().given);
        j.erase("given");
        CHECK(j.get<mutation::GearDelta>().given);
    }

    void TestCureState() {
        using mutation::MutId;
        mutation::FollowerState s;
        s.key = "Skyrim.esm:000001";
        for (auto id : { MutId::Limp, MutId::Haunted, MutId::BodyHeavy, MutId::AlcoholHabit, MutId::SkoomaHabit,
                 MutId::VampireReal, MutId::CursedTrophy, MutId::DwemerScrap, MutId::TrophyWeapon, MutId::SkillQuirkCombat }) {
            s.Add(id);
        }
        s.TakeUnappliedStats();
        s.bodyIntensity = 0.6f;
        s.withdrawalUntilDays = 5.0f;
        s.highUntilDays = 5.0f;
        s.pendingTalks.push_back({ mutation::TalkKind::Mutation, MutId::Limp, 0 });
        s.pendingTalks.push_back({ mutation::TalkKind::Marriage, MutId::None, 0 });
        CHECK(!s.HasTold(MutId::Limp) && s.HasTold(MutId::Haunted) && !s.HasTold(MutId::Insomnia));

        mutation::GearDelta scrap;
        scrap.localId = 0x139A0;
        mutation::GearDelta trophy;
        trophy.localId = 0x222;
        trophy.mutId = MutId::TrophyWeapon;
        s.gear = { scrap, trophy };  // the first is from an older save, without its mutation

        const auto cure = [&](MutId id) {
            mutation::CureEffects fx;
            CHECK(mutation::CureState(s, id, fx));
            CHECK(!s.Has(id));
            CHECK(s.needsApply);
            return fx;
        };
        auto fx = cure(MutId::Limp);
        CHECK(fx.undoStats.size() == 1 && fx.undoStats[0].actorValue == 30);
        CHECK(s.pendingTalks.size() == 1 && s.pendingTalks[0].kind == mutation::TalkKind::Marriage);
        CHECK(!mutation::CureState(s, MutId::Limp, fx));  // not twice
        CHECK(cure(MutId::Haunted).restoreOpacity);
        cure(MutId::BodyHeavy);
        CHECK(s.bodyIntensity == 0.0f);
        cure(MutId::SkoomaHabit);
        CHECK(s.highUntilDays == 0.0f && s.withdrawalUntilDays == 5.0f);  // still drinks
        cure(MutId::AlcoholHabit);
        CHECK(s.withdrawalUntilDays == 0.0f);
        CHECK(!mutation::CureState(s, MutId::CursedTrophy, fx) && s.Has(MutId::CursedTrophy));  // goes with its weapon
        cure(MutId::DwemerScrap);
        CHECK(s.gear.size() == 1);
        fx = cure(MutId::TrophyWeapon);
        CHECK(s.gear.empty());  // the sword is theirs to keep
        fx = cure(MutId::SkillQuirkCombat);
        CHECK(fx.undoStats.empty());
        CHECK(!mutation::CureState(s, MutId::VampireReal, fx) && s.Has(MutId::VampireReal));
    }

    bool Near(float a, float b, float within = 0.6f) { return std::abs(a - b) <= within; }

    // Back-to-back missions until they need leave.
    int MissionsToEmpty(float drain) {
        mission::Energy e;
        int n = 1;
        while (!mission::SpendEnergy(e, drain, 0.0f) && n < 100) {
            ++n;
        }
        return n;
    }

    void TestEnergy() {
        const mission::StaminaScoring s;
        const float novice = mission::MissionDrain(1, 3, 100.0f, s);
        const float mid = mission::MissionDrain(3, 3, 200.0f, s);
        const float veteran = mission::MissionDrain(5, 3, 300.0f, s);
        CHECK(Near(novice, 31.0f) && Near(mid, 34.0f) && Near(veteran, 35.0f));
        CHECK(MissionsToEmpty(novice) == 4 && MissionsToEmpty(mid) == 3 && MissionsToEmpty(veteran) == 3);
        CHECK(mission::MissionDrain(3, 5, 200.0f, s) > mid && mission::MissionDrain(3, 1, 200.0f, s) < mid);
        CHECK(Near(mission::EnduranceFactor(100.0f) / mission::EnduranceFactor(300.0f), 2.0f, 0.05f));
        CHECK(mission::EnduranceFactor(0.0f) == 1.6f && mission::EnduranceFactor(5000.0f) == 0.6f);

        mission::StaminaScoring off;
        off.drainScale = 0.0f;
        mission::Energy e;
        CHECK(mission::MissionDrain(5, 5, 100.0f, off) == 0.0f);
        e.value = 0.0f;
        CHECK(!mission::SpendEnergy(e, 0.0f, 1.0f));  // no drain never means leave
        e.value = 10.0f;
        const auto overdraft = mission::SpendEnergy(e, 45.0f, 1.0f);
        CHECK(overdraft && *overdraft == 35.0f && e.value == 0.0f);
        e.value = 45.0f;
        const auto exact = mission::SpendEnergy(e, 45.0f, 1.0f);
        CHECK(exact && *exact == 0.0f);

        // Working someone into the ground is never quicker than resting them for the same missions.
        for (int tier = 1; tier <= 5; ++tier) {
            for (float stamina : { 100.0f, 200.0f, 300.0f, 500.0f }) {
                const float drain = mission::MissionDrain(tier, 5, stamina, s);
                const float atHome = MissionsToEmpty(drain) * drain / s.regenPerDay;
                mission::Energy worn;
                std::optional<float> over;
                while (!(over = mission::SpendEnergy(worn, drain, 0.0f))) {
                }
                CHECK(mission::LeaveDays(*over, s) >= atHome - 0.01f);
            }
        }
        CHECK(mission::LeaveDays(0.0f, s) == 4.0f && mission::LeaveDays(1e6f, s) == 8.0f);

        // A mission that ended two days ago: they have rested since.
        e = {};
        e.updatedDays = 10.0f;
        CHECK(!mission::SpendEnergy(e, 60.0f, 11.0f) && e.value == 40.0f);
        mission::PassTime(e, 13.0f, true, s);
        CHECK(Near(e.value, 90.0f, 0.01f));
        mission::PassTime(e, 20.0f, true, s);
        CHECK(e.value == 100.0f && e.Forgettable());
        e.value = 50.0f;
        mission::PassTime(e, 25.0f, false, s);  // out with the player
        mission::PassTime(e, 26.0f, true, s);
        CHECK(Near(e.value, 75.0f, 0.01f));
        mission::PassTime(e, 20.0f, true, s);  // the clock went back
        CHECK(Near(e.value, 75.0f, 0.01f));

        e.value = 80.0f;
        mission::SpendEnergyRecalled(e, 40.0f, 0.5f, 30.0f);
        CHECK(e.value == 60.0f && e.updatedDays == 30.0f);
        e.value = 10.0f;
        mission::SpendEnergyRecalled(e, 40.0f, 1.0f, 30.0f);
        CHECK(e.value == 1.0f);
        e.value = 0.5f;
        mission::SpendEnergyRecalled(e, 40.0f, 1.0f, 30.0f);
        CHECK(e.value == 0.5f);  // recalling gives nothing back
        e.leaveUntil = 31.0f;
        CHECK(e.OnLeave(30.0f) && !e.OnLeave(31.0f) && !e.Forgettable());
    }

    void TestStrain() {
        mission::StaminaScoring s;
        CHECK(mission::Strain(100.0f, s) == 0.0f && mission::Strain(40.0f, s) == 0.0f);
        CHECK(Near(mission::Strain(39.9f, s), 0.5f, 0.01f) && mission::Strain(0.0f, s) == 1.0f);
        CHECK(mission::Strain(20.0f, s) == 0.75f);
        CHECK(mission::StrainInjury(1.0f, s) == 30.0f && mission::StrainChange(0.5f, s) == 15.0f);
        CHECK(mission::StrainInjury(0.0f, s) == 0.0f);
        s.tiredBelow = 0.0f;
        CHECK(mission::Strain(0.0f, s) == 0.0f);

        // Tiredness only ever adds unwelcome mutations, on a success too, and never vampires or werewolves.
        using mutation::MutId;
        CHECK(mutation::IsUnwelcomeMut(MutId::Limp) && mutation::IsUnwelcomeMut(MutId::PhobiaFire));
        CHECK(!mutation::IsUnwelcomeMut(MutId::VampireReal) && !mutation::IsUnwelcomeMut(MutId::SkillQuirkDig));
        mutation::RollContext ctx;
        ctx.tier = 5;
        ctx.success = true;
        ctx.offerTags = { "undead", "cave" };
        int rested = 0;
        int tired = 0;
        bool failureOnly = false;
        constexpr int kRolls = 8000;
        for (std::uint32_t seed = 1; seed <= kRolls; ++seed) {
            ctx.rngSeed = seed * 7919u;
            mutation::FollowerState a;
            ctx.tiredChance = 0.0f;
            const auto usual = mutation::RollForFollower(a, ctx).applied;
            mutation::FollowerState b;
            ctx.tiredChance = 0.3f;
            const auto worn = mutation::RollForFollower(b, ctx).applied;
            rested += !usual.empty();
            tired += !worn.empty();
            if (!usual.empty()) {
                CHECK(worn == usual);
            } else if (!worn.empty()) {
                CHECK(worn.size() == 1 && mutation::IsUnwelcomeMut(worn[0]));
                failureOnly |= worn[0] == MutId::PhobiaCaves;
            }
        }
        CHECK(failureOnly);
        CHECK(std::abs((tired - rested) / static_cast<double>(kRolls - rested) - 0.3) < 0.03);
        // Config's own chance has the last word.
        ctx.anyChanceOverride = 0.0f;
        ctx.tiredChance = 1.0f;
        mutation::FollowerState none;
        CHECK(mutation::RollForFollower(none, ctx).applied.empty());
    }

    void TestTripBonds() {
        using mutation::RelKind;
        mutation::Ledger L;
        auto& rivals = L.EnsureBond("a", "b");
        rivals.kind = RelKind::Rival;
        rivals.level = 1;
        rivals.affinity = -15.0f;
        auto bump = mutation::WarmBond(L, "a", "b", mission::kRestBond, true);
        CHECK(!bump.kindChanged && rivals.kind == RelKind::Rival && rivals.affinity == -5.0f);
        bump = mutation::WarmBond(L, "b", "a", mission::kRestBond, true);
        CHECK(bump.kindChanged && rivals.kind == RelKind::Friend && rivals.affinity == 5.0f);
        bump = mutation::WarmBond(L, "a", "c", mission::kRestBond, true);
        CHECK(bump.kind == RelKind::Friend && L.FindBond("a", "c")->affinity == mission::kRestBond);

        bump = mutation::SparkRomance(L, "a", "c");
        CHECK(bump.kindChanged && bump.kind == RelKind::Lover && bump.level == 2 && mutation::InRomance(L.FindBond("c", "a")));
        CHECK(!mutation::SparkRomance(L, "a", "c").kindChanged);
        CHECK(mutation::SparkRomance(L, "a", "a").kind == RelKind::None);

        // Close friends stay friends until the romance roll comes up.
        mutation::Ledger P;
        const auto outing = [&](const char* a, const char* b, bool romance) {
            return mutation::BumpBond(P, a, b, 6.0f, romance, false).kind;
        };
        for (int i = 0; i < 12; ++i) {
            CHECK(outing("x", "y", false) == RelKind::Friend);
            CHECK(outing("x", "z", false) == RelKind::Friend);
            CHECK(outing("y", "z", false) == RelKind::Friend);
        }
        const std::vector<std::string> team{ "x", "y", "z" };
        CHECK(!mutation::HasThirdWheel(P, team));
        CHECK(outing("x", "y", true) == RelKind::Lover);
        CHECK(mutation::HasThirdWheel(P, team) && !mutation::HasThirdWheel(P, { "x", "y" }));
        // Having a partner doesn't stop anyone finding another, or marrying both.
        CHECK(outing("x", "z", true) == RelKind::Lover && !mutation::HasThirdWheel(P, team));
        for (int i = 0; i < 6; ++i) {
            outing("x", "y", false);
            outing("x", "z", false);
        }
        CHECK(P.FindBond("x", "y")->kind == RelKind::Married && P.FindBond("x", "z")->kind == RelKind::Married);
        CHECK(outing("y", "z", true) == RelKind::Lover && !mutation::HasThirdWheel(P, team));
    }

    void TestBoon() {
        mission::StaminaScoring s;
        CHECK(mission::TripBoon(3, s) == 30.0f && mission::TripBoon(4, s) == 40.0f && mission::TripBoon(5, s) == 50.0f);
        CHECK(mission::WithBoon(34.0f, 50.0f) == 17.0f && mission::WithBoon(34.0f, 0.0f) == 34.0f);

        mission::Energy e;
        CHECK(e.Boon() == 0.0f);
        e.value = 12.0f;
        mission::Refresh(e, 5, 7.0f, s);
        CHECK(e.value == 100.0f && e.updatedDays == 7.0f && e.Boon() == 50.0f && e.boonMissions == 3);
        CHECK(!e.Forgettable());  // full energy, but the boon has to last
        mission::UseBoon(e);
        mission::UseBoon(e);
        CHECK(e.Boon() == 50.0f && e.boonMissions == 1);
        mission::Refresh(e, 3, 8.0f, s);  // a lesser trip: not 80%, not down to 30%
        CHECK(e.Boon() == 50.0f && e.boonMissions == 3);
        for (int i = 0; i < 3; ++i) {
            mission::UseBoon(e);
        }
        CHECK(e.Boon() == 0.0f && e.Forgettable());
        mission::UseBoon(e);
        CHECK(e.boonMissions == 0);
        mission::Refresh(e, 3, 9.0f, s);  // a used up one doesn't count
        CHECK(e.Boon() == 30.0f);

        // Three back from one trip and sent out together: one boon a mission, so nine missions in all.
        mission::Energy a;
        mission::Energy b;
        mission::Energy c;
        mission::Refresh(a, 4, 9.0f, s);
        mission::Refresh(b, 4, 9.0f, s);
        mission::Refresh(c, 4, 9.0f, s);
        std::vector<mission::Energy*> team{ &a, nullptr, &b, &c };
        int missions = 0;
        while (auto* giver = mission::BoonGiver(team)) {
            mission::UseBoon(*giver);
            if (++missions > 20) {
                break;
            }
        }
        CHECK(missions == 9);
        mission::Refresh(a, 3, 9.0f, s);
        mission::Refresh(b, 5, 9.0f, s);
        CHECK(mission::BoonGiver(team) == &b);

        s.boonMissions = 0.0f;
        e = {};
        mission::Refresh(e, 5, 9.0f, s);
        CHECK(e.Boon() == 0.0f && e.Forgettable());
        s.boonMissions = 3.0f;
        s.boonPercent = { 0.0f, 0.0f, 250.0f };
        mission::Refresh(e, 3, 9.0f, s);
        CHECK(e.Forgettable());
        CHECK(mission::TripBoon(5, s) == 100.0f && mission::WithBoon(34.0f, 100.0f) == 0.0f);
    }

    void TestInns() {
        std::set<std::string> ids;
        std::set<std::uint32_t> markers;
        for (const auto& inn : mission::kInns) {
            ids.insert(inn.id);
            markers.insert(inn.marker);
            CHECK(mission::FindInn(inn.id) == &inn);
        }
        CHECK(ids.size() == mission::kInns.size() && markers.size() == mission::kInns.size());
        CHECK(!mission::FindInn("") && !mission::FindInn("home"));

        std::mt19937 rng(7);
        std::map<std::string, int> guests;
        std::size_t placed = 0;
        while (const auto* inn = mission::PickInn(guests, {}, "windpeak", rng)) {
            CHECK(std::string(inn->id) != "windpeak");
            CHECK(++guests[inn->id] <= mission::kMaxGuestsPerInn);
            if (++placed > 100) {
                break;
            }
        }
        CHECK(placed == (mission::kInns.size() - 1) * mission::kMaxGuestsPerInn);

        const auto pick = [&](const std::map<std::string, int>& taken, const std::map<std::string, int>& company,
                              const char* avoid = "") {
            const auto* inn = mission::PickInn(taken, company, avoid, rng);
            return std::string(inn ? inn->id : "");
        };
        for (int i = 0; i < 50; ++i) {
            // Friends share, up to three; a partner beats friends.
            CHECK(pick({ { "vilemyr", 1 } }, { { "vilemyr", 1 } }) == "vilemyr");
            CHECK(pick({ { "vilemyr", 2 } }, { { "vilemyr", 1 } }) == "vilemyr");
            CHECK(pick({ { "vilemyr", 3 } }, { { "vilemyr", 1 } }) != "vilemyr");
            CHECK(pick({ { "vilemyr", 2 }, { "moorside", 1 } }, { { "vilemyr", 2 }, { "moorside", 10 } }) == "moorside");
            // Never in front of the player, and strangers keep to themselves while they can.
            CHECK(pick({ { "vilemyr", 1 } }, { { "vilemyr", 1 } }, "vilemyr") != "vilemyr");
            CHECK(pick({ { "vilemyr", 1 } }, { { "vilemyr", 0 } }) != "vilemyr");
        }

        mutation::BondEdge bond;
        const auto company = [&](mutation::RelKind kind) {
            bond.kind = kind;
            return mutation::LeaveCompany(&bond);
        };
        const int friends = company(mutation::RelKind::Friend);
        CHECK(friends > 0 && company(mutation::RelKind::Lover) > friends * mission::kMaxGuestsPerInn);
        CHECK(company(mutation::RelKind::Married) == company(mutation::RelKind::Lover));
        CHECK(company(mutation::RelKind::Rival) == 0 && company(mutation::RelKind::None) == 0);
        CHECK(mutation::LeaveCompany(nullptr) == 0);
    }

    void TestRestTrips() {
        const std::string assets = NFFA_ASSETS_DIR;
        std::ifstream promptFile(assets + "PROMPTS.md", std::ios::binary);
        const std::string prompts((std::istreambuf_iterator<char>(promptFile)), {});
        CHECK(std::ifstream(assets + "icon-rest.jpg").good());
        std::set<std::string> ids;
        for (const auto& t : mission::RestTrips()) {
            ids.insert(t.id);
            const auto o = mission::RestOffer(t);
            CHECK(o.id == std::string("rest-") + t.id && o.restId == t.id && o.requirement == 0.0f);
            CHECK(o.demands.empty() && o.rewardTypes.empty());
            CHECK(std::ifstream(assets + o.id + ".jpg").good());
            CHECK(prompts.find("### " + o.id + ".jpg") != std::string::npos);
            CHECK(o.baseGold >= 1500 && o.baseGold <= 4000 && o.durationHours >= 24.0f);
            for (const char* c = t.title; *c; ++c) {
                CHECK(static_cast<unsigned char>(*c) < 0x80);
            }
        }
        CHECK(ids.size() == mission::RestTrips().size());

        for (const auto& t : mission::RestTrips()) {
            for (const auto* story : t.stories) {
                const std::string text = story ? story : "";
                CHECK(text.size() > 20);
                const auto brace = text.find('{');
                CHECK(brace == std::string::npos || text.compare(brace, 6, "{name}") == 0);
                CHECK(brace == std::string::npos || text.find('{', brace + 1) == std::string::npos);
                for (unsigned char ch : text) {
                    CHECK(ch < 0x80);
                }
            }
            std::set<std::string> told;
            for (std::uint32_t seed = 0; seed < 200; ++seed) {
                const auto story = mission::RestStory(t, { "Lydia" }, seed);
                CHECK(story.find('{') == std::string::npos);
                told.insert(story);
            }
            CHECK(told.size() == t.stories.size());
            CHECK(!mission::RestStory(t, {}, 1).empty());
        }
        CHECK(mission::FindRestTrip(mission::kSparkTrip));

        // Sleeping a day is six refreshes, not one.
        CHECK(mission::RefreshesDue(10.0f, 0.0f) == 1 && mission::RefreshesDue(10.0f, 10.0f) == 1);
        CHECK(mission::RefreshesDue(10.01f, 10.0f) == 1 && mission::RefreshesDue(10.9f, 10.0f) == 6);
        CHECK(mission::RefreshesDue(9000.0f, 1.0f) <= 1001);
        int slept = 0;
        for (std::uint32_t seed = 1; seed <= 6000; ++seed) {
            slept += mission::RollRestTrip(seed, {}, 6) != nullptr;
            CHECK(mission::RollRestTrip(seed, {}, 1, mission::kRestDrySpell));  // certain after a dry spell
        }
        CHECK(std::abs(slept / 6000.0 - 0.665) < 0.03);

        int up = 0;
        std::set<std::string> seen;
        constexpr int kRolls = 12000;
        for (std::uint32_t seed = 1; seed <= kRolls; ++seed) {
            const auto* t = mission::RollRestTrip(seed, {});
            CHECK(t == mission::RollRestTrip(seed, {}));
            if (t) {
                ++up;
                seen.insert(t->id);
                const auto* other = mission::RollRestTrip(seed, { t->id });
                CHECK(other && other != t);  // never one that is already under way
            }
        }
        CHECK(std::abs(up / static_cast<double>(kRolls) - 1.0 / 6.0) < 0.02);
        CHECK(seen.size() == mission::RestTrips().size());
    }

    void TestRecipePick() {
        using mutation::MutId;
        std::vector<mutation::CureDef> cures(4);
        cures[0].removes = { MutId::Limp };  // a vanilla item: no recipe
        cures[1].recipeSlot = 2;
        cures[1].removes = { MutId::Limp };
        cures[2].recipeSlot = 5;
        cures[2].removes = { MutId::Haunted };
        cures[3].recipeSlot = 7;
        cures[3].removes = { MutId::BodyHeavy };
        for (std::uint32_t seed = 0; seed < 50; ++seed) {
            CHECK(mission::PickRecipe(cures, {}, { MutId::Haunted }, seed) == 5);
            CHECK(mission::PickRecipe(cures, { 5 }, { MutId::Haunted }, seed) != 5);
            auto gifts = cures;
            gifts[1].removes = { MutId::LuckyCharm, MutId::SkillQuirkDig };
            // A gift they told you about comes after anything unwelcome, told or not.
            CHECK(mission::PickRecipe(gifts, {}, { MutId::LuckyCharm }, seed) != 2);
            CHECK(mission::PickRecipe(gifts, { 5, 7 }, {}, seed) == 2);
            std::vector<int> known;
            for (int slot; (slot = mission::PickRecipe(cures, known, {}, seed + static_cast<std::uint32_t>(known.size()))) >= 0;) {
                CHECK(std::ranges::find(known, slot) == known.end());
                known.push_back(slot);
            }
            CHECK(known.size() == 3);
        }
    }

    void TestCureLoader() {
        using mutation::MutId;
        std::vector<std::string> warnings;
        const auto cures = mutation::ParseCures(R"({"cures":[
            {"name":"Sap","form":"0xABC","removes":["Insomnia"]},
            {"name":"Modded","plugin":"Other.esp","form":"0xABC","removes":["Limp"]},
            {"name":"No form","removes":["Limp"]},
            {"name":"Bad form","form":"xyz","removes":["Limp"]},
            {"name":"Nothing","form":"0x2"},
            {"name":"Typo","form":"0x3","removes":["Limpp"]},
            {"name":"Partly","form":"0x4","removes":["Limpp","Limp","VampireReal"]},
            {"name":"Never","form":"0x5","removes":["WereReal"]},
            {"name":"Again","plugin":"skyrim.ESM","form":"0xABC","removes":["Limp"]},
            "text",
            {"name":"Bad slot","removes":["Limp"],"recipe":{"slot":16}},
            {"name":"No slot","removes":["Limp"],"recipe":{}},
            {"name":"Bad recipe","removes":["Limp"],"recipe":5},
            {"name":"Stew","removes":["Limp"],"recipe":{"slot":3}},
            {"name":"Same slot","removes":["Limp"],"recipe":{"slot":3}}
        ]})", warnings);
        CHECK(cures && cures->size() == 4);
        if (cures && cures->size() == 4) {
            CHECK((*cures)[0].plugin == "Skyrim.esm" && (*cures)[0].localId == 0xABC && (*cures)[0].recipeSlot == -1);
            CHECK((*cures)[1].plugin == "Other.esp");
            CHECK((*cures)[2].removes == std::vector{ MutId::Limp });
            CHECK((*cures)[3].recipeSlot == 3 && (*cures)[3].localId == mutation::CureItemId(3));
        }
        CHECK(warnings.size() >= 11);

        CHECK(!mutation::ParseCures(R"({"mutations":[]})", warnings));  // no list: use the built-in one
        CHECK(!mutation::ParseCures("not json", warnings));
        CHECK(!mutation::ParseCures(R"({"cures":5})", warnings));
        const auto none = mutation::ParseCures(R"({"cures":[]})", warnings);
        CHECK(none && none->empty());

        mutation::LoadCures(R"({"mutations":[]})");
        CHECK(!mutation::CureCatalog().empty());
        mutation::LoadCures(R"({"cures":[]})");
        CHECK(mutation::CureCatalog().empty());
    }

    void TestShippedCures() {
        using mutation::MutId;
        std::ifstream in(NFFA_MUTATIONS_FILE, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), {});
        std::vector<std::string> warnings;
        const auto cures = mutation::ParseCures(text, warnings);
        for (const auto& w : warnings) {
            std::printf("mutations.json: %s\n", w.c_str());
        }
        CHECK(cures && warnings.empty());
        if (!cures) {
            return;
        }
        std::set<int> slots;
        for (const auto& c : *cures) {
            CHECK(!c.name.empty());
            CHECK(c.recipeSlot < 0 || slots.insert(c.recipeSlot).second);
        }
        CHECK(slots.size() == 9);
        for (int i = 1; i < 256; ++i) {
            const auto id = static_cast<MutId>(i);
            const std::string name = mutation::MutIdName(id);
            if (mutation::MutIdFromName(name) != id) {
                continue;  // not a mutation
            }
            const bool curable = std::ranges::any_of(*cures,
                [&](const mutation::CureDef& c) { return std::ranges::contains(c.removes, id); });
            if (curable != mutation::IsCurableMut(id)) {
                std::printf("cure for %s: %s\n", name.c_str(), curable ? "listed" : "missing");
            }
            CHECK(curable == mutation::IsCurableMut(id));
        }
        mutation::LoadCures(text);
        CHECK(mutation::FindCure("skyrim.esm", cures->front().localId, cures->front().removes.front()));
        CHECK(!mutation::FindCure("Skyrim.esm", cures->front().localId, MutId::VampireReal));
    }
}

int RunRestTests() {
    TestStatsOnce();
    TestLostStats();
    TestCureState();
    TestCursedWeapons();
    TestEnergy();
    TestStrain();
    TestTripBonds();
    TestBoon();
    TestInns();
    TestRestTrips();
    TestRecipePick();
    TestCureLoader();
    TestShippedCures();
    return failures;
}
