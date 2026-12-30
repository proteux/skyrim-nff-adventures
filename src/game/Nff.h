#pragma once

namespace nffa::game {
    constexpr const char* kNffEsp = "nwsFollowerFramework.esp";
    constexpr RE::FormID kNffQuest = 0x487C1;           // nwsFollowerSets
    constexpr RE::FormID kNffHomeQuest = 0xCE392;       // nwsFollowerHomeBase (homeActors)
    constexpr RE::FormID kNffStoredFac = 0x487D2;       // outfit set slot (nwsFF_storedFac)
    constexpr RE::FormID kNffFollowerFac = 0x16EB3;     // current NFF party (nwsFF_FollowerFac)
    constexpr RE::FormID kNffHomeFac = 0xCBBF1;         // assigned home base (nwsFF_HomeFac)
    constexpr RE::FormID kNffImportFac = 0x16EB1;       // imported custom follower
    constexpr RE::FormID kNffOutTypeFac = 0x4A09E1;
    constexpr RE::FormID kDialogueFollower = 0x750BA;   // Skyrim.esm party aliases

    bool NffPresent();
    RE::TESQuest* NffSetsQuest();
    RE::TESFaction* StoredFaction();
    bool IsNffFollower(RE::Actor* actor);
    int FollowerSlot(RE::Actor* actor);
    RE::TESObjectREFR* NormalOutfitChest(RE::Actor* actor);
    void CacheNormalChest(RE::Actor* actor, RE::TESObjectREFR* chest);
    RE::TESObjectREFR* HomeChest(RE::Actor* actor);
    void CacheHomeChest(RE::Actor* actor, RE::TESObjectREFR* chest);
    // NFF home-base sandbox marker (nwsHomeMarkers[HomeFac rank]).
    RE::TESObjectREFR* HomeMarker(RE::Actor* actor);
    void CacheHomeMarker(RE::Actor* actor, RE::TESObjectREFR* marker);
    // Papyrus rebuilds from NFF party aliases + homeActors + outfitActors.
    // Readers keep the last complete list until Commit (RosterPasses.h).
    std::int32_t BeginStoredRoster();
    void RegisterStoredFollower(RE::Actor* actor, std::int32_t pass);
    void CommitStoredRoster(std::int32_t pass);
    std::vector<RE::Actor*> EnumerateStoredFollowers();
    // Living followers other than Sera, who can be hired before her quest starts.
    int CountFollowersForInvite();
    bool IsInPlayerParty(RE::Actor* actor);
    bool IsOnLotdDig(RE::Actor* actor);
    RE::Actor* ActorByFormId(std::uint32_t id);
}
