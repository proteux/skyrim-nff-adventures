#include "stats/Stats.h"

#include "mission/Catalog.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <type_traits>

namespace nffa::stats {
    namespace {
        using Json = nlohmann::json;

        void CountTiered(Stats& s, const std::string& followerKey, const std::string& name, int tier, float now,
            double amount = 1.0) {
            Count(s, followerKey, name, now, amount);
            if (tier > 0) {
                Count(s, followerKey, std::format("{}.t{}", name, tier), now, amount);
            }
        }

        void AddTo(Counters& counters, const std::string& name, float now, double amount) {
            auto [it, fresh] = counters.try_emplace(name);
            auto& c = it->second;
            c.n += amount;
            c.first = fresh ? now : std::min(c.first, now);
            c.last = fresh ? now : std::max(c.last, now);
        }

        const char* OutcomeCounter(const std::string& outcome) {
            if (outcome == kSuccess) {
                return "missionsWon";
            }
            return outcome == kRecalled ? "missionsRecalled" : "missionsLost";
        }

        // Readers that fall back instead of throwing on a missing key or wrong type.
        const Json* Find(const Json& j, const char* key) {
            if (!j.is_object()) {
                return nullptr;
            }
            const auto it = j.find(key);
            return it == j.end() ? nullptr : &*it;
        }

        void Read(const Json& j, const char* key, std::string& out) {
            if (const auto* v = Find(j, key); v && v->is_string()) {
                out = v->get<std::string>();
            }
        }

        void Read(const Json& j, const char* key, bool& out) {
            if (const auto* v = Find(j, key); v && v->is_boolean()) {
                out = v->get<bool>();
            }
        }

        template <class T>
            requires(std::is_arithmetic_v<T> && !std::is_same_v<T, bool>)
        void Read(const Json& j, const char* key, T& out) {
            if (const auto* v = Find(j, key); v && v->is_number()) {
                out = v->get<T>();
            }
        }

        void Read(const Json& j, const char* key, std::vector<std::string>& out) {
            if (const auto* v = Find(j, key); v && v->is_array()) {
                for (const auto& e : *v) {
                    if (e.is_string()) {
                        out.push_back(e.get<std::string>());
                    }
                }
            }
        }

        template <class T>
        void Read(const Json& j, const char* key, std::map<std::string, T>& out) {
            if (const auto* v = Find(j, key); v && v->is_object()) {
                for (const auto& [name, e] : v->items()) {
                    if (e.is_number()) {
                        out[name] = e.template get<T>();
                    }
                }
            }
        }

        Json CountersToJson(const Counters& counters) {
            auto j = Json::object();
            for (const auto& [name, c] : counters) {
                j[name] = { c.n, c.first, c.last };
            }
            return j;
        }

        Counters CountersFromJson(const Json* j) {
            Counters out;
            if (!j || !j->is_object()) {
                return out;
            }
            for (const auto& [name, e] : j->items()) {
                if (e.is_array() && e.size() >= 3 && e[0].is_number() && e[1].is_number() && e[2].is_number()) {
                    out[name] = { e[0].get<double>(), e[1].get<float>(), e[2].get<float>() };
                }
            }
            return out;
        }

        Json MemberToJson(const MemberRecord& m) {
            return { { "key", m.key }, { "name", m.name }, { "level", m.level }, { "injured", m.injured },
                { "levelsGained", m.levelsGained }, { "xp", m.xp }, { "skills", m.skills }, { "spells", m.spells },
                { "traits", m.traits } };
        }

        MemberRecord MemberFromJson(const Json& j) {
            MemberRecord m;
            Read(j, "key", m.key);
            Read(j, "name", m.name);
            Read(j, "level", m.level);
            Read(j, "injured", m.injured);
            Read(j, "levelsGained", m.levelsGained);
            Read(j, "xp", m.xp);
            Read(j, "skills", m.skills);
            Read(j, "spells", m.spells);
            Read(j, "traits", m.traits);
            return m;
        }

