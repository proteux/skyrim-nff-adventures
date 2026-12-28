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
        float staffBase = 10.0f;
        float staffPerGold = 0.05f;
        float enchantBase = 4.0f;
        float enchantPerMagnitude = 0.4f;
        float enchantCap = 24.0f;
        float temperPerStep = 1.7f;  // one step = 0.1 item health; legendary is 6
        float temperMaxSteps = 10.0f;
        float unsuited = 0.4f;            // share left for gear the wearer has no skill in
        float lightArmor = 1.8f;          // makes up for low armor rating and price; not shields
        float twoHanded = 1.5f;           // and bows; makes up for having no shield
        float offHand = 0.5f;             // share of a dual wielder's second weapon that counts
        float clothPerMagicSkill = 1.8f;  // full cloth outfit, per point of their best school
        bool operator==(const GearScoring&) const = default;
    };
    // Spellbook points, before PowerWeights::spells.
    struct SpellScoring {
        float novice = 5.0f;
        float apprentice = 10.0f;
        float adept = 17.0f;
        float expert = 25.0f;
        float master = 30.0f;
        float slots = 8.0f;  // only their best spells count
        // How useful each school is, by Family, then Destruction, Conjuration, Restoration,
        // Alteration, Illusion.
        std::array<std::array<float, 5>, 5> schools{ {
            { 1.0f, 1.0f, 1.0f, 0.5f, 0.25f },     // Combat
            { 0.25f, 0.25f, 0.25f, 0.5f, 1.0f },   // Stealth
            { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f },      // Arcane
            { 0.25f, 0.25f, 0.25f, 0.5f, 0.25f },  // Excavation
            { 0.25f, 0.25f, 0.5f, 0.25f, 1.0f },   // Social
        } };
        bool operator==(const SpellScoring&) const = default;
    };
    struct TeamScoring {
        float mixedSpecialties = 1.08f;
        float unmetRequirementCost = 0.35f;  // extra Power needed per unmet demand, as a share of the requirement
        bool operator==(const TeamScoring&) const = default;
    };
    struct OddsScoring {
        float min = 15.0f;
        float max = 95.0f;
        bool operator==(const OddsScoring&) const = default;
    };
    struct MissionScoring {
        std::array<float, 5> tiers{ 370.0f, 495.0f, 650.0f, 785.0f, 1035.0f };  // Power for a sure thing at 1 star
        float perStar = 0.08f;
        float durationScale = 2.0f;  // multiplies work and travel hours (not the first mission)
        bool operator==(const MissionScoring&) const = default;
    };
    // Rewards, by mission tier.
    struct LootScoring {
        std::array<float, 5> kits{ 120.0f, 165.0f, 225.0f, 280.0f, 335.0f };  // gear points of a full outfit
        float haulShare = 0.45f;  // how much of a kit the pieces fitted to the team bring
        float minPieces = 2.0f;   // fitted pieces: at least this many...
        float maxPieces = 3.0f;   // ...and at most this many
        // Random gear on top, by rarity (before valueScale). Any style, some of it junk.
        std::array<float, 5> randomPieces{ 2.0f, 2.0f, 3.0f, 4.0f, 5.0f };
        float randomFloor = 0.3f;  // weakest random piece, as a share of what the tier's kit would have there
        float spread = 0.15f;  // how far a set's value may be from the tier's kit
        std::array<float, 5> gold{ 200.0f, 450.0f, 700.0f, 1000.0f, 1400.0f };  // gold missions
        float materialShare = 0.8f;  // crafting and collectable budgets, as a share of gold
        float valueScale = 2.0f;     // multiplies gold, materials and random gear (not training)
        float trainingScale = 1.0f;  // multiplies followers' skill XP from missions, and so their level progress
        // By rarity, Common to Legendary. Uncommon is the plain tier reward.
        std::array<float, 5> rarityAmount{ 0.8f, 1.0f, 1.3f, 1.7f, 2.5f };    // gold, materials, size of a gear haul
        std::array<float, 5> rarityKit{ 0.9f, 1.0f, 1.1f, 1.2f, 1.35f };      // how good the gear is
        std::array<float, 5> rarityRelic{ 0.05f, 0.1f, 0.2f, 0.35f, 0.6f };  // chance of a relic in a gear haul
        bool operator==(const LootScoring&) const = default;
    };
    // Followers' energy: missions use it up, time at home brings it back (Stamina.h).
    struct StaminaScoring {
        std::array<float, 5> tierDrain{ 20.0f, 26.0f, 34.0f, 39.0f, 45.0f };  // percent, at 3 stars and 200 Stamina
        float drainScale = 1.0f;                                            // 0 = nobody ever tires
        float regenPerDay = 25.0f;  // percent per game day at home
        float leaveDays = 4.0f;     // shortest leave of someone who ran out; Stamina.h adds what they overdrew
        std::array<float, 3> boonPercent{ 30.0f, 40.0f, 50.0f };  // off energy costs after a Rare, Epic, Legendary trip
        float boonMissions = 3.0f;                                // how many missions that lasts; 0 = no boon
        float tiredBelow = 40.0f;   // sent out with less energy than this, they are tired; 0 = never
        float tiredInjury = 30.0f;  // percentage points more injury risk with nothing left, half of it when barely tired
        float tiredChange = 30.0f;  // the same for coming back with an unwelcome mutation
        bool operator==(const StaminaScoring&) const = default;
    };
    struct Scoring {
        PowerWeights power;
        GearScoring gear;
        SpellScoring spells;
        TeamScoring team;
        OddsScoring odds;
        MissionScoring mission;
        LootScoring loot;
        StaminaScoring stamina;
        bool operator==(const Scoring&) const = default;
    };

    // Missing or invalid values keep their default and add a line to warnings.
    Scoring ParseScoring(std::string_view json, std::vector<std::string>& warnings);

    // Settings in use. Hold the pointer for the length of one calculation.
    std::shared_ptr<const Scoring> CurrentScoring();
    // Re-read the file; an unreadable file means defaults.
    void LoadScoringFile(const std::filesystem::path& path, std::vector<std::string>& warnings);
}
