#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "mission/Score.h"
#include "model/FormRef.h"

namespace nffa::game {
    // Adventure kit: armor in NFF Normal chest (else inventory); weapons always inventory.

    bool HasAdventureKit(RE::Actor* actor);
    bool HasNormalOutfitChest(RE::Actor* actor);
    nlohmann::json AdventureKitJson(RE::Actor* actor);
    // Set "equipped" / "equippedCount" on kit rows (2 = both hands, or a pair of rings). Weapons, shields
    // and rings that Take unused would keep count as equipped even while they aren't on: "inReserve" marks
    // those, and missions don't score them.
    void MarkEquipped(nlohmann::json& rows, RE::Actor* actor);
    // Nearby but undressed by another mod, and about to get their gear back: bathing (Diziet's undressing
    // mod), in an OStim scene, or done and not dressed yet.
    bool IsOccupied(RE::Actor* actor);
    // The gear a mission scores: what they have on, or while they are occupied, what they will put back on.
    mission::Kit MissionKit(RE::Actor* actor);
    // Sent gear is waiting for them to be nearby (or free) to put it on.
    bool IsOutfitPending(RE::Actor* actor);
    // Sendable gear in the player's inventory, valued for this follower: "value" is its Power on
    // them, "suits" how well it matches their skills (%), "change" the gain over what they wear.
    // Favorited gear is included and marked "favorite"; the board hides it unless asked.
    nlohmann::json PlayerGearJson(RE::Actor* follower);
    // Their best armor style, and how well heavy and light armor suit them (%).
    nlohmann::json SuitsJson(RE::Actor* actor);

    // Move playable ARMO/WEAP from player inventory into Normal chest (or follower inventory).
    // They then put on the best kit they carry, or do so once they are loaded and free.
    std::string SendToAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count = 1);

    // Move one stack from the kit container back to the player. If they were wearing it, their next
    // best piece goes on; with a Normal chest the caller refreshes the outfit for that.
    std::string RecallFromAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count,
                                       bool& outNeedsOutfitRefresh);

    // Keep best armor across all biped slots (+ best 2 weapons), equip them,
    // and return every other kit piece to the player. When a Normal chest exists, armor
    // stay/leave in the chest and the caller should refresh the outfit afterward.
    // Returns a status string; outReturned is how many items went back to the player.
    std::string KeepBestAndReturnUnused(std::uint32_t followerFormId, std::int32_t& outReturned,
                                        bool& outNeedsOutfitRefresh);

    // Rebuild NFF Normal leveled list (or NDND pick refresh) and apply wear.
    // Requires a Normal outfit chest. Checks the pieces really went on and equips any left off.
    // "ok..." means worn; anything else is a message for the player. Followers who aren't
    // loaded (or are busy) are queued and dressed by TickOutfits. Callback runs on the game thread.
    void RefreshAdventureOutfit(std::uint32_t followerFormId, std::function<void(std::string result)> done);
    void TickOutfits();
    // Queue persistence (cosave). Restoring also drops any rebuild still in flight.
    std::vector<model::FormRef> WaitingOutfitRefs();
    void RestoreWaitingOutfits(const std::vector<model::FormRef>& refs);
    // Same for followers waiting to put on their best inventory kit.
    std::vector<model::FormRef> WaitingEquipRefs();
    void RestoreWaitingEquips(const std::vector<model::FormRef>& refs);

    // The player closed their inventory. Ignores anyone in the party, on a mission, or not an NFF follower.
    void DressAfterTrade(RE::Actor* actor);

    // KeepGear skipped a re-dress. If they have no body piece on, they put on the best kit they carry once
    // they are free: not bathing, not in an OStim scene. Safe from any thread.
    void QueueIfBare(RE::FormID id);
}
