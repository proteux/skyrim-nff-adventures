#pragma once

#include "mission/Scoring.h"

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mission {
    // Gear rewards, on plain data so they can be tested without the game. Values are gear points.
    struct LootPiece {
        std::uint32_t id = 0;
        std::uint32_t mask = 0;  // biped slots
        float points = 0.0f;
        std::string key;  // see GearSetKey
    };
    struct LootWeapon {
        std::uint32_t id = 0;
        float points = 0.0f;
    };
    struct GearSet {
        std::string key;
        std::vector<LootPiece> pieces;  // pieces sharing a slot are variants
        float value = 0.0f;             // a typical complete outfit
    };
    struct GearTables {
        std::vector<GearSet> sets;
        std::vector<LootPiece> loose;  // pieces that belong to no set
        std::vector<LootWeapon> weapons;
    };

    // The best outfit a team member could wear now.
    struct OwnedPiece {
        std::uint32_t id = 0;
        std::uint32_t mask = 0;
        float points = 0.0f;
    };
    struct OwnedKit {
        std::vector<OwnedPiece> armor;
        float weapon = 0.0f;
    };

    struct GearRoll {
        std::vector<std::uint32_t> ids;
        int member = -1;  // who it was picked for; -1 when everyone already has the tier's kit
        std::string set;  // empty for loose pieces
        float points = 0.0f;
    };

    // Pieces with the same key belong together: plugin plus armor material keyword, or the first
    // word of the name (ignoring [tags] and (notes)) when there is no material.
    std::string GearSetKey(std::string_view plugin, const std::vector<std::string>& keywords, std::string_view name);

    GearTables BuildGearTables(std::vector<LootPiece> armor, std::vector<LootWeapon> weapons);

    // Points a full outfit from this mission is worth. Rarity shifts it up to 10%.
    float KitTarget(int tier, int rarity, const LootScoring& cfg);

    // Indices of sets worth about as much as the armor in a kit, closest first. Widens the spread
    // until at least three fit, or all of them when there are fewer.
    std::vector<std::size_t> SetsForKit(const GearTables& tables, float kitPoints, const LootScoring& cfg);

    GearRoll RollGearHaul(const GearTables& tables, const std::vector<OwnedKit>& team, int tier, int rarity,
        float performance, const LootScoring& cfg, std::mt19937& rng);
}
