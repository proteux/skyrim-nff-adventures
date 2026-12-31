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
    // Tags the rows of their best kit, the one Take unused leaves them with, as "equipped", whatever they have on right now: they may be bathing, or not dressed yet.
    // "inReserve": the board's Backup, which missions don't score. "offHand": a dual wielder's second weapon,
    // valued at its share; "pair" if it is another copy of the first, so one row stands for both.
    void MarkEquipped(nlohmann::json& rows, RE::Actor* actor);
    // Everything they carry that can go in a kit, with the copies the player pinned marked.
    mission::Kit CollectPinnedKit(RE::Actor* actor);
    // The gear a mission scores: the part of their best kit that can be on at the same time.
    mission::Kit MissionKit(RE::Actor* actor);
    // Sent gear is waiting for them to be nearby (or free) to put it on.
    bool IsOutfitPending(RE::Actor* actor);
    // Gear rows are one per kind of copy: "copy" tells apart copies of one item that differ in enchantment,
    // tempering or custom name (empty for plain ones), and send and recall take it back. "effects" is what the
    // enchantment does.
    // Sendable gear in the player's inventory, valued for this follower: "value" is its Power on
    // them, "suits" how well it matches their skills (%), "change" the gain over what they wear.
    // "lockedBy" names the pinned piece that leaves no use for this one; only set if there is one.
    // Favorited gear is included and marked "favorite"; the board hides it unless asked.
    nlohmann::json PlayerGearJson(RE::Actor* follower);
    // Their best armor style, how well heavy and light armor suit them (%), and if they can dual wield.
    nlohmann::json SuitsJson(RE::Actor* actor);

    // Move playable ARMO/WEAP from player inventory into Normal chest (or follower inventory).
    // They then put on the best kit they carry, or do so once they are loaded and free.
    std::string SendToAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, const std::string& copy,
                                   std::int32_t count = 1);

    // Gear the player pinned: always part of their best kit, and nothing that would replace it can be sent. Names one
    // exact copy ("copy" as in the gear rows), and only counts while they have it.
    struct GearPin {
        std::uint32_t follower = 0;
        std::uint32_t item = 0;
        std::string copy;
    };
    // Pin or unpin a piece in their kit. A pin it clashes with is replaced. Returns "ok" or a message for the
    // player. The caller refreshes the outfit when asked to.
    std::string SetGearPin(const GearPin& pin, bool on, bool& outNeedsOutfitRefresh);
    // For the cosave. Safe under the engine's lock.
    std::vector<GearPin> GearPins();
    void RestoreGearPins(std::vector<GearPin> pins);
    // forms without the armor their pins leave no use for, so the engine can't choose it over a pinned piece.
    std::vector<RE::TESForm*> WithoutLockedGear(RE::Actor* actor, const std::vector<RE::TESForm*>& forms);

    // Move one stack from the kit container back to the player. Refuses a pinned piece. If they were wearing it, their next
    // best piece goes on; with a Normal chest the caller refreshes the outfit for that.
    std::string RecallFromAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId,
                                       const std::string& copy, std::int32_t count,
                                       bool& outNeedsOutfitRefresh);

    // Keep best armor across all biped slots and the weapons they use (see PlanWeapons), equip them,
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
