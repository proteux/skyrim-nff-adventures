// Mutation packs: loading, rolling, wearing off, saves. Run from main.cpp.
#include "mutation/Catalog.h"
#include "mutation/CatalogRow.h"
#include "mutation/Lifecycle.h"
#include "mutation/Packs.h"
#include "mutation/Roll.h"
#include "mutation/ScoreMods.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace nffa::mutation;
using nffa::mission::Family;
using nffa::model::FormRef;
using nlohmann::json;

namespace {
    int failures = 0;

#define CHECK(...) \
    do { \
        if (!(__VA_ARGS__)) { \
            ++failures; \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
        } \
    } while (0)

    bool Near(float a, float b) { return std::abs(a - b) < 1e-4f; }

    std::string ReadAll(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    const std::filesystem::path kRoot = NFFA_SOURCE_DIR;

    MutId Id(const char* name) { return MutIdFromName(name); }

    // Loads packs from json text; returns what came of the first.
    PackInfo Load(std::initializer_list<const char*> texts, const PackEnv& env = {}) {
        std::vector<PackFile> files;
        for (const auto* t : texts) {
            files.push_back({ "file" + std::to_string(files.size()) + ".json", t });
        }
        LoadPacks(files, env);
        const auto packs = LoadedPacks();
        return packs.empty() ? PackInfo{} : packs.front();
    }

    bool Warned(const PackInfo& info, std::string_view text) {
        return std::ranges::any_of(info.warnings, [&](const auto& w) { return w.find(text) != std::string::npos; });
    }

    void PrintWarnings(const PackInfo& info) {
        for (const auto& w : info.warnings) {
            std::printf("  warning: %s\n", w.c_str());
        }
    }

    float Mult(MutId id, Family family, std::vector<std::string> tags = {}) {
        FollowerState s;
        s.muts = { id };
        return MemberPowerFactor(MemberScoreMod(&s, family, tags, 0.0f));
    }

    std::vector<std::string> GuidePacks() {
        std::vector<std::string> out;
        const auto text = ReadAll(kRoot / "doc/MUTATION-PACKS.md");
        const std::string open = "```json";
        for (std::size_t at = 0; (at = text.find(open, at)) != std::string::npos;) {
            at += open.size();
            const auto block = text.substr(at, text.find("```", at) - at);
            if (block.find("\"schema\"") != std::string::npos) {
                out.push_back(block);
            }
        }
        return out;
    }

    void TestBuiltins() {
        LoadEmbeddedMutationCatalog();
        // Fixed samples from when these were C++ switches.
        CHECK(Near(Mult(MutId::ScarFace, Family::Dig), 0.98f));
        CHECK(Near(Mult(MutId::MissingEye, Family::Stealth), 1.06f) && Near(Mult(MutId::MissingEye, Family::Social), 0.94f));
        CHECK(Near(Mult(MutId::HagravenBargain, Family::Arcane), 1.15f) &&
              Near(Mult(MutId::HagravenBargain, Family::Social), 0.765f));
        CHECK(Near(Mult(MutId::WereReal, Family::Combat, { "wilderness" }), 1.188f));
        CHECK(Near(Mult(MutId::WereCosmetic, Family::Combat), 1.1f));
        CHECK(Near(Mult(MutId::VampireReal, Family::Dig, { "undead", "nightlife" }), 1.08f));
        CHECK(Near(Mult(MutId::PhobiaFire, Family::Combat, { "fire" }), 0.55f) &&
              Near(Mult(MutId::PhobiaFire, Family::Combat), 1.0f));
        CHECK(Conflicts(MutId::FelTouched, MutId::VampireCosmetic) && Conflicts(MutId::WereCosmetic, MutId::PaleEyes));
        CHECK(!Conflicts(MutId::WereReal, MutId::WereCosmetic) && !Conflicts(MutId::PhobiaFire, MutId::PhobiaCaves));

        // A file from before effects were data: they come from the embedded copy, and a row it lacks never rolls.
        std::string err;
        CHECK(LoadMutationCatalogJson(R"({"version":1,"mutations":[
            {"id":"Limp","weight":2,"reveal":["a","b"]}, {"id":"NotAThing"}, {"id":"ScarFace","reveal":["a","b"],"power":[]}]})",
            &err));
        CHECK(Near(Mult(MutId::Limp, Family::Combat), 0.92f));
        CHECK(FindMutDef(MutId::Limp) && FindMutDef(MutId::Limp)->stats.size() == 1);
        CHECK(Near(Mult(MutId::ScarFace, Family::Combat), 1.0f));  // the player emptied it
        CHECK(Near(Mult(MutId::MissingEye, Family::Stealth), 1.06f));
        RollContext all;
        all.tier = 5;
        CHECK(BuildWeights(all).size() == 2);
        CHECK(!LoadMutationCatalogJson(R"({"mutations":[{"id":"Nope"}]})"));
        LoadEmbeddedMutationCatalog();
    }

    void TestLoading() {
        const auto info = Load({ R"({ // comments are fine
            "schema": 1, "id": "p", "name": "Pack", "mutations": [
              { "id": "A", "label": "Aye", "weight": 99, "reveal": ["one", "two", "three"], "power": [
                  { "tags": ["frost"], "mult": 1.1 }, { "family": "Social", "mult": 0.1 }, { "tags": ["frots"], "mult": 1.2 } ],
                "stats": { "Sneak": -5, "Sneek": 1 }, "wieght": 2, "exclusive": ["mine", "skin"], "conflicts": ["B", "Limp"],
                "abilities": ["X.esp|0x800", "nonsense"], "morphs": { "Skinny": 9 }, "opacity": 0.1,
                "items": [{ "form": "Skyrim.esm|139B1", "count": 2 }], "skillXp": { "family": "Arcane", "points": 2 } },
              { "id": "B", "talk": false }, { "id": "B" }, { "id": "bad id" }, 7,
              { "id": "C", "talk": false, "becomes": { "id": "Limp", "afterDays": 1 } } ],
            "extend": [ { "id": "ScarFace", "weight": 5, "reveal": ["extra"], "power": [] }, { "id": "Nope" },
                        { "id": "p:A" } ] })",
            "{ broken", R"({ "schema": 1, "id": "P" })", R"({ "schema": 2, "id": "later" })", R"({ "id": "no spaces" })" });
        CHECK(info.error.empty() && info.mutations == 3);
        for (const auto* text : { "weight: 99", "power.mult: 0.1", "\"frost\"", "\"Sneak\"", "\"weight\"", "nonsense",
                 "morphs.Skinny", "opacity", "B: is in the file twice", "mutation 4", "mutation 5", "C: becomes",
                 "extend ScarFace: unknown field \"power\"", "extend Nope", "extend p:A" }) {
            if (!Warned(info, text)) {
                ++failures;
                std::printf("FAIL no warning about %s\n", text);
                PrintWarnings(info);
            }
        }
        const auto packs = LoadedPacks();
        CHECK(packs.size() == 5);
        CHECK(packs[1].error.starts_with("Not valid JSON: parse error at line"));
        CHECK(!packs[2].error.empty() && !packs[3].error.empty() && !packs[4].error.empty());

        const auto* a = FindMutDef(Id("p:A"));
        CHECK(a && a->label == "Aye" && a->weight == 10.0f && a->power.size() == 2 && a->power[1].mult == 0.5f);
        CHECK(a && a->abilities.size() == 1 && a->abilities[0].localId == 0x800 && a->items[0].form.localId == 0x139B1);
        CHECK(a && a->exclusive == std::vector<std::string>{ "p:mine", "skin" } && a->group == "Pack");
        CHECK(Conflicts(Id("p:A"), Id("p:B")) && Conflicts(MutId::Limp, Id("p:A")) && Conflicts(MutId::FelTouched, Id("p:A")));
        const auto* scar = FindMutDef(MutId::ScarFace);
        CHECK(scar && scar->weight == 5.0f && scar->reveal.size() == 3 && scar->power.size() == 1);
        CHECK(MutLabel(Id("p:A")) == "Aye" && RevealDialogue(Id("p:A"), 5) == "three");

        // Loading again starts from the built-ins: nothing piles up, and old pointers stay good.
        Load({});
        CHECK(FindMutDef(Id("p:A")) == nullptr && FindMutDef(MutId::ScarFace)->reveal.size() == 2);
        CHECK(a && a->label == "Aye");
        CHECK(AddonsJson().empty());

        // Private groups with the same name don't meet.
        Load({ R"({"schema":1,"id":"x","mutations":[{"id":"A","talk":false,"exclusive":["g"]}]})",
            R"({"schema":1,"id":"y","mutations":[{"id":"A","talk":false,"exclusive":["g"]}]})" });
        CHECK(!Conflicts(Id("x:A"), Id("y:A")));

        FormRef ref;
        CHECK(ParseFormRef("A.esl|FE012ABC", ref) && ref.localId == 0xABC);
        CHECK(!ParseFormRef("A.esp", ref) && !ParseFormRef("A.txt|1", ref) && !ParseFormRef("A.esp|0", ref) &&
              !ParseFormRef("A.esp|xyz", ref));
    }

    void TestDependencies() {
        PackEnv env;
        std::set<std::string> plugins{ "Have.esp" };
        env.pluginLoaded = [&](const std::string& p) { return plugins.contains(p); };
        env.textureExists = [](const std::string&) { return false; };
        env.formExists = [](const FormRef& f) { return f.localId != 0x999; };
        constexpr const char* kPack = R"({"schema":1,"id":"d","uses":[
              {"plugin":"have.esp","label":"Have it","note":"Nice"}, {"texture":"a/b.dds"}],
            "mutations":[
              {"id":"Off","label":"Offline","talk":false,"requires":["Miss.esp"],"abilities":["Miss.esp|0x1","Skyrim.esm|0x2"]},
              {"id":"On","talk":false,"endsOnEffect":["Have.esp|0x999","Other.esp|0x1"]}]})";
        const auto info = Load({ kPack }, env);
        CHECK(info.mutations == 1 && info.offMutations == std::vector<std::string>{ "Offline" });
        CHECK(FindMutDef(Id("d:On")) && !FindMutDef(Id("d:Off")) && Id("d:Off") != MutId::None);
        CHECK(Warned(info, "no record 0x999") && info.warnings.size() == 1);
        CHECK(info.dependencies.size() == 4);
        const auto rows = AddonsJson()[0]["rows"];
        const auto row = [&](const char* id) {
            const auto it = std::ranges::find_if(rows, [&](const auto& r) { return r["id"] == id; });
            return it == rows.end() ? json::object() : *it;
        };
        CHECK(row("Miss.esp")["role"] == "required" && row("Miss.esp")["ok"] == false &&
              row("Miss.esp")["note"] == "Off without it: Offline");
        CHECK(row("have.esp")["label"] == "Have it" && row("have.esp")["role"] == "optional");
        CHECK(row("Other.esp")["ok"] == false && row("a/b.dds")["kind"] == "texture");
        CHECK(AddonsJson()[0]["attention"] == true);

        const auto whole = Load({ R"({"schema":1,"id":"d","requires":["Miss.esp"],"mutations":[{"id":"On","talk":false}],
            "extend":[{"id":"Limp","weight":9}]})" }, env);
        CHECK(whole.mutations == 0 && FindMutDef(MutId::Limp)->weight != 9.0f);
        plugins.insert("Miss.esp");
        CHECK(Load({ kPack }, env).mutations == 2 && AddonsJson()[0]["attention"] == false);
    }

    void TestShippedText() {
        // The guide's packs and the sample load cleanly, so neither drifts from the loader.
        const auto guide = GuidePacks();
        CHECK(guide.size() == 2);
        for (const auto& text : guide) {
            const auto info = Load({ text.c_str() });
            CHECK(info.error.empty() && info.warnings.empty() && info.mutations > 0);
            PrintWarnings(info);
        }
        const auto schema = json::parse(ReadAll(kRoot / "data/SKSE/Plugins/NFFAdventures/mutations/mutation-pack.schema.json"));
        const auto same = [](const json& properties, std::span<const std::string_view> fields) {
            std::set<std::string> a, b(fields.begin(), fields.end());
            for (const auto& [name, _] : properties.items()) {
                if (name != "$schema") {
                    a.insert(name);
                }
            }
            return a == b;
        };
        const auto& root = schema["properties"];
        const auto& row = root["mutations"]["items"]["properties"];
        CHECK(same(root, PackFields()));
        CHECK(same(row, MutationFields()));
        CHECK(same(root["extend"]["items"]["properties"], ExtendFields()));
        CHECK(same(row["stats"]["properties"], StatNames()));
    }

    void TestWho() {
        FollowerFacts orc{ .race = "OrcRace", .female = true };
        orc.inFaction = [](const FormRef& f) { return f.localId == 5; };
        FollowerState s;
        s.muts = { MutId::VampireCosmetic };
        const auto matches = [&](const char* who, const FollowerFacts* facts) {
            const auto info = Load({ (std::string(R"({"schema":1,"id":"w","mutations":[{"id":"A","talk":false,"who":)") + who +
                                      "}]}").c_str() });
            CHECK(info.warnings.empty());
            PrintWarnings(info);
            return WhoMatches(FindMutDef(Id("w:A"))->who, facts, s);
        };
        CHECK(matches(R"({"race":["NordRace","orcrace"],"sex":"female"})", &orc));
        CHECK(!matches(R"({"race":["OrcRace"],"sex":"male"})", &orc));
        CHECK(!matches(R"({"race":"OrcRace"})", nullptr));
        CHECK(matches(R"({"mutation":["VampireReal"]})", nullptr));
        CHECK(!matches(R"({"not":{"race":["NordRace"],"mutation":["VampireReal"]}})", &orc));
        CHECK(matches(R"({"not":{"race":["NordRace"]}})", &orc));
        CHECK(matches(R"({"faction":["A.esp|5"]})", &orc) && !matches(R"({"faction":["A.esp|6"]})", &orc));
        CHECK(!matches(R"({"spell":["A.esp|5"]})", &orc));
        CHECK(matches(R"({"not":{"keyword":["Whatever"]}})", &orc));
    }

    void TestSample() {
        const auto text = ReadAll(kRoot / "tests/fixtures/blood-and-dirt.json");
        const auto info = Load({ text.c_str() });
        CHECK(info.error.empty() && info.warnings.empty() && info.mutations == 3);
        PrintWarnings(info);
        const auto grimy = Id("bloodanddirt:Grimy"), filthy = Id("bloodanddirt:Filthy"), blood = Id("bloodanddirt:Bloodsoaked");
        CHECK(FindMutDef(MutId::ScarClaw)->reveal.size() == 3);

        FollowerFacts nord{ .race = "NordRace" }, argonian{ .race = "ArgonianRace" }, orc{ .race = "OrcRace" };
        RollContext ctx;
        ctx.tier = 3;
        ctx.anyChanceOverride = 0.0001f;  // the pool stays out of it
        int gotGrimy = 0, gotFilthy = 0, gotBlood = 0;
        for (std::uint32_t seed = 1; seed <= 4000; ++seed) {
            FollowerState s;
            ctx.rngSeed = seed;
            ctx.facts = &nord;
            const auto roll = RollForFollower(s, ctx);
            gotGrimy += s.Has(grimy);
            gotFilthy += s.Has(filthy);
            gotBlood += s.Has(blood);
            CHECK(s.muts.size() <= 1);
            CHECK(!s.Has(grimy) || (s.pendingTalks.empty() && roll.reportFragment.empty()));
            CHECK(!s.Has(blood) || (s.pendingTalks.size() == 1 && s.pendingTalks[0].variant < 2 && !roll.reportFragment.empty()));
            FollowerState scaly;
            ctx.facts = &argonian;
            RollForFollower(scaly, ctx);
            CHECK(!scaly.Has(grimy));
        }
        // 50% to fail, and Bloodsoaked goes first half the time (12% x 2.5 in combat).
        CHECK(gotGrimy > 1500 && gotGrimy < 2000 && gotFilthy == 0 && gotBlood > 750 && gotBlood < 1200);

        // Dirt on dirt: filthy, one talk. Blood over it: the filth and its talk go.
        std::mt19937 rng(7);
        FollowerState s;
        const GainContext gain{ .facts = &orc, .nowGameDays = 10.0f };
        CHECK(Gain(s, grimy, rng, gain).kind == GainResult::Kind::Gained && s.clocks.size() == 1);
        const auto again = Gain(s, grimy, rng, gain);
        CHECK(again.kind == GainResult::Kind::Became && again.id == filthy && s.muts == std::vector{ filthy });
        CHECK(s.pendingTalks.size() == 1 && s.clocks.size() == 1 && s.clocks[0].endsAt == 13.0f);
        CHECK(!WhyNot(s, grimy, &orc).empty());
        CHECK(Gain(s, blood, rng, gain).kind == GainResult::Kind::Gained && s.muts == std::vector{ blood });
        CHECK(s.pendingTalks.size() == 1 && RevealTextFor(s.pendingTalks[0]).starts_with("Malacath"));
        CHECK(StatChanges(s) == (std::vector<std::pair<std::string, float>>{ { "Sneak", -5.0f } }));
        CHECK(WantedSpells(s).size() == 1);
        s.statsApplied = WantedStats(s);
        CHECK(StatChanges(s).empty());
        FollowerState brave;
        brave.muts = { MutId::PhobiaUndead };
        CHECK(WhyNot(brave, blood, &orc).find("rules it out") != std::string::npos);

        // Washing, then wearing off.
        LifecycleContext tick{ .facts = &orc, .nowGameDays = 10.5f };
        CHECK(HasLifecycle(s) && !TickLifecycle(s, rng, tick));
        tick.effectActive = [](const FormRef& f) { return f.localId == 0x2F; };
        CHECK(!TickLifecycle(s, rng, tick));  // only through the script
        tick.nowGameDays = 12.0f;
        CHECK(TickLifecycle(s, rng, tick) && s.muts.empty() && s.pendingTalks.empty() && s.clocks.empty());
        CHECK(StatChanges(s) == (std::vector<std::pair<std::string, float>>{ { "Sneak", 5.0f } }));
        CHECK(Gain(s, grimy, rng, gain).changed() && TickLifecycle(s, rng, tick) && s.muts.empty());

        // Player overrides are percentages here: 0 stops it, 100 always lands it, but "who" still counts.
        ctx.facts = &nord;
        ctx.anyChanceOverride = 1.0f;
        ctx.weightOverrides = { { grimy, 0.0f }, { blood, 0.0f } };
        for (const auto& def : MutationCatalog()) {
            if (!def.ownRoll) {
                ctx.weightOverrides[def.id] = 0.0f;
            }
        }
        FollowerState none, solo, scaly;
        RollForFollower(none, ctx);
        ctx.weightOverrides[grimy] = 100.0f;
        RollForFollower(solo, ctx);
        ctx.facts = &argonian;
        RollForFollower(scaly, ctx);
        CHECK(none.muts.empty() && solo.muts == std::vector{ grimy } && scaly.muts.empty());
        ctx.facts = &nord;
        ctx.anyChanceOverride = 0.0f;
        FollowerState off;
        RollForFollower(off, ctx);
        CHECK(off.muts.empty());
    }

    void TestStages() {
        const auto guide = GuidePacks();
        Load({ guide.back().c_str() });
        const auto chills = Id("marshfever:Chills"), fever = Id("marshfever:Fever"), hardened = Id("marshfever:Hardened");
        FollowerFacts nord{ .race = "NordRace" };
        std::mt19937 rng(3);
        FollowerState s;
        CHECK(Gain(s, chills, rng, GainContext{ .facts = &nord, .nowGameDays = 1.0f }).changed());
        LifecycleContext tick{ .facts = &nord, .nowGameDays = 3.9f };
        CHECK(!TickLifecycle(s, rng, tick));
        tick.nowGameDays = 40.0f;  // a long wait still takes one stage at a time
        CHECK(TickLifecycle(s, rng, tick) && s.muts == std::vector{ fever } && !TickLifecycle(s, rng, tick));
        tick.nowGameDays = 45.0f;
        CHECK(TickLifecycle(s, rng, tick) && s.muts == std::vector{ hardened } && !HasLifecycle(s));
        CHECK(!WhyNot(s, chills, &nord).empty());
        CHECK(s.pendingTalks.size() == 1);

        // Blocked: stays, tries again a day later. A tie with wearing off goes to the next stage. Loops are fine.
        Load({ R"({"schema":1,"id":"l","mutations":[
            {"id":"A","talk":false,"lastsDays":2,"becomes":{"id":"B","afterDays":2}},
            {"id":"B","talk":false,"weight":0,"conflicts":["Limp"],"becomes":{"id":"A","afterDays":2}},
            {"id":"Late","talk":false,"becomes":{"id":"B","afterDays":2}}]})" });
        const auto a = Id("l:A"), b = Id("l:B"), late = Id("l:Late");
        FollowerState loop;
        CHECK(Gain(loop, a, rng, {}).changed());
        for (const float now : { 2.0f, 4.0f, 6.0f }) {
            CHECK(TickLifecycle(loop, rng, LifecycleContext{ .nowGameDays = now }));
        }
        CHECK(loop.muts == std::vector{ b });
        FollowerState blocked;
        blocked.muts = { MutId::Limp, late };
        CHECK(!TickLifecycle(blocked, rng, LifecycleContext{ .nowGameDays = 5.0f }));  // starts the clock
        CHECK(!TickLifecycle(blocked, rng, LifecycleContext{ .nowGameDays = 7.0f }) && blocked.Has(late));
        RemoveMut(blocked, MutId::Limp);
        CHECK(!TickLifecycle(blocked, rng, LifecycleContext{ .nowGameDays = 7.5f }));
        CHECK(TickLifecycle(blocked, rng, LifecycleContext{ .nowGameDays = 8.0f }) && blocked.Has(b));
    }

    void TestSaves() {
        Load({ R"({"schema":1,"id":"s","mutations":[{"id":"A","lastsDays":3,"reveal":["a","b","c"],"stats":{"Health":10},
            "items":[{"form":"Skyrim.esm|0xF"}]}]})" });
        std::mt19937 rng(5);
        Ledger ledger;
        auto& s = ledger.Ensure("Skyrim.esm:000001");
        CHECK(Gain(s, Id("s:A"), rng, GainContext{ .nowGameDays = 2.0f }).changed());
        s.pendingTalks[0].variant = 2;
        s.statsApplied = { { "Health", 10.0f } };
        s.spellsApplied = { FormRef{ "A.esp", 0x800 } };
        s.morphsApplied = { "Skinny" };
        s.opacityApplied = true;
        auto saved = LedgerToJson(ledger);
        // Another session, without the pack: this name was never seen before.
        auto text = saved.dump();
        for (std::size_t at; (at = text.find("s:A")) != std::string::npos;) {
            text.replace(at, 3, "gone:A");
        }
        Load({});
        Ledger back;
        LedgerFromJson(json::parse(text), back);
        SeedLegacyApplied(back);
        auto& r = back.Ensure("Skyrim.esm:000001");
        const auto gone = Id("gone:A");
        CHECK(gone != MutId::None && r.muts == std::vector{ gone } && r.freshMuts == std::vector{ gone });
        CHECK(r.clocks.size() == 1 && r.clocks[0].endsAt == 5.0f && r.pendingTalks[0].variant == 2);
        CHECK(r.spellsApplied.size() == 1 && r.spellsApplied[0].localId == 0x800 && r.morphsApplied.size() == 1 && r.opacityApplied);
        // Dormant: its effects come off, it isn't lost, and nothing else trips over it.
        CHECK(StatChanges(r) == (std::vector<std::pair<std::string, float>>{ { "Health", -10.0f } }));
        CHECK(!HasLifecycle(r) && !Conflicts(gone, MutId::Limp) && !RevealTextFor(r.pendingTalks[0]).empty());
        CHECK(LedgerToJson(back)["followers"][0]["muts"][0] == "gone:A");
        RollContext ctx;
        ctx.weightOverrides = { { gone, 10.0f } };
        ctx.anyChanceOverride = 1.0f;
        FollowerState rolled;
        RollForFollower(rolled, ctx);
        CHECK(!rolled.Has(gone));

        // A save from before the applied records already has the bonuses.
        Ledger old;
        LedgerFromJson(json::parse(R"({"followers":[{"key":"a:1","muts":["Limp","DivineFavor","Haunted"]}]})"), old);
        SeedLegacyApplied(old);
        auto& o = old.Ensure("a:1");
        CHECK(StatChanges(o).empty() && o.statsApplied.size() == 1 && o.spellsApplied.size() == 1 && o.opacityApplied);
        CHECK(o.freshMuts.empty());
        RemoveMut(o, MutId::Limp);
        CHECK(StatChanges(o) == (std::vector<std::pair<std::string, float>>{ { "SpeedMult", 8.0f } }));
    }

    void TestDesigns() {
        Load({ R"({"schema":1,"id":"o","mutations":[{"id":"A","talk":false,"overlays":{"face":[
            {"kind":"file","name":"Mod\\Art/{sex}/Face.dds"}, {"kind":"file","name":"Mod/Orc","who":{"race":["OrcRace"]}}]}}]})" });
        const auto id = Id("o:A");
        const auto exists = [](std::string_view p) { return p != "Mod/Art/M/Face.dds"; };
        CHECK(OverlayPriority(id) == 3 && IsOverlayMut(id));
        CHECK(ListOverlayPaths(id, OverlayArea::Face, true, exists) ==
              (std::vector<std::string>{ "Mod\\Art\\F\\Face.dds", "Mod\\Orc.dds" }));
        CHECK(ListOverlayPaths(id, OverlayArea::Face, false, exists, [](const Who& w) { return w.empty(); }) ==
              (std::vector<std::string>{ "Mod\\Art\\F\\Face.dds" }));
    }
}

int RunPackTests() {
    TestBuiltins();
    TestLoading();
    TestDependencies();
    TestShippedText();
    TestWho();
    TestSample();
    TestStages();
    TestSaves();
    TestDesigns();
    LoadEmbeddedMutationCatalog();
    return failures;
}
