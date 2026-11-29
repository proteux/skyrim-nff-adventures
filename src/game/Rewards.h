#pragma once

#include "mission/Types.h"

namespace nffa::game {
    void BuildLootForSuccess(int tier, mission::Family family, mission::ActiveMission& out);
    void ApplySkillXp(RE::Actor* actor, mission::Family family, int tier);
    bool GiveStagedToPlayer(const mission::ActiveMission& m);
}
