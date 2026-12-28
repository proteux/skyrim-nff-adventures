#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nffa::mission {
    enum class Family : std::uint8_t { Combat, Stealth, Arcane, Dig, Social };

    // Crafting (3) renamed Smithing — cosave ints for in-flight missions stay valid.
    enum class RewardType : std::uint8_t {
        Experience,    // 0
        Gear,          // 1
        Collectables,  // 2
        Smithing,      // 3 (was Crafting)
        Gold,          // 4
        Alchemy,       // 5
        Arcane,        // 6 — soul gems / arcane mats
    };

    enum class FollowerStatus : std::uint8_t {
        Available,
        OnMission,
        Busy,
        HasLoot,
        Injured,
    };

    struct SkillDemand {
        std::uint32_t actorValue = 0;  // RE::ActorValue as uint
        std::string label;
        float minimum = 25.0f;
    };

    struct MissionOffer {
        std::string id;
        std::string title;
        std::string zone;
        Family family = Family::Combat;
        int tier = 1;
        // On-site work only; travel (round-trip from member map XY) is added at preview/start.
        float durationHours = 6.0f;
        float requirement = 100.0f;
        // Easy Tier 1 contracts keep a single skill demand (Catalog::Compose).
        std::vector<SkillDemand> demands;
        std::int32_t baseGold = 50;  // dispatch cost (difficulty + rarity); consumables packed separately
        // Soft tags bias mutation pools and (tier 2+) resist demands:
        // undead, falmer, dwemer, nightlife, wilderness, cave, fire, frost, daedra, divine.
        std::vector<std::string> tags;
        int difficulty = 3;  // 1–5 stars: Power needed, hours, XP
        int rarity = 3;      // 1–5 Common to Legendary: how much loot and how good; raises dispatch cost
        std::vector<RewardType> rewardTypes;
        bool firstMission = false;  // ApplyFirstMission: never stored on offers_, applied on the way out
        std::string restId;         // RestTrip::id for an R&R trip; empty = a normal contract
    };

    struct StagedItem {
        std::string plugin;
        std::uint32_t localId = 0;
        std::int32_t count = 1;
        std::string category;  // Gear / Collectables / Smithing / Alchemy / Arcane / Recipe — set when haul is built
        std::string enchPlugin;
        std::uint32_t enchLocalId = 0;  // 0 = no ExtraEnchantment
        bool critical = false;
        std::string customName;  // ExtraTextDisplayData when non-empty
    };

    struct SkillGain {
        std::string skill;
        float amount = 0.0f;
    };

    struct MemberReport {
        std::uint32_t formId = 0;
        std::string name;
        std::vector<SkillGain> skills;
        std::vector<std::string> learnedSpells;
        int levelsGained = 0;    // 0 or 1 character level from this mission
        bool wantsTalk = false;  // pendingTalks queued — talk quest / WantsWord dialogue
        // Portrait they had on when sent (portrait::FindByRev). Not recorded on older reports:
        // those show the current portrait. Recorded with rev 0: they had none.
        bool portraitRecorded = false;
        std::uint64_t portraitRev = 0;
        std::string leaveAt;    // ran out of energy: the inn's name, or "home"
        bool injured = false;
        std::string curedOf;    // R&R trip: MutId name
        std::string curedWith;  // ...and the item that did it
    };

    struct LootLine {
        std::string name;
        std::string category;
        std::int32_t count = 1;
    };

    // One packed potion / scroll / edible per follower on a mission.
    struct StagedConsumable {
        std::uint32_t memberFormId = 0;
        std::string plugin;
        std::uint32_t localId = 0;      // plugin-local id when RefOf works
        std::uint32_t formId = 0;       // runtime FormID (needed for crafted / dynamic alchemy)
        std::string name;
        float quality = 0.0f;
        float appropriateness = 0.0f;
        float power = 0.0f;
        std::string treatMut;  // R&R trips: the MutId name it is packed to cure
    };

    struct ActiveMission {
        std::string id;
        std::string offerId;
        std::string title;
        Family family = Family::Combat;
        int tier = 1;
        std::vector<std::uint32_t> memberFormIds;
        // Per member, the portrait rev at Dispatch (portrait::LatestRev). Empty until dispatched.
        std::vector<std::uint64_t> memberPortraitRevs;
        // Per member, the energy this costs them, fixed at Dispatch. Empty until then, and in older saves.
        std::vector<float> memberDrain;
        std::vector<float> memberStrain;  // how tired each left (Strain), alongside memberDrain
        float startGameDays = 0.0f;
        float endGameDays = 0.0f;
        // Total length (travel + work). Clock starts when pending clears on Dispatch.
        float durationHours = 0.0f;
        float successChance = 0.5f;
        std::int32_t goldSpent = 0;
        // Staged from the board; timers + depart start when the player hits Dispatch.
        bool pending = false;
        bool completed = false;
        bool success = false;
        bool claimed = false;
        bool recalled = false;
        std::vector<StagedItem> loot;
        std::int32_t goldLoot = 0;
        std::vector<std::string> tags;  // copied from offer at start for mutation bias
        int difficulty = 3;
        int rarity = 3;
        std::vector<RewardType> rewardTypes;
        bool haulDeposited = false;
        // Offer snapshot for pending edit / preview after the board offer is consumed.
        std::string zone;
        float requirement = 100.0f;
        float workHours = 0.0f;       // baseline on-site hours
        float oneWayHours = 0.0f;     // baseline one-way travel
        float delayOutbound = 0.0f;   // pre-rolled at activate
        float delayWork = 0.0f;
        float delayReturn = 0.0f;
        std::string setbackOutbound;
        std::string setbackWork;
        std::string setbackReturn;
        std::int32_t baseGold = 0;
        std::vector<SkillDemand> demands;
        // Packed supplies (taken from player on pack; spent on Dispatch).
        std::vector<StagedConsumable> consumables;
        // The Order's first: requirement and hours already cut (ApplyFirstMission), no setbacks.
        bool firstMission = false;
        std::string restId;  // R&R trip; empty = a normal contract
    };

    struct InjuryRecord {
        std::uint32_t formId = 0;
        float restUntilGameDays = 0.0f;
        float days = 0.0f;  // how long it takes to heal in all; 0 = from a save that didn't keep it
    };

    struct ReportEntry {
        std::string missionId;
        std::string title;
        bool success = false;
        bool claimed = false;
        float whenGameDays = 0.0f;
        std::vector<std::uint32_t> members;
        std::string summary;
        int adventureXpGain = 0;
        int adventureLevelBefore = 0;
        int adventureLevelAfter = 0;
        std::vector<MemberReport> memberDetails;
        std::vector<LootLine> loot;
        std::int32_t goldLoot = 0;
        // Contract snapshot so the archive matches the board after the offer is gone.
        std::string zone;
        Family family = Family::Combat;
        int tier = 0;
        int difficulty = 0;
        int rarity = 0;
        std::vector<RewardType> rewardTypes;
        bool recalled = false;
        std::string restId;
    };
}
