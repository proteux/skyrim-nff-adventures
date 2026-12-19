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
    // NFF-style leave hold: Enable-if-disabled + EnableAI + plain MoveTo + full AI reset.
    // No Disable/Enable storm (that leaves fade/3D stale). plopNearPlayer offsets like NFF warp.
    void RelocateActor(RE::Actor* actor, RE::TESObjectREFR* dest, bool plopNearPlayer = false);
    // Cached nwsHomeMarkers[HomeFac rank] — NFF sandbox destination, not outfit chests.
    RE::TESObjectREFR* NffHomeAnchor(RE::Actor* actor);
    // Drop parked tracking without moving (return walks).
    void UnmarkParked(RE::Actor* actor);
    // Logs which package each returned follower settled on, a few seconds after they arrive.
    void LogReturnedPackages();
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

    // Debug: pull every roster/parked follower not in skipIds to the player (NFF warp style).
    // Returns how many were queued for relocate.
    std::size_t UnstickFollowersNearPlayer(const std::unordered_set<std::uint32_t>& skipIds);
}
