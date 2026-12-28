#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nffa::mission {
    // Where worn-out followers spend their leave.
    struct Inn {
        const char* id;  // saved: never rename
        const char* name;
        std::uint32_t marker;  // Skyrim.esm: a persistent marker in the common room, not one a quest uses
    };

    inline constexpr std::array kInns{
        Inn{ "bannered-mare", "The Bannered Mare", 0x01F88C },
        Inn{ "drunken-huntsman", "The Drunken Huntsman", 0x01F88D },
        Inn{ "sleeping-giant", "Sleeping Giant Inn", 0x08AFC4 },
        Inn{ "bee-and-barb", "The Bee and Barb", 0x044367 },
        Inn{ "winking-skeever", "The Winking Skeever", 0x10C073 },
        Inn{ "silver-blood", "Silver-Blood Inn", 0x01F320 },
        Inn{ "candlehearth", "Candlehearth Hall", 0x0209D3 },
        Inn{ "new-gnisis", "New Gnisis Cornerclub", 0x0209DA },
        Inn{ "windpeak", "Windpeak Inn", 0x10FCC6 },
        Inn{ "frozen-hearth", "The Frozen Hearth", 0x01EB7F },
        Inn{ "moorside", "Moorside Inn", 0x10DE51 },
        Inn{ "dead-mans-drink", "Dead Man's Drink", 0x07266A },
        Inn{ "four-shields", "Four Shields Tavern", 0x020007 },
        Inn{ "vilemyr", "Vilemyr Inn", 0x0226AB },
        Inn{ "braidwood", "Braidwood Inn", 0x020A08 },
        Inn{ "frostfruit", "Frostfruit Inn", 0x065654 },
        Inn{ "old-hroldan", "Old Hroldan Inn", 0x01F7D2 },
        Inn{ "nightgate", "Nightgate Inn", 0x020059 },
    };
    inline constexpr int kMaxGuestsPerInn = 3;

    inline const Inn* FindInn(std::string_view id) {
        for (const auto& inn : kInns) {
            if (id == inn.id) {
                return &inn;
            }
        }
        return nullptr;
    }

    // guests: how many already stay at each. company: how much they'd like whoever is there (LeaveCompany, added
    // up per inn). avoid: the player's inn (may be empty), so nobody appears in front of them.
    // The best company with room wins. Otherwise one of the emptiest, which leaves room for others' friends.
    // nullptr when every inn is full.
    template <class Rng>
    const Inn* PickInn(const std::map<std::string, int>& guests, const std::map<std::string, int>& company,
        std::string_view avoid, Rng& rng) {
        const auto at = [](const std::map<std::string, int>& counts, const char* id) {
            const auto it = counts.find(id);
            return it == counts.end() ? 0 : it->second;
        };
        std::vector<const Inn*> best;
        std::pair<int, int> bestRank;
        for (const auto& inn : kInns) {
            const int taken = at(guests, inn.id);
            if (avoid == inn.id || taken >= kMaxGuestsPerInn) {
                continue;
            }
            const std::pair rank{ at(company, inn.id), -taken };
            if (best.empty() || rank > bestRank) {
                best.clear();
                bestRank = rank;
            }
            if (rank == bestRank) {
                best.push_back(&inn);
            }
        }
        if (best.empty()) {
            return nullptr;
        }
        return best[std::uniform_int_distribution<std::size_t>(0, best.size() - 1)(rng)];
    }
}
