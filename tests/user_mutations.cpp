// The player's mutations.user.json: what it may change, and that a bad one does no harm. Run from main.cpp.
#include "mutation/Roll.h"
#include "mutation/UserMutations.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>

using namespace nffa::mutation;

namespace {
    int failures = 0;

#define CHECK(...) \
    do { \
        if (!(__VA_ARGS__)) { \
            ++failures; \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
        } \
    } while (0)

    const MutDef& Def(const std::vector<MutDef>& defs, MutId id) { return *std::ranges::find(defs, id, &MutDef::id); }

    // Everything that lands over many missions, each with a fresh follower.
    std::set<MutId> Landed(const RollContext& base) {
        std::set<MutId> out;
        for (std::uint32_t seed = 1; seed <= 4000; ++seed) {
            auto ctx = base;
            ctx.rngSeed = seed;
            ctx.success = seed % 2 == 0;
            ctx.tier = 5;
            ctx.anyChanceOverride = 1.0f;
            ctx.secondChanceOverride = 1.0f;
            ctx.offerTags = { "nightlife", "wilderness" };
            FollowerState state;
            state.key = "mod.esp:000001";
            for (const auto id : RollForFollower(state, ctx).applied) {
                out.insert(id);
            }
        }
        return out;
    }

    std::set<MutId> LandedWith(std::string_view json, const RollContext& base = {}) {
        LoadEmbeddedMutationCatalog();
        auto defs = MutationCatalog();
        CHECK(ApplyUserMutations(defs, json).error.empty());
        ReplaceMutationCatalog(std::move(defs));
        return Landed(base);
    }
}

int RunUserMutationTests() {
    LoadEmbeddedMutationCatalog();
    const auto shipped = MutationCatalog();
    constexpr auto kNoVampires = R"({ "mutations": [ { "id": "VampireReal", "weight": 0 } ] })";

    {
        const auto before = Landed({});
        CHECK(before.contains(MutId::VampireReal) && before.contains(MutId::WereReal));
        const auto after = LandedWith(kNoVampires);
        CHECK(!after.contains(MutId::VampireReal));
        CHECK(after.contains(MutId::WereReal) && after.contains(MutId::ScarFace));

        // Odds saved by the debug controls don't bring it back.
        RollContext solo;
        solo.weightOverrides[MutId::VampireReal] = 100.0f;
        CHECK(!LandedWith(kNoVampires, solo).contains(MutId::VampireReal));
    }
    {
        std::string all = "{ \"mutations\": [";
        for (const auto& def : shipped) {
            all += std::string(&def == &shipped.front() ? "" : ",") + "{ \"id\": \"" + MutIdName(def.id) + "\", \"weight\": 0 }";
        }
        CHECK(LandedWith(all + "] }").empty());
    }
    {
        // Someone pastes a whole row: only the weight counts. Comments and letter case are fine.
        auto defs = shipped;
        const auto result = ApplyUserMutations(defs, R"({ "mutations": [
            // no more scars
            { "id": "scarface", "weight": 0, "label": "Old", "minTier": 5, "cryptic": "Old line" },
            { "id": "Limp", "weight": 2.5 } ] })");
        CHECK(result.present && result.error.empty() && result.warnings.empty());
        CHECK(result.off == std::vector<std::string>{ "ScarFace" });
        CHECK(result.changed == std::vector<std::string>{ "Limp" });
        const auto& scar = Def(defs, MutId::ScarFace);
        const auto& was = Def(shipped, MutId::ScarFace);
        CHECK(scar.userOff && scar.weight == 0.0f);
        CHECK(scar.label == was.label && scar.minTier == was.minTier && scar.cryptic == was.cryptic);
        CHECK(Def(defs, MutId::Limp).weight == 2.5f && !Def(defs, MutId::Limp).userOff);
    }
    {
        // Bad rows are skipped and named; the good one still counts.
        auto defs = shipped;
        const auto result = ApplyUserMutations(defs, R"({ "mutations": [ 5, { "weight": 0 },
            { "id": "Nope", "weight": 0 }, { "id": "Limp" }, { "id": "Limp", "weight": "0" },
            { "id": "Limp", "weight": -1 }, { "id": "Limp", "weight": 1e40 }, { "id": "WereReal", "weight": 0 } ] })");
        CHECK(result.error.empty() && result.warnings.size() == 7);
        CHECK(result.off == std::vector<std::string>{ "WereReal" } && result.changed.empty());
        CHECK(Def(defs, MutId::Limp).weight == Def(shipped, MutId::Limp).weight);
    }
    {
        // The last row for an id wins.
        auto defs = shipped;
        const auto result = ApplyUserMutations(defs,
            R"({ "mutations": [ { "id": "Limp", "weight": 0 }, { "id": "Limp", "weight": 1 } ] })");
        CHECK(result.off.empty() && result.changed.size() == 1 && !Def(defs, MutId::Limp).userOff);
    }
    for (const auto* bad : { "", "[]", "{}", "null", "{ \"mutations\": 5 }", "{ \"mutations\": [ { \"id\": \"Limp\", \"weight\": 0 }",
             "\xFF\xFE{" }) {
        auto defs = shipped;
        const auto result = ApplyUserMutations(defs, bad);
        CHECK(result.present && !result.error.empty() && result.off.empty());
        CHECK(std::ranges::none_of(defs, &MutDef::userOff));
    }
    {
        auto defs = shipped;
        CHECK(ApplyUserMutations(defs, "{\n\"mutations\": [\n{ \"id\": oops }\n] }").error == "Not valid JSON, near line 3");
    }
    {
        // From disk, Notepad's byte order mark included.
        LoadEmbeddedMutationCatalog();
        const auto path = std::filesystem::temp_directory_path() / "nffa-test-mutations.user.json";
        std::filesystem::remove(path);
        CHECK(!LoadUserMutationsFile(path).present);
        CHECK(!FindMutDef(MutId::VampireReal)->userOff);
        std::ofstream(path, std::ios::binary) << "\xEF\xBB\xBF" << kNoVampires;
        CHECK(LoadUserMutationsFile(path).off.size() == 1);
        CHECK(CurrentUserMutations().present && FindMutDef(MutId::VampireReal)->userOff);
        std::ofstream(path, std::ios::binary | std::ios::trunc).flush();
        CHECK(!LoadUserMutationsFile(path).error.empty());
        std::filesystem::remove(path);

        // A follower who already has it keeps it.
        FollowerState state;
        state.Add(MutId::VampireReal);
        CHECK(state.Has(MutId::VampireReal));
        RollContext ctx;
        ctx.anyChanceOverride = 1.0f;
        (void)RollForFollower(state, ctx);
        CHECK(state.Has(MutId::VampireReal));
    }
    LoadEmbeddedMutationCatalog();
    return failures;
}
