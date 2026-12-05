#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include <nlohmann/json.hpp>

namespace nffa::game {
    // Adventure kit = NFF Normal outfit chest only.

    bool HasAdventureKit(RE::Actor* actor);
    nlohmann::json AdventureKitJson(RE::Actor* actor);
    nlohmann::json PlayerGearJson();

    // Move playable ARMO/WEAP from player inventory into the follower's Normal chest.
    std::string SendToAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count = 1);

    // Move one stack from the Normal chest back to the player.
    std::string RecallFromAdventureKit(std::uint32_t followerFormId, std::uint32_t itemFormId, std::int32_t count = 1);

    // Rebuild NFF Normal leveled list (or NDND pick refresh) and apply wear.
    // Callback runs on the game thread after Papyrus returns (may be async).
    void RefreshAdventureOutfit(std::uint32_t followerFormId, std::function<void(std::string result)> done);
}
