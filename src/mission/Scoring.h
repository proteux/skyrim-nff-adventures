#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mission {
    // Every tunable number behind Power and mission odds. Defaults must match
    // data/SKSE/Plugins/NFFAdventures/scoring.json (checked by tests).
    struct PowerWeights {
        float perLevel = 2.0f;
        float perSkillPoint = 1.5f;
        float gear = 0.5f;    // Power per gear point
        float spells = 0.5f;  // Power per spellbook point
        bool operator==(const PowerWeights&) const = default;
    };
    // Gear points, before PowerWeights::gear.
    struct GearScoring {
        float perGold = 0.02f;
        float clothingFloor = 12.0f;  // cloth with ~0 armor still counts for this much
        float staffBase = 20.0f;
        float staffPerGold = 0.05f;
        float enchantBase = 4.0f;
        float enchantPerMagnitude = 0.4f;
        float enchantCap = 24.0f;
        float temperPerStep = 1.7f;  // one step = 0.1 item health; legendary is 6
        float temperMaxSteps = 10.0f;
        bool operator==(const GearScoring&) const = default;
    };
    // Spellbook points, before PowerWeights::spells.
    struct SpellScoring {
        float novice = 8.0f;
        float apprentice = 14.0f;
        float adept = 22.0f;
        float expert = 30.0f;
        float cap = 120.0f;
        bool operator==(const SpellScoring&) const = default;
    };
    struct TeamScoring {
        float mixedSpecialties = 1.08f;
        float unmetRequirement = 0.35f;  // per unmet skill or resistance demand
        bool operator==(const TeamScoring&) const = default;
    };
    struct OddsScoring {
        float evenMatch = 40.0f;  // % when team Power equals the requirement
        float sureMatch = 1.43f;  // team Power / requirement that reaches max
        float min = 15.0f;
        float max = 95.0f;
        bool operator==(const OddsScoring&) const = default;
    };
    struct MissionScoring {
        std::array<float, 5> tiers{ 260.0f, 345.0f, 455.0f, 550.0f, 725.0f };  // at 1 star
        float perStar = 0.08f;
        bool operator==(const MissionScoring&) const = default;
    };
    // Rewards, by mission tier.
    struct LootScoring {
        std::array<float, 5> kits{ 120.0f, 165.0f, 225.0f, 280.0f, 335.0f };  // gear points of a full outfit
        float haulShare = 0.45f;  // how much of a kit one gear haul brings
        float maxPieces = 8.0f;
        float spread = 0.15f;  // how far a set's value may be from the tier's kit
        std::array<float, 5> gold{ 200.0f, 450.0f, 700.0f, 1000.0f, 1400.0f };  // gold missions
        float materialShare = 0.8f;  // crafting and collectable budgets, as a share of gold
        bool operator==(const LootScoring&) const = default;
    };
    struct Scoring {
        PowerWeights power;
        GearScoring gear;
        SpellScoring spells;
        TeamScoring team;
        OddsScoring odds;
        MissionScoring mission;
        LootScoring loot;
        bool operator==(const Scoring&) const = default;
    };

    // Missing or invalid values keep their default and add a line to warnings.
    Scoring ParseScoring(std::string_view json, std::vector<std::string>& warnings);

    // Settings in use. Hold the pointer for the length of one calculation.
    std::shared_ptr<const Scoring> CurrentScoring();
    // Re-read the file; an unreadable file means defaults.
    void LoadScoringFile(const std::filesystem::path& path, std::vector<std::string>& warnings);
}
