#pragma once

#include "mutation/State.h"

#include <functional>
#include <string>

namespace RE {
    class Actor;
}

namespace nffa::mutation {
    // Transform armed when Growl is loaded, or when neither Growl nor Moonlight is present.
    // Moonlight-only → cosmetics only (no transform).
    bool BeastFormAllowed();

    enum class BeastFormKind : std::uint8_t {
        Combat = 0,  // party night combat; also reverts when combat ends
        Lunar = 1,   // full-moon night while colocated; timer only (2 game hours)
    };

    void EnsureRaceOriginal(RE::Actor* actor, FollowerState& state);

    // Soft-add/remove SpeedMult +20 for WereReal (anti-limp). Idempotent via wereSpeedApplied.
    void SyncWereSpeed(RE::Actor* actor, FollowerState& state);

    bool TryEnterBeastForm(RE::Actor* actor, FollowerState& state, BeastFormKind kind = BeastFormKind::Combat);
    bool RevertBeastForm(RE::Actor* actor, FollowerState& state);

    // Engine::Tick — lunar offer + expiry (+ combat-end for combat forms).
    using ResolveActorFn = std::function<RE::Actor*(const std::string& key)>;
    void TickBeastForms(Ledger& ledger, const ResolveActorFn& resolve);

    // Always-revert safety (load / strip / park / depart).
    void RevertAllBeastForms(Ledger& ledger, const ResolveActorFn& resolve);

    void RegisterBeastFormSink();

    bool ForceBeastForm(RE::Actor* actor, FollowerState& state);
    bool ForceRevertBeastForm(RE::Actor* actor, FollowerState& state);
}
