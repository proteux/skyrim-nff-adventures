#include "mission/Catalog.h"

#include "mission/Chance.h"
#include "mission/Progression.h"

#include <array>
#include <cctype>
#include <format>
#include <random>
#include <vector>

namespace nffa::mission {
    namespace {
        using AV = RE::ActorValue;
        using RT = RewardType;

        SupplyNeed Food() {
            return { 0x65C97, "Skyrim.esm", "Bread", 2, 5 };  // FoodBread
        }
        SupplyNeed Lockpicks() { return { 0xA, "Skyrim.esm", "Lockpick", 5, 8 }; }
        SupplyNeed Arrows() { return { 0x1397D, "Skyrim.esm", "Iron Arrow", 20, 1 }; }
        SupplyNeed SoulGem() { return { 0x2E4E2, "Skyrim.esm", "Petty Soul Gem", 1, 40 }; }
        SupplyNeed Ingot() { return { 0x5ACE4, "Skyrim.esm", "Iron Ingot", 2, 15 }; }

        struct SkillSpec {
            AV av;
            const char* label;
        };

        struct Archetype {
            const char* stem;
            Family family;
            std::array<SkillSpec, 3> skills;  // unused slots: av = kNone
            int skillCount;
            std::array<const char*, 3> tags;
            int tagCount;
            std::array<RT, 4> rewards;
            int rewardCount;
            bool needLockpicks = false;
            bool needArrows = false;
            bool needSoulGem = false;
            bool needIngot = false;
        };

        constexpr AV kNone = static_cast<AV>(-1);

