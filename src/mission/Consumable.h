#pragma once

#include "mission/ConsumableFormulas.h"
#include "mission/Types.h"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace RE {
    class TESForm;
}

namespace nffa::mission {
    bool IsPackableConsumable(RE::TESForm* form);
    const char* ConsumableKindName(RE::TESForm* form);

    std::vector<ConsumableEffectHint> CollectEffectHints(RE::TESForm* form);
    void ScoreConsumableForm(RE::TESForm* form, Family family, const std::vector<SkillDemand>& demands,
        float& qualityOut, float& appropriatenessOut, float& powerOut);

    // Fill name/plugin/localId/quality/appropriateness/power on an already-identified form.
    bool FillStagedConsumable(RE::TESForm* form, std::uint32_t memberFormId, Family family,
        const std::vector<SkillDemand>& demands, StagedConsumable& out);

    // Player inventory list for the pack modal (sorted by predicted power desc).
    nlohmann::json PlayerConsumablesJson(Family family, const std::vector<SkillDemand>& demands);

    // Move one unit between player and "void" (escrow). Returns false if the move failed.
    bool TakeConsumableFromPlayer(RE::TESForm* form);
    bool ReturnConsumableToPlayer(const StagedConsumable& item);
    bool ReturnConsumableToPlayer(RE::TESForm* form);
}
