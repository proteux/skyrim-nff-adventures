#pragma once

#include "mission/Types.h"
#include "mutation/Ids.h"
#include "mutation/State.h"

#include <cstdint>
#include <string>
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
    };

    Tag TagFromString(std::string_view s);
    bool Conflicts(MutId a, MutId b);
    bool ConflictsWithState(const FollowerState& s, MutId id);
    std::vector<WeightEntry> BuildWeights(const RollContext& ctx);
    std::string CrypticHint(MutId id);
    std::string CrypticReportFragment(const std::vector<MutId>& applied);
    // First-person reveal prose for talk dialogue (variant 0 or 1).
    std::string RevealDialogue(MutId id, std::uint8_t variant);
    std::string MarriageRevealDialogue(std::uint8_t variant);
    std::string RevealTextFor(const PendingTalk& talk);
    // Family-tagged skill quirk for this mission family.
    MutId SkillQuirkFor(mission::Family f);
}
