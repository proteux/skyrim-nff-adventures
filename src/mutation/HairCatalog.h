#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace nffa::mutation {
    // Stable index in [0, count) from follower key. count==0 → 0.
    std::size_t StableHairIndex(std::string_view key, std::size_t count);

    // Pick an alternate form id from sorted unique candidates, excluding currentId.
    // Returns 0 if none. Same key + candidate set → same pick.
    std::uint32_t StablePickHairFormId(std::string_view key, std::uint32_t currentFormId,
        const std::vector<std::uint32_t>& sortedCandidates);
}
