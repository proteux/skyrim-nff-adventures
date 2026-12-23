#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <vector>

namespace nffa::mutation {
    void InitAppearanceApis();

    // Brings the actor in line with what the state holds: looks, gear, abilities, stats. Safe to repeat.
    void ApplyFollower(RE::Actor* actor, FollowerState& state);

    // Live vs portrait-booth visual apply. Every appearance mut must go through
    // ApplyAppearanceVisuals — booth is the same pipeline with safer flags, not a parallel list.
    enum class AppearanceKind : std::uint8_t { Live, Booth };

    void ApplyAppearanceVisuals(RE::Actor* actor, FollowerState& state, AppearanceKind kind);

    // Portrait booth: ApplyAppearanceVisuals(..., Booth). Foreign layers (MTF/OBody/alpha)
    // stay in BodySync mirrors.
    // allowRebuild: hair rebuilds reset the clone's 3D. Pass true only once its head has loaded;
    // resetting while the engine is still loading it on a worker thread crashes the game.
    void ApplyBoothAppearance(RE::Actor* clone, FollowerState& state, bool allowRebuild);

    // Debug: wipe muts/gear/talks and restore appearance immediately (overlays/hair/eyes/morphs/boons).
    void StripFollowerMutations(RE::Actor* actor, FollowerState& state);

    void ReapplyAll(Ledger& ledger);

    // How talking to a follower with a habit went.
    enum class ViceAsk : std::uint8_t { None, Refused, SkoomaGiven, AleGiven };
    ViceAsk OnFollowerActivated(RE::Actor* actor, FollowerState* state, float nowGameDays);

    std::int32_t GamblingSkim(const Ledger& ledger, const std::vector<std::uint32_t>& memberIds, std::int32_t goldLoot);

    void GrantMarriageRings(RE::Actor* a, RE::Actor* b);
}
