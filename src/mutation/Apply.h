#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <vector>

namespace nffa::mutation {
    void InitAppearanceApis();

    // Morphs + gear always; AV/skill bumps only when state.needsApply (fresh mut).
    void ApplyFollower(RE::Actor* actor, FollowerState& state);

    void ReapplyAll(Ledger& ledger);

    bool OnFollowerActivated(RE::Actor* actor, FollowerState* state, float nowGameDays);

    std::int32_t GamblingSkim(const Ledger& ledger, const std::vector<std::uint32_t>& memberIds, std::int32_t goldLoot);

    void GrantMarriageRings(RE::Actor* a, RE::Actor* b);
}
