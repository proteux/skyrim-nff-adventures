#pragma once

#include "mission/Types.h"

namespace nffa::mission {
    struct MemberPower {
        std::uint32_t formId = 0;
        float level = 0;
        float skills = 0;
        float gear = 0;
        float consumable = 0;  // quality × appropriateness from packed supply
        float total = 0;
        int pillar = 0;  // rough specialty bucket for diversity
    };

    struct TeamScore {
        float teamPower = 0;
        float successChance = 0.0f;
        std::vector<bool> demandsMet;
        float undersizeFactor = 1.0f;
        float gateFactor = 1.0f;
    };

    // Armor in the NFF Normal chest only (weapons are scored from inventory).
    float GearScoreFromChest(RE::TESObjectREFR* chest);
    // Full playable kit from the actor's inventory (armor + weapons).
    float GearScoreFromInventory(RE::Actor* actor);
    float SpellbookScore(RE::Actor* actor);
    float SkillScore(RE::Actor* actor, Family family);
    int SkillPillar(RE::Actor* actor);
    // Armor from normalChest when present, else inventory; weapons always from inventory.
    MemberPower ScoreMember(RE::Actor* actor, Family family, RE::TESObjectREFR* normalChest);
    TeamScore ScoreTeam(const std::vector<MemberPower>& members, const MissionOffer& offer);
    bool DemandMet(const std::vector<RE::Actor*>& actors, const SkillDemand& demand);
}