        Json MissionToJson(const MissionRecord& r) {
            auto members = Json::array();
            for (const auto& m : r.members) {
                members.push_back(MemberToJson(m));
            }
            auto bonds = Json::array();
            for (const auto& b : r.bonds) {
                bonds.push_back(
                    { { "a", b.a }, { "b", b.b }, { "from", b.from }, { "to", b.to }, { "level", b.level } });
            }
            return { { "id", r.id }, { "title", r.title }, { "zone", r.zone }, { "family", r.family },
                { "tier", r.tier }, { "difficulty", r.difficulty }, { "rarity", r.rarity }, { "tags", r.tags },
                { "outcome", r.outcome }, { "chance", r.chance }, { "started", r.started }, { "ended", r.ended },
                { "delayHours", r.delayHours }, { "setbacks", r.setbacks }, { "goldSpent", r.goldSpent },
                { "goldRefunded", r.goldRefunded }, { "goldLoot", r.goldLoot }, { "goldGambled", r.goldGambled },
                { "goldSold", r.goldSold }, { "xp", r.xp }, { "orderLevel", r.orderLevel }, { "claimed", r.claimed },
                { "loot", r.loot }, { "lootValue", r.lootValue }, { "relics", r.relics }, { "supplies", r.supplies },
                { "members", std::move(members) }, { "bonds", std::move(bonds) }, { "forced", r.forced },
                { "customTraitOdds", r.customTraitOdds }, { "backfilled", r.backfilled } };
        }

        MissionRecord MissionFromJson(const Json& j) {
            MissionRecord r;
            Read(j, "id", r.id);
            Read(j, "title", r.title);
            Read(j, "zone", r.zone);
            Read(j, "family", r.family);
            Read(j, "tier", r.tier);
            Read(j, "difficulty", r.difficulty);
            Read(j, "rarity", r.rarity);
            Read(j, "tags", r.tags);
            Read(j, "outcome", r.outcome);
            Read(j, "chance", r.chance);
            Read(j, "started", r.started);
            Read(j, "ended", r.ended);
            Read(j, "delayHours", r.delayHours);
            Read(j, "setbacks", r.setbacks);
            Read(j, "goldSpent", r.goldSpent);
            Read(j, "goldRefunded", r.goldRefunded);
            Read(j, "goldLoot", r.goldLoot);
            Read(j, "goldGambled", r.goldGambled);
            Read(j, "goldSold", r.goldSold);
            Read(j, "xp", r.xp);
            Read(j, "orderLevel", r.orderLevel);
            Read(j, "claimed", r.claimed);
            Read(j, "loot", r.loot);
            Read(j, "lootValue", r.lootValue);
            Read(j, "relics", r.relics);
            Read(j, "supplies", r.supplies);
            if (const auto* members = Find(j, "members"); members && members->is_array()) {
                for (const auto& m : *members) {
                    if (m.is_object()) {
                        r.members.push_back(MemberFromJson(m));
                    }
                }
            }
            if (const auto* bonds = Find(j, "bonds"); bonds && bonds->is_array()) {
                for (const auto& e : *bonds) {
                    if (!e.is_object()) {
                        continue;
                    }
                    BondChange b;
                    Read(e, "a", b.a);
                    Read(e, "b", b.b);
                    Read(e, "from", b.from);
                    Read(e, "to", b.to);
                    Read(e, "level", b.level);
                    r.bonds.push_back(std::move(b));
                }
            }
            Read(j, "forced", r.forced);
            Read(j, "customTraitOdds", r.customTraitOdds);
            Read(j, "backfilled", r.backfilled);
            return r;
        }
    }

    std::string KeyPart(std::string_view label) {
        std::string out;
        bool upper = true;
        for (unsigned char c : label) {
            if (!std::isalnum(c)) {
                upper = true;
                continue;
            }
            out.push_back(static_cast<char>(upper ? std::toupper(c) : c));
            upper = false;
        }
        return out;
    }

    void Count(Stats& s, const std::string& followerKey, const std::string& name, float now, double amount) {
        if (name.empty() || amount == 0.0 || !std::isfinite(amount)) {
            return;
        }
        AddTo(s.totals, name, now, amount);
        if (!followerKey.empty()) {
            AddTo(s.followers[followerKey], name, now, amount);
        }
    }

