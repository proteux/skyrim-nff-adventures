#include "mission/Scoring.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <mutex>
#include <sstream>

namespace nffa::mission {
    namespace {
        std::mutex g_scoringMx;
        std::shared_ptr<const Scoring> g_scoring = std::make_shared<const Scoring>();

        class Section {
        public:
            Section(const nlohmann::json& root, const char* name, std::vector<std::string>& warnings) :
                name_(name), warnings_(warnings) {
                if (const auto it = root.find(name); it != root.end() && it->is_object()) {
                    node_ = &*it;
                } else {
                    warnings_.push_back(name_ + ": missing, using defaults");
                }
            }

            void Read(const char* key, float& out, bool positive = false) {
                if (!node_) {
                    return;
                }
                const auto it = node_->find(key);
                if (it == node_->end() || !Valid(*it, positive)) {
                    warnings_.push_back(name_ + "." + key + ": missing or invalid, using default");
                    return;
                }
                out = it->get<float>();
            }

            template <std::size_t N>
            void Read(const char* key, std::array<float, N>& out, bool positive = true) {
                if (!node_) {
                    return;
                }
                const auto it = node_->find(key);
                bool ok = it != node_->end() && it->is_array() && it->size() == N;
                for (std::size_t i = 0; ok && i < N; ++i) {
                    ok = Valid((*it)[i], positive);
                }
                if (!ok) {
                    warnings_.push_back(name_ + "." + key + ": needs " + std::to_string(N) +
                                        (positive ? " positive numbers" : " numbers of 0 or more") + ", using default");
                    return;
                }
                for (std::size_t i = 0; i < N; ++i) {
                    out[i] = (*it)[i].template get<float>();
                }
            }

            const nlohmann::json& Node() const {
                static const nlohmann::json kEmpty = nlohmann::json::object();
                return node_ ? *node_ : kEmpty;
            }

        private:
            static bool Valid(const nlohmann::json& v, bool positive) {
                if (!v.is_number()) {
                    return false;
                }
                const float f = v.get<float>();
                return std::isfinite(f) && (positive ? f > 0.0f : f >= 0.0f);
            }

            std::string name_;
            std::vector<std::string>& warnings_;
            const nlohmann::json* node_ = nullptr;
        };
    }

