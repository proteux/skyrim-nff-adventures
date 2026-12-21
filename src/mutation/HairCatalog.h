#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mutation {
    // Stable index in [0, count) from follower key. count==0 → 0.
    std::size_t StableHairIndex(std::string_view key, std::size_t count);

    // Pick an alternate form id from sorted unique candidates, excluding currentId.
    // Returns 0 if none. Same key + candidate set → same pick.
    std::uint32_t StablePickHairFormId(std::string_view key, std::uint32_t currentFormId,
        const std::vector<std::uint32_t>& sortedCandidates);

    // Where HairShift may take a hair from, by the plugin that defines it (case ignored).
    // Listed: one of the catalog's hairPlugins. Fallback: a base game or DLC master, used only when
    // vanillaFallback is on and no listed hair fits the follower. None: never.
    enum class HairPool { Listed, Fallback, None };
    HairPool HairPoolFor(std::string_view plugin, const std::vector<std::string>& listed, bool vanillaFallback);
}
