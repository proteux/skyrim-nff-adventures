#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <vector>

namespace nffa::mutation {
    void InitAppearanceApis();

    // Morphs + gear always; each mutation's stat and skill changes only once (FollowerState::statsApplied).
    void ApplyFollower(RE::Actor* actor, FollowerState& state);

    // Removes one mutation and everything it changed. Skill points they learned stay. False when they don't
    // have it, or it can't be cured (IsCurableMut).
    bool CureFollower(RE::Actor* actor, FollowerState& state, MutId id);

    // Gives or lifts the curse to match what they carry, their NFF Normal chest included. True when that changed.
    bool SyncCursedWeapon(RE::Actor* actor, Ledger& ledger, const std::string& key);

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
