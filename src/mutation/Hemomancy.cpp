#include "mutation/Hemomancy.h"

#include "mutation/Ids.h"

#include <algorithm>
#include <cctype>
#include <random>
#include <string>

namespace nffa::mutation {
    namespace {
        bool TagEq(std::string_view a, std::string_view b) {
            if (a.size() != b.size()) {
                return false;
            }
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(a[i])) !=
                    std::tolower(static_cast<unsigned char>(b[i]))) {
                    return false;
                }
            }
            return true;
        }

        bool HasTag(const std::vector<std::string>& tags, std::string_view want) {
            return std::any_of(tags.begin(), tags.end(), [&](const std::string& t) { return TagEq(t, want); });
        }
    }

    const char* HemomancySpellName(int rank) {
        switch (rank) {
        case 1: return "Blood Seed";
        case 2: return "Blood Brand";
        case 3: return "Blood Garden";
        case 4: return "Blood Scourge";
        case 5: return "Blood Guillotine";
        default: return "";
        }
    }

    bool HemomancyOfferQualifies(const std::vector<std::string>& offerTags) {
        return HasTag(offerTags, "nightlife") || HasTag(offerTags, "undead");
    }

    bool EnsureHemomancyFloor(FollowerState& state) {
        if (!state.Has(MutId::VampireReal) && !state.Has(MutId::VampireCosmetic)) {
            return false;
        }
        if (state.vampHemomancyRank >= 1) {
            return false;
        }
        state.vampHemomancyRank = 1;
        state.needsApply = true;
        return true;
    }

    bool TryAdvanceHemomancy(FollowerState& state, bool success, const std::vector<std::string>& offerTags,
        std::uint32_t rngSeed, std::string* outSpellName) {
        if (!success || !HemomancyOfferQualifies(offerTags)) {
            return false;
        }
        if (!state.Has(MutId::VampireReal) && !state.Has(MutId::VampireCosmetic)) {
            return false;
        }
        // Rank 0 → Apply's EnsureHemomancyFloor grants Blood Seed. Advancement starts next qualifying return.
        if (state.vampHemomancyRank < 1 || state.vampHemomancyRank >= kMaxHemomancyRank) {
            return false;
        }

        // ~28% per qualifying success — rare enough to feel earned across a few nightlife/undead jobs.
        std::mt19937 rng(rngSeed ^ 0xB100Du);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        if (uni(rng) >= 0.28f) {
            return false;
        }

        ++state.vampHemomancyRank;
        state.needsApply = true;
        const int rank = state.vampHemomancyRank;
        state.pendingTalks.push_back(
            PendingTalk{ TalkKind::Hemomancy, MutId::None, static_cast<std::uint8_t>(rank) });
        if (outSpellName) {
            *outSpellName = HemomancySpellName(rank);
        }
        return true;
    }

    std::string HemomancyRevealDialogue(std::uint8_t rank) {
        switch (rank) {
        case 1:
            return "Something answered when I reached into the blood. A seed of it. I'll keep practicing.";
        case 2:
            return "The brand stuck this time - hemomancy that marks what I hit. Night taught me that one.";
        case 3:
            return "Garden of blood. Ugly name. Useful craft. I grew it on that last job.";
        case 4:
            return "Scourge comes easier now. Copper in the air when I cast. Don't stand too close.";
        case 5:
            return "Guillotine. End of the ladder I can feel. If there's more blood-magic, it's beyond me.";
        default:
            return "The thirst taught me another trick. I'm still sorting what it costs.";
        }
    }
}
