#pragma once

#include "mission/GearFormulas.h"
#include "mission/Scoring.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mission {
    // Gear rewards, on plain data so they can be tested without the game. Values are gear points.
    struct LootPiece {
        std::uint32_t id = 0;
        std::uint32_t mask = 0;  // biped slots
        float points = 0.0f;  // worn by someone it suits; cloth without any magic skill
        std::string key;      // see GearSetKey
        GearClass cls = GearClass::HeavyArmor;
        float armorRating = 0.0f;
        float strength = 0.0f;  // enchanted robes only: ranks them into tiers
    };
    struct LootWeapon {
        std::uint32_t id = 0;
        float points = 0.0f;  // before GearScoring::twoHanded, so tiers compare across classes
        GearClass cls = GearClass::OneHanded;
    };
    struct GearSet {
        std::string key;
        std::vector<LootPiece> pieces;  // pieces sharing a slot are variants
        float value = 0.0f;             // a typical complete outfit
        GearClass style = GearClass::HeavyArmor;
    };
    struct GearTables {
        std::vector<GearSet> sets;
        std::vector<LootPiece> loose;  // pieces that belong to no set
        std::vector<LootWeapon> weapons;
        std::vector<LootPiece> robes;  // cloth with a magic enchantment, weakest first
    };

    // The best outfit a team member could wear now, valued for them.
    struct OwnedPiece {
        std::uint32_t id = 0;
        std::uint32_t mask = 0;
        float points = 0.0f;
    };
    struct OwnedKit {
        std::vector<OwnedPiece> armor;
        float weapon = 0.0f;
        float spells = 0.0f;
        Wearer wearer;
        // Pinned gear keeps these: nothing new could be used there.
        std::uint32_t lockedSlots = 0;
        bool weaponLocked = false;
    };

    struct GearRoll {
        std::vector<std::uint32_t> ids;
        std::vector<int> owners;  // who each id was picked for, as an index into the team; -1 for no team
        int member = -1;  // who was helped first; -1 when everyone already has the tier's kit
        std::string set;  // the first member's set; empty for loose pieces and robes
        float points = 0.0f;
    };

    // Pieces with the same key belong together: plugin plus armor material keyword, or the first
    // word of the name (ignoring [tags] and (notes)) when there is no material.
    std::string GearSetKey(std::string_view plugin, const std::vector<std::string>& keywords, std::string_view name);

    GearTables BuildGearTables(std::vector<LootPiece> armor, std::vector<LootWeapon> weapons,
        std::vector<LootPiece> robes = {});

    // The armor that suits them best: HeavyArmor, LightArmor or Cloth.
    GearClass ArmorStyle(const Wearer& who);

    // Points a full outfit from this mission is worth. Rarer ones drop better gear.
    float KitTarget(int tier, int rarity, const LootScoring& cfg);

    // Indices of sets worth about as much as the armor in a kit, closest first. Widens the spread
    // until at least three fit, or all of them when there are fewer. style limits it to one kind.
    std::vector<std::size_t> SetsForKit(const GearTables& tables, float kitPoints, const LootScoring& cfg,
        std::optional<GearClass> style = {});

    // Gear for whoever is furthest behind, in their own style: minPieces to maxPieces. What their
    // haul doesn't use goes to the next member.
    GearRoll RollGearHaul(const GearTables& tables, const std::vector<OwnedKit>& team, int tier, int rarity,
        float performance, const Scoring& scoring, std::mt19937& rng);

    // How many random pieces come on top of the fitted ones: a success is a success, whatever the odds were.
    int RandomGearCount(int rarity, const LootScoring& cfg);

    // Random armor and weapons near the tier's kit, for anyone or no one: from randomFloor of what the
    // kit would have in that slot up to a little above it.
    GearRoll RollRandomGear(const GearTables& tables, int tier, int rarity, const Scoring& scoring, std::mt19937& rng);
}
