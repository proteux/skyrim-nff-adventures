#pragma once

#include "model/FormRef.h"

#include <unordered_set>
#include <vector>

namespace nffa::game {
    void SetHoldMarker(RE::TESObjectREFR* marker);
    RE::TESObjectREFR* HoldMarker();
    RE::TESObjectCELL* HoldingCell();

    bool ParkActor(RE::Actor* actor);
    bool ReturnActorToNffHome(RE::Actor* actor);
    // Leave hold into dest's cell. Same-frame Disable+MoveTo; next task Enable +
    // MoveToHigh (+ optional near-player plop). Retries to the player if still in hold.
    void RelocateActor(RE::Actor* actor, RE::TESObjectREFR* dest, bool plopNearPlayer = false);
    // HomeChest, else NormalOutfitChest (same anchor ReturnActorToNffHome uses).
    RE::TESObjectREFR* NffHomeAnchor(RE::Actor* actor);
    // True when the player is in the follower's home cell / nearby exterior.
    bool PlayerNearNffHome(RE::Actor* actor);
    // Drop parked tracking without moving (return walks).
    void UnmarkParked(RE::Actor* actor);
    bool IsParked(std::uint32_t formId);
    bool IsInHoldingCell(RE::Actor* actor);
    // True when parked in the hold cell, or Disable()-fallback park.
    bool IsSecurelyParked(RE::Actor* actor);

    // Cosave helpers
    std::vector<model::FormRef> ParkedRefs();
    void RestoreParkedRefs(const std::vector<model::FormRef>& refs);
    void ClearParked();
    // Enable/return anyone still tracked as parked but not on an active mission.
    void ReconcileParked(const std::vector<std::uint32_t>& stillOnMission);

    // Debug: pull every roster/parked follower not in skipIds to the player and force 3D.
    // Returns how many were queued for relocate.
    std::size_t UnstickFollowersNearPlayer(const std::unordered_set<std::uint32_t>& skipIds);
}