    double Value(const Stats& s, const std::string& followerKey, const std::string& name) {
        const Counters* counters = &s.totals;
        if (!followerKey.empty()) {
            const auto f = s.followers.find(followerKey);
            if (f == s.followers.end()) {
                return 0.0;
            }
            counters = &f->second;
        }
        const auto it = counters->find(name);
        return it == counters->end() ? 0.0 : it->second.n;
    }

    void RecordMission(Stats& s, MissionRecord rec) {
        if (!rec.forced) {
            const float now = rec.ended;
            const std::string outcome = OutcomeCounter(rec.outcome);
            CountTiered(s, {}, outcome, rec.tier, now);
            CountTiered(s, {}, "goldSpent", rec.tier, now, rec.goldSpent);
            Count(s, {}, "goldRefunded", now, rec.goldRefunded);
            Count(s, {}, "goldGambled", now, rec.goldGambled);
            Count(s, {}, "suppliesUsed", now, rec.supplies);
            CountTiered(s, {}, "relicsFound", rec.tier, now, static_cast<double>(rec.relics.size()));
            for (const auto& [category, value] : rec.lootValue) {
                Count(s, {}, "lootValue", now, value);
                Count(s, {}, "lootValue." + KeyPart(category), now, value);
            }
            for (const auto& m : rec.members) {
                if (!m.key.empty()) {
                    // The Order's mission total went up once above; this is the member's own.
                    auto& own = s.followers[m.key];
                    AddTo(own, outcome, now, 1.0);
                    if (rec.tier > 0) {
                        AddTo(own, std::format("{}.t{}", outcome, rec.tier), now, 1.0);
                    }
                }
                for (const auto& [skill, amount] : m.skills) {
                    Count(s, m.key, "skillLevels", now, amount);
                    Count(s, m.key, "skillLevels." + KeyPart(skill), now, amount);
                }
                if (m.xp > 0.0f) {
                    Count(s, m.key, "followerXp", now, m.xp);
                }
                Count(s, m.key, "followerLevels", now, m.levelsGained);
                Count(s, m.key, "spellsLearned", now, static_cast<double>(m.spells.size()));
                Count(s, m.key, "injuries", now, m.injured ? 1.0 : 0.0);
                for (const auto& trait : m.traits) {
                    Count(s, m.key, "trait." + trait, now);
                }
            }
        }
        s.missions.push_back(std::move(rec));
    }

    void SettleHaul(Stats& s, const std::string& missionId, int goldLoot, int sold, float now) {
        const auto rec = std::find_if(s.missions.rbegin(), s.missions.rend(),
            [&](const MissionRecord& r) { return r.id == missionId; });
        int tier = 0;
        if (rec != s.missions.rend()) {
            if (rec->claimed) {
                return;
            }
            rec->claimed = true;
            rec->goldSold = sold;
            if (rec->forced) {
                return;
            }
            tier = rec->tier;
        }
        Count(s, {}, "haulsSettled", now);
        CountTiered(s, {}, "goldEarned", tier, now, static_cast<double>(goldLoot) + sold);
    }

