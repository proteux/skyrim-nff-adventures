#include "mutation/HairCatalog.h"

#include <algorithm>
#include <array>
#include <cctype>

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

        bool SameName(std::string_view a, std::string_view b) {
            return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
                return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
            });
        }

        constexpr std::array<std::string_view, 5> kVanillaMasters = {
            "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm"
        };
    }

    HairPool HairPoolFor(std::string_view plugin, const std::vector<std::string>& listed, bool vanillaFallback) {
        if (plugin.empty()) {
            return HairPool::None;
        }
        for (const auto& name : listed) {
            if (SameName(plugin, name)) {
                return HairPool::Listed;
            }
        }
        if (vanillaFallback) {
            for (auto name : kVanillaMasters) {
                if (SameName(plugin, name)) {
                    return HairPool::Fallback;
                }
            }
        }
        return HairPool::None;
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
