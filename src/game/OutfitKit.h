#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include <nlohmann/json.hpp>

namespace nffa::game {
    // Adventure kit: armor in NFF Normal chest (else inventory); weapons always inventory.

    bool HasAdventureKit(RE::Actor* actor);
    bool HasNormalOutfitChest(RE::Actor* actor);
    nlohmann::json AdventureKitJson(RE::Actor* actor);
    // Set "equipped" on kit rows whose base form the actor is wearing or wielding.
    // Chest armor is a separate copy from the worn piece, so rows match by form.
    void MarkEquipped(nlohmann::json& rows, RE::Actor* actor);
    nlohmann::json PlayerGearJson();

    // Move playable ARMO/WEAP from player inventory into Normal chest (or follower inventory).
    std::string SendToAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count = 1);

    // Move one stack from the kit container back to the player.
    std::string RecallFromAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count = 1);

    // Keep best armor per Outfit-Cannon managed slot (+ best 2 weapons), equip them,
    // and return every other kit piece to the player. When a Normal chest exists, armor
    // stay/leave in the chest and the caller should refresh the outfit afterward.
    // Returns a status string; outReturned is how many items went back to the player.
    std::string KeepBestAndReturnUnused(std::uint32_t followerFormId, std::int32_t& outReturned,
                                        bool& outNeedsOutfitRefresh);

    // Rebuild NFF Normal leveled list (or NDND pick refresh) and apply wear.
    // Requires a Normal outfit chest. Callback runs on the game thread after Papyrus returns.
    void RefreshAdventureOutfit(std::uint32_t followerFormId, std::function<void(std::string result)> done);
}
