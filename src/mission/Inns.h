#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <string_view>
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
    inline constexpr int kMaxGuestsPerInn = 2;

    inline const Inn* FindInn(std::string_view id) {
        for (const auto& inn : kInns) {
            if (id == inn.id) {
                return &inn;
            }
        }
        return nullptr;
    }

    // guests: how many already stay at each. avoid: the player's inn (may be empty), so nobody appears in
    // front of them. nullptr when every inn is full.
    template <class Rng>
    const Inn* PickInn(const std::map<std::string, int>& guests, std::string_view avoid, Rng& rng) {
        std::vector<const Inn*> open;
        for (const auto& inn : kInns) {
            const auto it = guests.find(inn.id);
            if (avoid != inn.id && (it == guests.end() || it->second < kMaxGuestsPerInn)) {
                open.push_back(&inn);
            }
        }
        if (open.empty()) {
            return nullptr;
        }
        return open[std::uniform_int_distribution<std::size_t>(0, open.size() - 1)(rng)];
    }
}
