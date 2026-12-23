#pragma once

#include "mission/Types.h"
#include "mutation/CatalogData.h"
#include "mutation/Ids.h"
#include "mutation/State.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace nffa::mutation {
    struct WeightEntry {
        MutId id = MutId::None;
        float weight = 1.0f;
        int minTier = 1;
        bool onSuccess = true;
        bool onFail = true;
        // Optional tag bias: if offer has tag, multiply weight.
        Tag biasTag = Tag::None;
        float biasMult = 2.0f;
    };

    struct RollContext {
        mission::Family family = mission::Family::Combat;
        int tier = 1;
        bool success = false;
        std::vector<std::string> offerTags;  // "undead", "falmer", ...
        std::uint32_t rngSeed = 1;
        int maxMuts = 2;
        // < 0 = default tier formula / 12% second; else absolute 0..1 chances (Config tab).
        float anyChanceOverride = -1.0f;
        float secondChanceOverride = -1.0f;
        // Absolute weight overrides from Config (missing = catalog). 0 excludes; >0 injects even if tier/success filtered.
        // For mutations with their own roll it is a percentage instead.
        std::unordered_map<MutId, float> weightOverrides;
        const FollowerFacts* facts = nullptr;  // for "who"; null = the actor isn't there to ask
        float nowGameDays = 0.0f;
    };

    Tag TagFromString(std::string_view s);
    bool Conflicts(MutId a, MutId b);
    // What this follower has that keeps the mutation out (itself, when it can't land twice); None = nothing.
    MutId BlockedBy(const FollowerState& s, MutId id);
    bool ConflictsWithState(const FollowerState& s, MutId id);
    // Tier, result and mission type allow it.
    bool CanLand(const MutDef& def, const RollContext& ctx);
    // Tag, mission type and failure biases together.
    float OddsMultiplier(const MutDef& def, const RollContext& ctx);
    std::vector<WeightEntry> BuildWeights(const RollContext& ctx);
    // Catalog defaults for Config UI (from mutations.json / embedded).
    std::vector<WeightEntry> CatalogBaseWeights();
    std::string CrypticHint(MutId id);
    // Old pendingHints used this exact string for marriage; keep in sync with Engine.
    const char* MarriageCrypticHint();
    MutId MutIdFromCrypticHint(std::string_view hint);
    std::string CrypticReportFragment(const std::vector<MutId>& applied);
    // First-person reveal prose for talk dialogue. Variant picks the line; past the end wraps around.
    std::string RevealDialogue(MutId id, std::uint8_t variant);
    std::string MarriageRevealDialogue(std::uint8_t variant);
    std::string GenericRevealDialogue(std::uint8_t variant);
    std::string RevealTextFor(const PendingTalk& talk);
    // Rebuild a PendingTalk from a legacy pendingHints string (cryptic mut line or marriage).
    PendingTalk PendingTalkFromLegacyHint(std::string_view hint);
    // Fix false marriage pending talks (bad hint migration) and drop malformed mut rows.
    void SanitizePendingTalks(Ledger& ledger);
    // Family-tagged skill quirk for this mission family.
    MutId SkillQuirkFor(mission::Family f);
}