    Scoring ParseScoring(std::string_view json, std::vector<std::string>& warnings) {
        Scoring s;
        const auto root = nlohmann::json::parse(json, nullptr, false, true);
        if (!root.is_object()) {
            warnings.emplace_back("not valid JSON, using defaults");
            return s;
        }
        Section power(root, "power", warnings);
        power.Read("perLevel", s.power.perLevel);
        power.Read("perSkillPoint", s.power.perSkillPoint);
        power.Read("gear", s.power.gear);
        power.Read("spells", s.power.spells);

        Section gear(root, "gear", warnings);
        gear.Read("perGold", s.gear.perGold);
        gear.Read("clothingFloor", s.gear.clothingFloor);
        gear.Read("staffBase", s.gear.staffBase);
        gear.Read("staffPerGold", s.gear.staffPerGold);
        gear.Read("enchantBase", s.gear.enchantBase);
        gear.Read("enchantPerMagnitude", s.gear.enchantPerMagnitude);
        gear.Read("enchantCap", s.gear.enchantCap);
        gear.Read("temperPerStep", s.gear.temperPerStep);
        gear.Read("temperMaxSteps", s.gear.temperMaxSteps);
        gear.Read("unsuited", s.gear.unsuited);
        gear.Read("lightArmor", s.gear.lightArmor, true);
        gear.Read("twoHanded", s.gear.twoHanded, true);
        gear.Read("offHand", s.gear.offHand);
        gear.Read("clothPerMagicSkill", s.gear.clothPerMagicSkill);
        if (s.gear.unsuited > 1.0f) {
            warnings.emplace_back("gear.unsuited: must be at most 1, using default");
            s.gear.unsuited = GearScoring{}.unsuited;
        }
        if (s.gear.offHand > 1.0f) {
            warnings.emplace_back("gear.offHand: must be at most 1, using default");
            s.gear.offHand = GearScoring{}.offHand;
        }

        Section spells(root, "spells", warnings);
        spells.Read("novice", s.spells.novice);
        spells.Read("apprentice", s.spells.apprentice);
        spells.Read("adept", s.spells.adept);
        spells.Read("expert", s.spells.expert);
        spells.Read("master", s.spells.master);
        spells.Read("slots", s.spells.slots, true);
        Section schools(spells.Node(), "schools", warnings);
        constexpr std::array kFamilies{ "Combat", "Stealth", "Arcane", "Excavation", "Social" };
        for (std::size_t i = 0; i < kFamilies.size(); ++i) {
            schools.Read(kFamilies[i], s.spells.schools[i], false);
        }

        Section team(root, "team", warnings);
        team.Read("mixedSpecialties", s.team.mixedSpecialties);
        team.Read("unmetRequirementCost", s.team.unmetRequirementCost);

        Section odds(root, "odds", warnings);
        odds.Read("min", s.odds.min);
        odds.Read("max", s.odds.max);
        if (s.odds.min >= s.odds.max || s.odds.max > 100.0f) {
            warnings.emplace_back("odds: min must be below max, and max at most 100; using defaults for both");
            s.odds.min = OddsScoring{}.min;
            s.odds.max = OddsScoring{}.max;
        }

        Section mission(root, "mission", warnings);
        mission.Read("tiers", s.mission.tiers);
        mission.Read("perStar", s.mission.perStar);
        mission.Read("durationScale", s.mission.durationScale, true);

        Section loot(root, "loot", warnings);
        loot.Read("kits", s.loot.kits);
        loot.Read("haulShare", s.loot.haulShare, true);
        loot.Read("minPieces", s.loot.minPieces, true);
        loot.Read("maxPieces", s.loot.maxPieces, true);
        loot.Read("randomPieces", s.loot.randomPieces, false);
        loot.Read("randomFloor", s.loot.randomFloor);
        loot.Read("spread", s.loot.spread, true);
        loot.Read("gold", s.loot.gold);
        loot.Read("materialShare", s.loot.materialShare);
        loot.Read("valueScale", s.loot.valueScale, true);
        loot.Read("trainingScale", s.loot.trainingScale);
        loot.Read("rarityAmount", s.loot.rarityAmount);
        loot.Read("rarityKit", s.loot.rarityKit);
        loot.Read("rarityRelic", s.loot.rarityRelic, false);

        Section stamina(root, "stamina", warnings);
        stamina.Read("tierDrain", s.stamina.tierDrain, false);
        stamina.Read("drainScale", s.stamina.drainScale);
        stamina.Read("regenPerDay", s.stamina.regenPerDay, true);
        stamina.Read("leaveDays", s.stamina.leaveDays, true);
        stamina.Read("boonPercent", s.stamina.boonPercent, false);
        stamina.Read("boonMissions", s.stamina.boonMissions);
        stamina.Read("tiredBelow", s.stamina.tiredBelow);
        stamina.Read("tiredInjury", s.stamina.tiredInjury);
        stamina.Read("tiredChange", s.stamina.tiredChange);
        return s;
    }

    std::shared_ptr<const Scoring> CurrentScoring() {
        std::lock_guard lock(g_scoringMx);
        return g_scoring;
    }

    void LoadScoringFile(const std::filesystem::path& path, std::vector<std::string>& warnings) {
        auto next = std::make_shared<Scoring>();
        if (std::ifstream in(path, std::ios::binary); in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            *next = ParseScoring(ss.str(), warnings);
        } else {
            warnings.push_back("could not open " + path.string() + ", using defaults");
        }
        std::lock_guard lock(g_scoringMx);
        g_scoring = std::move(next);
    }
}
