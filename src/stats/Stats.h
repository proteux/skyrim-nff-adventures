#pragma once

#include "mission/Types.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

// Permanent history for future achievements. Recorded silently; see doc/STATS.md.
// Counter and field names live in players' saves: add new ones, never rename or reuse one.
namespace nffa::stats {
    struct Counter {
        double n = 0.0;
        float first = 0.0f;  // game days
        float last = 0.0f;
    };
    using Counters = std::map<std::string, Counter>;

    struct MemberRecord {
        std::string key;  // FormRef::key(); empty for followers with no plugin of their own
        std::string name;
        int level = 0;  // after the mission
        bool injured = false;
        int levelsGained = 0;
        float xp = -1.0f;  // points toward character levels; -1 = unknown
        std::map<std::string, float> skills;
        std::vector<std::string> spells;
        std::vector<std::string> traits;  // gained on this mission
    };

    struct BondChange {
        std::string a;
        std::string b;
        std::string from;
        std::string to;
        int level = 0;
    };

    inline constexpr const char* kSuccess = "success";
    inline constexpr const char* kFailure = "failure";
    inline constexpr const char* kRecalled = "recalled";

    struct MissionRecord {
        std::string id;
        std::string title;
        std::string zone;
        std::string family;
        int tier = 0;  // 0 = unknown
        int difficulty = 0;
        int rarity = 0;
        std::vector<std::string> tags;
        std::string outcome;
        float chance = -1.0f;   // percent; -1 = unknown
        float started = -1.0f;  // game days; -1 = unknown
        float ended = 0.0f;
        float delayHours = 0.0f;
        std::vector<std::string> setbacks;
        int goldSpent = 0;
        int goldRefunded = 0;
        int goldLoot = 0;  // coin in the haul, after gambling
        int goldGambled = 0;
        int goldSold = 0;  // what Sera paid for the unwanted items
        int xp = 0;        // adventure XP
        int orderLevel = 0;
        bool claimed = false;
        std::map<std::string, int> loot;       // category -> items
        std::map<std::string, int> lootValue;  // category -> gold value; empty = unknown
        std::vector<std::string> relics;
        int supplies = 0;
        std::vector<MemberRecord> members;
        std::vector<BondChange> bonds;
        bool forced = false;           // debug force-complete: kept, but never counted
        bool customTraitOdds = false;  // trait chance or weights changed in Config
        bool backfilled = false;       // rebuilt from an old report
    };

    struct Stats {
        float since = 0.0f;  // game day tracking began; 0 = whole playthrough
        int winsBefore = 0;  // wins already in the save when tracking began, backfilled ones included
        std::vector<MissionRecord> missions;
        Counters totals;
        std::map<std::string, Counters> followers;  // FormRef key -> counters
    };

    // "Heavy Armor" / "One-handed" -> "HeavyArmor" / "OneHanded".
    std::string KeyPart(std::string_view label);

    // Adds to the Order total, and to the follower when followerKey is set.
    void Count(Stats& s, const std::string& followerKey, const std::string& name, float now, double amount = 1.0);

    // 0 when never counted. Empty followerKey = Order total.
    double Value(const Stats& s, const std::string& followerKey, const std::string& name);

    // Appends the record and updates every counter that follows from it.
    void RecordMission(Stats& s, MissionRecord rec);

    // The player collected this mission's haul; sold = gold paid for leftover items.
    void SettleHaul(Stats& s, const std::string& missionId, int goldLoot, int sold, float now);

    // First load of a save from before stats: rebuild what the saved reports still know.
    // heldTraits: follower key -> traits they already have.
    void Backfill(Stats& s, const std::vector<mission::ReportEntry>& reports, int wins, float now,
        const std::function<std::string(std::uint32_t formId)>& keyOf,
        const std::map<std::string, std::vector<std::string>>& heldTraits);

    nlohmann::json StatsToJson(const Stats& s);
    // Never throws: anything malformed is skipped, so it can't block the rest of a save.
    Stats StatsFromJson(const nlohmann::json& j);

    // For the board's debug view: every counter, and the newest maxMissions records, newest first.
    nlohmann::json DebugJson(const Stats& s, std::size_t maxMissions = 100);

    // One line for the log.
    std::string Summary(const Stats& s);
}
