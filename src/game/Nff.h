#pragma once

namespace nffa::game {
    constexpr const char* kNffEsp = "nwsFollowerFramework.esp";
    constexpr RE::FormID kNffQuest = 0x487C1;
    constexpr RE::FormID kNffStoredFac = 0x487D2;
    constexpr RE::FormID kNffOutTypeFac = 0x4A09E1;

    bool NffPresent();
    RE::TESQuest* NffSetsQuest();
    RE::TESFaction* StoredFaction();
    bool IsNffFollower(RE::Actor* actor);
    int FollowerSlot(RE::Actor* actor);
    RE::TESObjectREFR* NormalOutfitChest(RE::Actor* actor);
    void CacheNormalChest(RE::Actor* actor, RE::TESObjectREFR* chest);
    RE::TESObjectREFR* HomeChest(RE::Actor* actor);
    void CacheHomeChest(RE::Actor* actor, RE::TESObjectREFR* chest);
    // Papyrus rebuilds from NFF outfitActors (not ProcessLists / nearby-only).
    void BeginStoredRoster();
    void RegisterStoredFollower(RE::Actor* actor);
    std::vector<RE::Actor*> EnumerateStoredFollowers();
    bool IsInPlayerParty(RE::Actor* actor);
    bool IsOnLotdDig(RE::Actor* actor);
    RE::Actor* ActorByFormId(std::uint32_t id);
    bool IsStillValidGuildMaster(std::uint32_t formId);
}
