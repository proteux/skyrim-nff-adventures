#pragma once

#include "mission/Types.h"

namespace nffa::mission {
    struct MemberPower {
        std::uint32_t formId = 0;
        float level = 0;
        float skills = 0;
        float gear = 0;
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

    float GearScoreFromChest(RE::TESObjectREFR* chest);
    float SpellbookScore(RE::Actor* actor);
    float SkillScore(RE::Actor* actor, Family family);
    int SkillPillar(RE::Actor* actor);
    MemberPower ScoreMember(RE::Actor* actor, Family family, RE::TESObjectREFR* normalChest);
    TeamScore ScoreTeam(const std::vector<MemberPower>& members, const MissionOffer& offer);
    bool DemandMet(const std::vector<RE::Actor*>& actors, const SkillDemand& demand);
}