    void Backfill(Stats& s, const std::vector<mission::ReportEntry>& reports, int wins, float now,
        const std::function<std::string(std::uint32_t formId)>& keyOf,
        const std::map<std::string, std::vector<std::string>>& heldTraits) {
        s = {};
        s.winsBefore = wins;
        s.since = now;
        for (const auto& r : reports) {
            s.since = std::max(s.since, r.whenGameDays);
        }
        for (const auto& r : reports) {
            if (r.recalled && r.summary.starts_with("Cancelled")) {
                Count(s, {}, "missionsCancelled", r.whenGameDays);
                continue;
            }
            MissionRecord rec;
            rec.backfilled = true;
            rec.id = r.missionId;
            rec.title = r.title;
            rec.zone = r.zone;
            rec.tier = r.tier;
            if (r.tier > 0) {  // reports from before contract snapshots have no family either
                rec.family = mission::FamilyName(r.family);
            }
            rec.difficulty = r.difficulty;
            rec.rarity = r.rarity;
            rec.outcome = r.recalled ? kRecalled : r.success ? kSuccess : kFailure;
            rec.ended = r.whenGameDays;
            rec.goldLoot = r.goldLoot;
            rec.xp = r.adventureXpGain;
            rec.orderLevel = r.adventureLevelAfter;
            rec.claimed = r.claimed;
            for (const auto& line : r.loot) {
                // Reports file relics under their own heading; they are always enchanted gear.
                if (line.category == "Critical Success") {
                    rec.relics.push_back(line.name);
                    rec.loot["Gear"] += line.count;
                } else {
                    rec.loot[line.category] += line.count;
                }
            }
            for (const auto id : r.members) {
                MemberRecord m;
                m.key = keyOf(id);
                for (const auto& d : r.memberDetails) {
                    if (d.formId != id) {
                        continue;
                    }
                    m.name = d.name;
                    m.levelsGained = d.levelsGained;
                    m.spells = d.learnedSpells;
                    for (const auto& g : d.skills) {
                        m.skills[g.skill] += g.amount;
                    }
                    break;
                }
                rec.members.push_back(std::move(m));
            }
            RecordMission(s, std::move(rec));
        }
        for (const auto& [key, traits] : heldTraits) {
            for (const auto& trait : traits) {
                Count(s, key, "trait." + trait, s.since);
            }
        }
    }

    Json StatsToJson(const Stats& s) {
        auto missions = Json::array();
        for (const auto& r : s.missions) {
            missions.push_back(MissionToJson(r));
        }
        auto followers = Json::object();
        for (const auto& [key, counters] : s.followers) {
            followers[key] = CountersToJson(counters);
        }
        return { { "since", s.since }, { "winsBefore", s.winsBefore }, { "missions", std::move(missions) },
            { "totals", CountersToJson(s.totals) }, { "followers", std::move(followers) } };
    }

    Stats StatsFromJson(const Json& j) {
        Stats s;
        Read(j, "since", s.since);
        Read(j, "winsBefore", s.winsBefore);
        if (const auto* missions = Find(j, "missions"); missions && missions->is_array()) {
            for (const auto& m : *missions) {
                if (m.is_object()) {
                    s.missions.push_back(MissionFromJson(m));
                }
            }
        }
        s.totals = CountersFromJson(Find(j, "totals"));
        if (const auto* followers = Find(j, "followers"); followers && followers->is_object()) {
            for (const auto& [key, counters] : followers->items()) {
                s.followers[key] = CountersFromJson(&counters);
            }
        }
        return s;
    }

    Json DebugJson(const Stats& s, std::size_t maxMissions) {
        auto missions = Json::array();
        for (auto it = s.missions.rbegin(); it != s.missions.rend() && missions.size() < maxMissions; ++it) {
            missions.push_back(MissionToJson(*it));
        }
        auto followers = Json::object();
        for (const auto& [key, counters] : s.followers) {
            followers[key] = CountersToJson(counters);
        }
        return { { "since", s.since }, { "winsBefore", s.winsBefore }, { "missionCount", s.missions.size() },
            { "missions", std::move(missions) }, { "totals", CountersToJson(s.totals) },
            { "followers", std::move(followers) } };
    }

    std::string Summary(const Stats& s) {
        const auto v = [&](const char* name) { return Value(s, {}, name); };
        const auto backfilled = std::count_if(
            s.missions.begin(), s.missions.end(), [](const MissionRecord& r) { return r.backfilled; });
        double traits = 0.0;
        for (const auto& [name, c] : s.totals) {
            if (name.starts_with("trait.")) {
                traits += c.n;
            }
        }
        return std::format("{} missions on record ({} backfilled): {:.0f} won, {:.0f} lost, {:.0f} recalled; "
                           "loot value {:.0f}, gold earned {:.0f}, skill levels {:.1f}, follower XP {:.1f}, "
                           "traits {:.0f}, followers {}",
            s.missions.size(), backfilled, v("missionsWon"), v("missionsLost"), v("missionsRecalled"), v("lootValue"),
            v("goldEarned"), v("skillLevels"), v("followerXp"), traits, s.followers.size());
    }
}
