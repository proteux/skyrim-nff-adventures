#include "mutation/Beastblood.h"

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

    const char* BeastbloodSpellName(int rank) {
        switch (rank) {
        case 1: return "Beastblood";
        case 2: return "Lycanthropic Regeneration";
        case 3: return "Lycanthropic Speed";
        case 4: return "Lycanthropic Regeneration II";
        case 5: return "Blood Gift";
        default: return "";
        }
    }

    bool BeastbloodOfferQualifies(const std::vector<std::string>& offerTags) {
        return HasTag(offerTags, "wilderness");
    }

    bool EnsureBeastbloodFloor(FollowerState& state) {
        if (!state.Has(MutId::WereReal) && !state.Has(MutId::WereCosmetic)) {
            return false;
        }
        if (state.wereBeastbloodRank >= 1) {
            return false;
        }
        state.wereBeastbloodRank = 1;
        state.needsApply = true;
        return true;
    }

    bool TryAdvanceBeastblood(FollowerState& state, bool success, const std::vector<std::string>& offerTags,
        std::uint32_t rngSeed, std::string* outSpellName) {
        if (!success || !BeastbloodOfferQualifies(offerTags)) {
            return false;
        }
        if (!state.Has(MutId::WereReal) && !state.Has(MutId::WereCosmetic)) {
            return false;
        }
        // Rank 0 → Apply's EnsureBeastbloodFloor grants Beastblood. Advancement starts next qualifying return.
        if (state.wereBeastbloodRank < 1 || state.wereBeastbloodRank >= kMaxBeastbloodRank) {
            return false;
        }

        // ~28% per qualifying success — rare enough to feel earned across a few wilderness jobs.
        std::mt19937 rng(rngSeed ^ 0xBEE57u);
        std::uniform_real_distribution<float> uni(0.0f, 1.0f);
        if (uni(rng) >= 0.28f) {
            return false;
        }

        ++state.wereBeastbloodRank;
        state.needsApply = true;
        const int rank = state.wereBeastbloodRank;
        state.pendingTalks.push_back(
            PendingTalk{ TalkKind::Beastblood, MutId::None, static_cast<std::uint8_t>(rank) });
        if (outSpellName) {
            *outSpellName = BeastbloodSpellName(rank);
        }
        return true;
    }

    std::string BeastbloodRevealDialogue(std::uint8_t rank) {
        switch (rank) {
        case 1:
            return "Something woke in the blood. Beastblood - Hircine's mark without the full turn. I can feel it.";
        case 2:
            return "I heal faster now. The wilderness taught me that - lycanthropic regeneration, if you need a name.";
        case 3:
            return "My stride lengthened. Speed under the skin. Don't try to outrun me on the road.";
        case 4:
            return "The regeneration deepened. Cuts close quicker. The beast blood is settling in.";
        case 5:
            return "A blood gift from my line - or what the curse thinks I am. Top of what I can pull from Growl's mortal gifts.";
        default:
            return "The moon taught me another trick. Still human-shaped. Mostly.";
        }
    }
}
