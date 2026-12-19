#include "mutation/HairCatalog.h"

#include <algorithm>

namespace nffa::mutation {
    namespace {
        std::uint64_t HashKey(std::string_view key) {
            // FNV-1a 64-bit
            std::uint64_t h = 14695981039346656037ull;
            for (unsigned char c : key) {
                h ^= c;
                h *= 1099511628211ull;
            }
            return h;
        }
    }

    std::size_t StableHairIndex(std::string_view key, std::size_t count) {
        if (count == 0) {
            return 0;
        }
        return static_cast<std::size_t>(HashKey(key) % count);
    }

    std::uint32_t StablePickHairFormId(std::string_view key, std::uint32_t currentFormId,
        const std::vector<std::uint32_t>& sortedCandidates) {
        std::vector<std::uint32_t> alts;
        alts.reserve(sortedCandidates.size());
        for (auto id : sortedCandidates) {
            if (id != 0 && id != currentFormId) {
                alts.push_back(id);
            }
        }
        if (alts.empty()) {
            return 0;
        }
        // Callers should pass sorted; keep deterministic if not.
        std::sort(alts.begin(), alts.end());
        alts.erase(std::unique(alts.begin(), alts.end()), alts.end());
        if (alts.empty()) {
            return 0;
        }
        return alts[StableHairIndex(key, alts.size())];
    }
}