        // ~7–8 stems per family.
        const Archetype kArchetypes[] = {
            // Combat
            { "Clear the roadside camp", Family::Combat,
                { { { AV::kOneHanded, "One-handed" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "wilderness", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Gear, RT::Experience, RT::Gold } }, 3, false, true, false, false },
            { "Hold the bridge", Family::Combat,
                { { { AV::kBlock, "Block" }, { AV::kHeavyArmor, "Heavy Armor" }, { kNone, "" } } }, 2,
                { { "wilderness", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Gear, RT::Experience, RT::Gold } }, 3, false, true, false, false },
            { "Hunt the frost troll den", Family::Combat,
                { { { AV::kTwoHanded, "Two-handed" }, { AV::kArchery, "Archery" }, { kNone, "" } } }, 2,
                { { "wilderness", "cave", "frost" } }, 3,
                { { RT::Gold, RT::Gear, RT::Crafting, RT::Gold } }, 3, false, true, false, false },
            { "Break the bandit redoubt", Family::Combat,
                { { { AV::kOneHanded, "One-handed" }, { AV::kArchery, "Archery" }, { kNone, "" } } }, 2,
                { { "wilderness", "cave", nullptr } }, 2,
                { { RT::Gold, RT::Gear, RT::Experience, RT::Gold } }, 3, false, true, false, false },
            { "Cull the giant camp", Family::Combat,
                { { { AV::kTwoHanded, "Two-handed" }, { AV::kBlock, "Block" }, { kNone, "" } } }, 2,
                { { "wilderness", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Gear, RT::Crafting, RT::Experience } }, 4, false, false, false, false },
            { "Escort the grain caravan", Family::Combat,
                { { { AV::kArchery, "Archery" }, { AV::kLightArmor, "Light Armor" }, { kNone, "" } } }, 2,
                { { "wilderness", "divine", nullptr } }, 2,
                { { RT::Gold, RT::Experience, RT::Gear, RT::Gold } }, 3, false, true, false, false },
            { "Storm the warlord's hall", Family::Combat,
                { { { AV::kOneHanded, "One-handed" }, { AV::kHeavyArmor, "Heavy Armor" }, { AV::kBlock, "Block" } } }, 3,
                { { "wilderness", "nightlife", nullptr } }, 2,
                { { RT::Gold, RT::Gear, RT::Collectables, RT::Experience } }, 4, false, false, false, false },
            { "Drive out the forsaken pack", Family::Combat,
                { { { AV::kTwoHanded, "Two-handed" }, { AV::kArchery, "Archery" }, { kNone, "" } } }, 2,
                { { "wilderness", "cave", nullptr } }, 2,
                { { RT::Gold, RT::Gear, RT::Experience, RT::Gold } }, 3, false, true, false, false },

            // Stealth
            { "Lift a merchant's purse", Family::Stealth,
                { { { AV::kPickpocket, "Pickpocket" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "nightlife", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Collectables, RT::Experience, RT::Gold } }, 3, true, false, false, false },
            { "Crack the East Empire strongbox", Family::Stealth,
                { { { AV::kSneak, "Sneak" }, { AV::kLockpicking, "Lockpicking" }, { kNone, "" } } }, 2,
                { { "nightlife", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Collectables, RT::Gear, RT::Gold } }, 3, true, false, false, false },
            { "Infiltrate the smugglers", Family::Stealth,
                { { { AV::kSneak, "Sneak" }, { AV::kPickpocket, "Pickpocket" }, { AV::kLockpicking, "Lockpicking" } } }, 3,
                { { "nightlife", "cave", nullptr } }, 2,
                { { RT::Gold, RT::Collectables, RT::Gear, RT::Experience } }, 4, true, false, false, false },
            { "Shadow the tax collector", Family::Stealth,
                { { { AV::kSneak, "Sneak" }, { AV::kPickpocket, "Pickpocket" }, { kNone, "" } } }, 2,
                { { "nightlife", "divine", nullptr } }, 2,
                { { RT::Gold, RT::Collectables, RT::Experience, RT::Gold } }, 3, true, false, false, false },
            { "Silent strike on the lookouts", Family::Stealth,
                { { { AV::kSneak, "Sneak" }, { AV::kArchery, "Archery" }, { kNone, "" } } }, 2,
                { { "wilderness", "cave", nullptr } }, 2,
                { { RT::Gold, RT::Gear, RT::Experience, RT::Gold } }, 3, false, true, false, false },
            { "Plant false papers at the docks", Family::Stealth,
                { { { AV::kSneak, "Sneak" }, { AV::kSpeech, "Speech" }, { kNone, "" } } }, 2,
                { { "nightlife", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Experience, RT::Collectables, RT::Gold } }, 3, true, false, false, false },
            { "Lift the jarl's seal", Family::Stealth,
                { { { AV::kLockpicking, "Lockpicking" }, { AV::kPickpocket, "Pickpocket" }, { kNone, "" } } }, 2,
                { { "nightlife", "divine", nullptr } }, 2,
                { { RT::Gold, RT::Collectables, RT::Gear, RT::Experience } }, 4, true, false, false, false },

            // Arcane
            { "Quiet a restless barrow", Family::Arcane,
                { { { AV::kDestruction, "Destruction" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "undead", "cave", nullptr } }, 2,
                { { RT::Crafting, RT::Experience, RT::Gold, RT::Gold } }, 3, false, false, true, false },
            { "Seal the atronach breach", Family::Arcane,
                { { { AV::kConjuration, "Conjuration" }, { AV::kAlteration, "Alteration" }, { kNone, "" } } }, 2,
                { { "daedra", "fire", nullptr } }, 2,
                { { RT::Crafting, RT::Collectables, RT::Experience, RT::Gold } }, 4, false, false, true, false },
            { "Ward the ritual circle", Family::Arcane,
                { { { AV::kRestoration, "Restoration" }, { AV::kAlteration, "Alteration" }, { kNone, "" } } }, 2,
                { { "daedra", "divine", nullptr } }, 2,
                { { RT::Crafting, RT::Experience, RT::Gold, RT::Gold } }, 3, false, false, true, false },
            { "Bind the haunted reliquary", Family::Arcane,
                { { { AV::kConjuration, "Conjuration" }, { AV::kDestruction, "Destruction" }, { kNone, "" } } }, 2,
                { { "undead", "cave", nullptr } }, 2,
                { { RT::Collectables, RT::Crafting, RT::Experience, RT::Gold } }, 3, false, false, true, false },
            { "Drain the mage-trap nexus", Family::Arcane,
                { { { AV::kDestruction, "Destruction" }, { AV::kEnchanting, "Enchanting" }, { kNone, "" } } }, 2,
                { { "daedra", "fire", nullptr } }, 2,
                { { RT::Crafting, RT::Gear, RT::Experience, RT::Gold } }, 3, false, false, true, false },
            { "Chart the ley scar", Family::Arcane,
                { { { AV::kAlteration, "Alteration" }, { AV::kIllusion, "Illusion" }, { kNone, "" } } }, 2,
                { { "wilderness", "divine", nullptr } }, 2,
                { { RT::Experience, RT::Crafting, RT::Gold, RT::Gold } }, 3, false, false, true, false },
            { "Silence the whispering idol", Family::Arcane,
                { { { AV::kIllusion, "Illusion" }, { AV::kRestoration, "Restoration" }, { AV::kDestruction, "Destruction" } } },
                3, { { "daedra", "undead", nullptr } }, 2,
                { { RT::Collectables, RT::Crafting, RT::Experience, RT::Gold } }, 4, false, false, true, false },

            // Dig / Excavation
            { "Survey a Nordic ruin", Family::Dig,
                { { { AV::kSmithing, "Smithing" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "undead", "cave", nullptr } }, 2,
                { { RT::Crafting, RT::Collectables, RT::Gold, RT::Gold } }, 3, false, false, false, true },
            { "Dwemer dig under Markarth", Family::Dig,
                { { { AV::kEnchanting, "Enchanting" }, { AV::kAlchemy, "Alchemy" }, { kNone, "" } } }, 2,
                { { "dwemer", "cave", nullptr } }, 2,
                { { RT::Crafting, RT::Collectables, RT::Gear, RT::Gold } }, 3, false, false, false, true },
            { "Recover Falmer keystones", Family::Dig,
                { { { AV::kAlchemy, "Alchemy" }, { AV::kSmithing, "Smithing" }, { kNone, "" } } }, 2,
                { { "falmer", "dwemer", "cave" } }, 3,
                { { RT::Crafting, RT::Collectables, RT::Gold, RT::Experience } }, 4, false, false, false, true },
            { "Map the barrow annex", Family::Dig,
                { { { AV::kSmithing, "Smithing" }, { AV::kAlchemy, "Alchemy" }, { kNone, "" } } }, 2,
                { { "undead", "cave", nullptr } }, 2,
                { { RT::Crafting, RT::Collectables, RT::Experience, RT::Gold } }, 3, false, false, false, true },
            { "Salvage the automaton scrap", Family::Dig,
                { { { AV::kEnchanting, "Enchanting" }, { AV::kSmithing, "Smithing" }, { kNone, "" } } }, 2,
                { { "dwemer", "cave", nullptr } }, 2,
                { { RT::Crafting, RT::Gear, RT::Collectables, RT::Gold } }, 3, false, false, false, true },
            { "Excavate the frost crypt", Family::Dig,
                { { { AV::kAlchemy, "Alchemy" }, { AV::kEnchanting, "Enchanting" }, { kNone, "" } } }, 2,
                { { "undead", "cave", "frost" } }, 3,
                { { RT::Crafting, RT::Collectables, RT::Gold, RT::Experience } }, 4, false, false, false, true },
            { "Probe the deep shaft", Family::Dig,
                { { { AV::kSmithing, "Smithing" }, { AV::kAlchemy, "Alchemy" }, { AV::kEnchanting, "Enchanting" } } }, 3,
                { { "falmer", "cave", nullptr } }, 2,
                { { RT::Crafting, RT::Collectables, RT::Gear, RT::Experience } }, 4, false, false, false, true },

            // Social
            { "Negotiate caravan passage", Family::Social,
                { { { AV::kSpeech, "Speech" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "divine", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Experience, RT::Gold, RT::Gold } }, 2, false, false, false, false },
            { "Settle the hold feud", Family::Social,
                { { { AV::kSpeech, "Speech" }, { AV::kIllusion, "Illusion" }, { kNone, "" } } }, 2,
                { { "divine", "nightlife", nullptr } }, 2,
                { { RT::Gold, RT::Experience, RT::Collectables, RT::Gold } }, 3, false, false, false, false },
            { "Broker the mercenary contract", Family::Social,
                { { { AV::kSpeech, "Speech" }, { AV::kOneHanded, "One-handed" }, { kNone, "" } } }, 2,
                { { "wilderness", "nightlife", nullptr } }, 2,
                { { RT::Gold, RT::Gear, RT::Experience, RT::Gold } }, 3, false, false, false, false },
            { "Calm the temple riot", Family::Social,
                { { { AV::kSpeech, "Speech" }, { AV::kRestoration, "Restoration" }, { kNone, "" } } }, 2,
                { { "divine", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Experience, RT::Crafting, RT::Gold } }, 3, false, false, false, false },
            { "Win the jarl's banquet wager", Family::Social,
                { { { AV::kSpeech, "Speech" }, { AV::kPickpocket, "Pickpocket" }, { kNone, "" } } }, 2,
                { { "nightlife", "divine", nullptr } }, 2,
                { { RT::Gold, RT::Collectables, RT::Experience, RT::Gold } }, 3, false, false, false, false },
            { "Recruit for the Order", Family::Social,
                { { { AV::kSpeech, "Speech" }, { AV::kLightArmor, "Light Armor" }, { kNone, "" } } }, 2,
                { { "wilderness", "divine", nullptr } }, 2,
                { { RT::Experience, RT::Gold, RT::Gear, RT::Gold } }, 3, false, false, false, false },
            { "Mediate the dockside strike", Family::Social,
                { { { AV::kSpeech, "Speech" }, { AV::kBlock, "Block" }, { kNone, "" } } }, 2,
                { { "nightlife", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Experience, RT::Collectables, RT::Gold } }, 3, false, false, false, false },
        };

        constexpr const char* kZones[] = {
            "Whiterun Hold",
            "The Pale",
            "Riften",
            "Solitude",
            "Eastmarch",
            "Winterhold",
            "The Reach",
            "Falkreath",
            "Haafingar",
            "Dawnstar",
            "Blackreach",
            "Hjaalmarch",
            "Markarth",
            "Windhelm",
            "Riverwood",
            "Ivarstead",
        };

        constexpr int kPoolSize = 12;

        int IndexOfFamily(Family f, std::mt19937& rng) {
            std::vector<int> idx;
            for (int i = 0; i < static_cast<int>(std::size(kArchetypes)); ++i) {
                if (kArchetypes[i].family == f) {
                    idx.push_back(i);
                }
            }
            if (idx.empty()) {
                return 0;
            }
            std::uniform_int_distribution<int> pick(0, static_cast<int>(idx.size()) - 1);
            return idx[pick(rng)];
        }

        Family RollFamily(std::mt19937& rng) {
            std::uniform_int_distribution<int> dist(0, 4);
            switch (dist(rng)) {
            case 1:
                return Family::Stealth;
            case 2:
                return Family::Arcane;
            case 3:
                return Family::Dig;
            case 4:
                return Family::Social;
            default:
                return Family::Combat;
            }
        }

        // Bias toward current max tier so new unlocks show up.
        int RollTier(int maxTier, std::mt19937& rng) {
            const int cap = std::clamp(maxTier, 1, 5);
            if (cap == 1) {
                return 1;
            }
            std::uniform_int_distribution<int> coin(0, 99);
            const int roll = coin(rng);
            if (roll < 45) {
                return cap;
            }
            if (roll < 75) {
                return std::max(1, cap - 1);
            }
            std::uniform_int_distribution<int> low(1, cap);
            return low(rng);
        }

        // Difficulty / rarity lightly correlated with tier.
        int RollStars(int tier, std::mt19937& rng) {
            std::uniform_int_distribution<int> jitter(-1, 1);
            const int base = std::clamp(tier + jitter(rng), 1, 5);
            std::uniform_int_distribution<int> fine(0, 1);
            return std::clamp(base + (fine(rng) ? 0 : jitter(rng)), 1, 5);
        }

        MissionOffer Compose(const Archetype& arch, const char* zone, int tier, int difficulty, int rarity,
            std::uint32_t idSalt) {
            MissionOffer o;
            o.id = std::format("{}-{:08x}", arch.stem, idSalt);
            // Keep ids filesystem/JSON safe-ish: strip spaces from stem key portion only in id.
            // Prefer short stable prefix from family+index salt — rewrite id without spaces:
            o.id.clear();
            for (const char* p = arch.stem; *p; ++p) {
                if (std::isalnum(static_cast<unsigned char>(*p))) {
                    o.id.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
                } else if (*p == ' ' || *p == '\'') {
                    // skip
                }
            }
            if (o.id.size() > 24) {
                o.id.resize(24);
            }
            o.id = std::format("{}-{:08x}", o.id, idSalt);
            // ASCII hyphen: Skyrim's notification font has no em-dash glyph (shows as a box).
            o.title = std::format("{} - {}", arch.stem, zone);
            o.zone = zone;
            o.family = arch.family;
            o.tier = tier;
            o.difficulty = difficulty;
            o.rarity = rarity;
            o.durationHours = WorkHours(tier, difficulty);
            o.requirement = RequirementFor(tier, difficulty);

            const float skillMin = SkillMinForTier(tier);
            for (int i = 0; i < arch.skillCount; ++i) {
                const float min = (i == 0) ? skillMin : std::max(20.0f, skillMin - 12.0f * static_cast<float>(i));
                o.demands.push_back(
                    { static_cast<std::uint32_t>(arch.skills[i].av), arch.skills[i].label, min });
            }

            // Tier 2+: soft tags can gate on resistances (one demand per matching tag).
            if (tier >= 2) {
                const float resistMin = ResistMinForTier(tier);
                for (int i = 0; i < arch.tagCount; ++i) {
                    if (!arch.tags[i]) {
                        continue;
                    }
                    std::uint32_t av = 0;
                    const char* label = nullptr;
                    if (!ResistDemandForTag(arch.tags[i], av, label)) {
                        continue;
                    }
                    bool already = false;
                    for (const auto& d : o.demands) {
                        if (d.actorValue == av) {
                            already = true;
                            break;
                        }
                    }
                    if (!already) {
                        o.demands.push_back({ av, label, resistMin });
                    }
                }
            }

            o.supplies.push_back(Food());
            // Scale food a bit for harder jobs.
            o.supplies.back().count = 2 + difficulty / 2;
            if (arch.needLockpicks) {
                auto s = Lockpicks();
                s.count = 5 + difficulty;
                o.supplies.push_back(s);
            }
            if (arch.needArrows) {
                auto s = Arrows();
                s.count = 20 + 5 * difficulty;
                o.supplies.push_back(s);
            }
            if (arch.needSoulGem) {
                o.supplies.push_back(SoulGem());
            }
            if (arch.needIngot) {
                auto s = Ingot();
                s.count = 1 + difficulty / 2;
                o.supplies.push_back(s);
            }

            for (int i = 0; i < arch.rewardCount; ++i) {
                o.rewardTypes.push_back(arch.rewards[i]);
            }
            for (int i = 0; i < arch.tagCount; ++i) {
                if (arch.tags[i]) {
                    o.tags.emplace_back(arch.tags[i]);
                }
            }

            const auto baseline = GoldBaseline(tier, difficulty);
            o.baseGold = static_cast<std::int32_t>(
                static_cast<float>(baseline) * RarityCostFactor(o.rarity) + 0.5f);
            return o;
        }
    }

    const char* FamilyName(Family f) {
        switch (f) {
        case Family::Stealth:
            return "Stealth";
        case Family::Arcane:
            return "Arcane";
        case Family::Dig:
            return "Excavation";
        case Family::Social:
            return "Social";
        default:
            return "Combat";
        }
    }

    std::vector<MissionOffer> BuildPool(int orderRank, std::uint32_t seed) {
        const int maxTier = MaxTier(orderRank);
        std::mt19937 rng(seed);

        std::vector<MissionOffer> pool;
        pool.reserve(kPoolSize);

        std::uniform_int_distribution<int> zonePick(0, static_cast<int>(std::size(kZones)) - 1);

        for (int i = 0; i < kPoolSize; ++i) {
            const Family fam = RollFamily(rng);
            const int archIdx = IndexOfFamily(fam, rng);
            const auto& arch = kArchetypes[archIdx];
            const char* zone = kZones[zonePick(rng)];
            const int tier = RollTier(maxTier, rng);
            const int difficulty = RollStars(tier, rng);
            const int rarity = RollStars(tier, rng);
            const std::uint32_t salt =
                seed ^ static_cast<std::uint32_t>(i * 2654435761u) ^ static_cast<std::uint32_t>(archIdx << 8);
            pool.push_back(Compose(arch, zone, tier, difficulty, rarity, salt));
        }
        return pool;
    }
}
