#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mutation {
    // Sacrosanct blood-magic ladder ranks (1..kMaxHemomancyRank). 0 = not started.
    constexpr int kMaxHemomancyRank = 5;

    // Display name for a rank (1=Blood Seed … 5=Blood Guillotine). Empty if out of range.
    const char* HemomancySpellName(int rank);

    // nightlife / undead tags (case-insensitive) qualify for a learn roll.
    bool HemomancyOfferQualifies(const std::vector<std::string>& offerTags);

    // Ensure VampireReal followers start at rank 1 once Sacrosanct path applies. Returns true if rank changed.
    bool EnsureHemomancyFloor(FollowerState& state);

    // On themed mission success, chance to unlock the next rank. Queues TalkKind::Hemomancy.
    // Returns true if rank advanced. outSpellName optional (new spell display name).
    bool TryAdvanceHemomancy(FollowerState& state, bool success, const std::vector<std::string>& offerTags,
        std::uint32_t rngSeed, std::string* outSpellName = nullptr);

    // First-person reveal for a Hemomancy pending talk (variant = newly unlocked rank).
    std::string HemomancyRevealDialogue(std::uint8_t rank);
}
