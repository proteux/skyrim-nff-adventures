#pragma once

#include "mission/Types.h"

namespace nffa::game {
    // Performance 0.2–1.0 scales count and how far up the rarity band rolls reach.
    void BuildHaul(int tier, int rarity, const std::vector<mission::RewardType>& types, float performance,
        mission::Family family, mission::ActiveMission& out);

    // Legacy wrapper — uses Gold+Crafting defaults; prefer BuildHaul.
    void BuildLootForSuccess(int tier, mission::Family family, mission::ActiveMission& out);

    // Applies permanent AV bumps for the mission family. Returns non-zero skill gains.
    std::vector<mission::SkillGain> ApplySkillXp(RE::Actor* actor, mission::Family family, int tier,
        float performance = 1.0f);

    bool GiveStagedToPlayer(const mission::ActiveMission& m);
    bool GiveStagedToActor(RE::Actor* actor, const mission::ActiveMission& m, bool includeGold);

    // Remove remaining staged haul items from actor; returns gold value of what was removed.
    std::int32_t LiquidateRemainingHaul(RE::Actor* actor, const mission::ActiveMission& m);

    void OpenActorInventory(RE::Actor* actor);
}
