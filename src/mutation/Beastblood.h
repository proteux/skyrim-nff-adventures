#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mutation {
    // Growl mortal Beastblood ladder ranks (1..kMaxBeastbloodRank). 0 = not started.
    constexpr int kMaxBeastbloodRank = 5;

    // Display name for a rank (1=Beastblood … 5=racial / blood gift). Empty if out of range.
    const char* BeastbloodSpellName(int rank);

    // wilderness tags (case-insensitive) qualify for a learn roll.
    bool BeastbloodOfferQualifies(const std::vector<std::string>& offerTags);

    // Ensure WereReal followers start at rank 1 once Growl path applies. Returns true if rank changed.
    bool EnsureBeastbloodFloor(FollowerState& state);

    // On themed mission success, chance to unlock the next rank. Queues TalkKind::Beastblood.
    // Returns true if rank advanced. outSpellName optional (new spell display name).
    bool TryAdvanceBeastblood(FollowerState& state, bool success, const std::vector<std::string>& offerTags,
        std::uint32_t rngSeed, std::string* outSpellName = nullptr);

    // First-person reveal for a Beastblood pending talk (variant = newly unlocked rank).
    std::string BeastbloodRevealDialogue(std::uint8_t rank);
}
