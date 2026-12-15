#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "model/FormRef.h"

namespace nffa::game {
    // Adventure kit: armor in NFF Normal chest (else inventory); weapons always inventory.

    bool HasAdventureKit(RE::Actor* actor);
    bool HasNormalOutfitChest(RE::Actor* actor);
    nlohmann::json AdventureKitJson(RE::Actor* actor);
    // Set "equipped" / "equippedCount" on kit rows (2 = both hands, or a pair of rings).
    // Uses mission::CollectWornKit, so it marks exactly what missions score.
    void MarkEquipped(nlohmann::json& rows, RE::Actor* actor);
    // Sent gear is waiting for them to be nearby (or free) to put it on.
    bool IsOutfitPending(RE::Actor* actor);
    // Sendable gear in the player's inventory, valued for this follower: "value" is its Power on
    // them, "suits" how well it matches their skills (%), "change" the gain over what they wear.
    nlohmann::json PlayerGearJson(RE::Actor* follower);
    // Their best armor style, and how well heavy and light armor suit them (%).
    nlohmann::json SuitsJson(RE::Actor* actor);

    // Move playable ARMO/WEAP from player inventory into Normal chest (or follower inventory).
    // Inventory pieces are equipped if better than what they wear, or once the follower is loaded.
    std::string SendToAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count = 1);

    // Move one stack from the kit container back to the player.
    std::string RecallFromAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count = 1);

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
    // Same for queued inventory pieces, as follower / item pairs.
    std::vector<std::pair<model::FormRef, model::FormRef>> WaitingEquipRefs();
    void RestoreWaitingEquips(const std::vector<std::pair<model::FormRef, model::FormRef>>& refs);

    // Mission return resets their AI, which re-applies the base outfit and drops anything equipped
    // from inventory. Remember what they wore when parked; put it back on once they are home and loaded.
    void RememberWornGear(RE::Actor* actor);
    void RestoreWornGear(RE::Actor* actor);
    // Called by TickOutfits.
    void TickRedress();
    struct WornGearRef {
        model::FormRef actor;
        std::vector<model::FormRef> items;
        bool due = false;
    };
    std::vector<WornGearRef> WornGearRefs();
    void RestoreWornGearRefs(const std::vector<WornGearRef>& refs);
}
