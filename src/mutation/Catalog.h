#pragma once

#include "mission/Types.h"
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
        // Sent out tired: when nothing else landed, 0..1 for one unwelcome mutation, even on a success. Left out
        // when Config sets the any-chance.
        float tiredChance = 0.0f;
        std::vector<std::uint32_t> cursedTaken;  // CursedTaken: with none left, no curse is rolled
        // Absolute weight overrides from Config (missing = catalog). 0 excludes; >0 injects even if tier/success filtered.
        std::unordered_map<MutId, float> weightOverrides;
    };

    Tag TagFromString(std::string_view s);
    bool Conflicts(MutId a, MutId b);
    bool ConflictsWithState(const FollowerState& s, MutId id);
    std::vector<WeightEntry> BuildWeights(const RollContext& ctx);
    // Catalog defaults for Config UI (from mutations.json / embedded).
    std::vector<WeightEntry> CatalogBaseWeights();
    std::string CrypticHint(MutId id);
    // Old pendingHints used this exact string for marriage; keep in sync with Engine.
    const char* MarriageCrypticHint();
    MutId MutIdFromCrypticHint(std::string_view hint);
    std::string CrypticReportFragment(const std::vector<MutId>& applied);
    // First-person reveal prose for talk dialogue (variant 0 or 1).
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
