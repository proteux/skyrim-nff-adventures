#include "mission/Catalog.h"

#include "mission/SkillFocus.h"

#include "mission/Chance.h"
#include "mission/Progression.h"

#include <array>
#include <cctype>
#include <format>
#include <random>
#include <vector>

namespace nffa::mission {
    namespace {
        using RT = RewardType;

        struct SkillSpec {
            std::uint32_t av;
            const char* label;
        };

        struct Archetype {
            const char* stem;
            Family family;
            std::array<SkillSpec, 3> skills;  // unused slots: av = kNone
            int skillCount;
            std::array<const char*, 3> tags;
            int tagCount;
            std::array<RT, 2> rewards;  // primary, secondary — board card shows both
        };

        constexpr std::uint32_t kNone = static_cast<std::uint32_t>(-1);

        // ~7–8 stems per family. Rewards are always primary + secondary.
        const Archetype kArchetypes[] = {
            // Combat
            { "Clear the roadside camp", Family::Combat,
                { { { kAvOneHanded, "One-handed" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "wilderness", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Gear } } },
            { "Hold the bridge", Family::Combat,
                { { { kAvBlock, "Block" }, { kAvHeavyArmor, "Heavy Armor" }, { kNone, "" } } }, 2,
                { { "wilderness", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Gear } } },
            { "Hunt the frost troll den", Family::Combat,
                { { { kAvTwoHanded, "Two-handed" }, { kAvArchery, "Archery" }, { kNone, "" } } }, 2,
                { { "wilderness", "cave", "frost" } }, 3,
                { { RT::Gold, RT::Smithing } } },
            { "Break the bandit redoubt", Family::Combat,
                { { { kAvOneHanded, "One-handed" }, { kAvArchery, "Archery" }, { kNone, "" } } }, 2,
                { { "wilderness", "cave", nullptr } }, 2,
                { { RT::Gold, RT::Gear } } },
            { "Cull the giant camp", Family::Combat,
                { { { kAvTwoHanded, "Two-handed" }, { kAvBlock, "Block" }, { kNone, "" } } }, 2,
                { { "wilderness", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Smithing } } },
            { "Escort the grain caravan", Family::Combat,
                { { { kAvArchery, "Archery" }, { kAvLightArmor, "Light Armor" }, { kNone, "" } } }, 2,
                { { "wilderness", "divine", nullptr } }, 2,
                { { RT::Gold, RT::Experience } } },
            { "Storm the warlord's hall", Family::Combat,
                { { { kAvOneHanded, "One-handed" }, { kAvHeavyArmor, "Heavy Armor" }, { kAvBlock, "Block" } } }, 3,
                { { "wilderness", "nightlife", nullptr } }, 2,
                { { RT::Gear, RT::Collectables } } },
            { "Drive out the forsaken pack", Family::Combat,
                { { { kAvTwoHanded, "Two-handed" }, { kAvArchery, "Archery" }, { kNone, "" } } }, 2,
                { { "wilderness", "cave", nullptr } }, 2,
                { { RT::Gold, RT::Gear } } },

            // Stealth
            { "Lift a merchant's purse", Family::Stealth,
                { { { kAvPickpocket, "Pickpocket" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "nightlife", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Collectables } } },
            { "Crack the East Empire strongbox", Family::Stealth,
                { { { kAvSneak, "Sneak" }, { kAvLockpicking, "Lockpicking" }, { kNone, "" } } }, 2,
                { { "nightlife", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Collectables } } },
            { "Infiltrate the smugglers", Family::Stealth,
                { { { kAvSneak, "Sneak" }, { kAvPickpocket, "Pickpocket" }, { kAvLockpicking, "Lockpicking" } } }, 3,
                { { "nightlife", "cave", nullptr } }, 2,
                { { RT::Gold, RT::Gear } } },
            { "Shadow the tax collector", Family::Stealth,
                { { { kAvSneak, "Sneak" }, { kAvPickpocket, "Pickpocket" }, { kNone, "" } } }, 2,
                { { "nightlife", "divine", nullptr } }, 2,
                { { RT::Gold, RT::Collectables } } },
            { "Silent strike on the lookouts", Family::Stealth,
                { { { kAvSneak, "Sneak" }, { kAvArchery, "Archery" }, { kNone, "" } } }, 2,
                { { "wilderness", "cave", nullptr } }, 2,
                { { RT::Gold, RT::Gear } } },
            { "Plant false papers at the docks", Family::Stealth,
                { { { kAvSneak, "Sneak" }, { kAvSpeech, "Speech" }, { kNone, "" } } }, 2,
                { { "nightlife", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Experience } } },
            { "Lift the jarl's seal", Family::Stealth,
                { { { kAvLockpicking, "Lockpicking" }, { kAvPickpocket, "Pickpocket" }, { kNone, "" } } }, 2,
                { { "nightlife", "divine", nullptr } }, 2,
                { { RT::Collectables, RT::Gear } } },

            // Arcane — soul gems / alchemy / museum finds
            { "Quiet a restless barrow", Family::Arcane,
                { { { kAvDestruction, "Destruction" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "undead", "cave", nullptr } }, 2,
                { { RT::Arcane, RT::Experience } } },
            { "Seal the atronach breach", Family::Arcane,
                { { { kAvConjuration, "Conjuration" }, { kAvAlteration, "Alteration" }, { kNone, "" } } }, 2,
                { { "daedra", "fire", nullptr } }, 2,
                { { RT::Arcane, RT::Collectables } } },
            { "Ward the ritual circle", Family::Arcane,
                { { { kAvRestoration, "Restoration" }, { kAvAlteration, "Alteration" }, { kNone, "" } } }, 2,
                { { "daedra", "divine", nullptr } }, 2,
                { { RT::Arcane, RT::Alchemy } } },
            { "Bind the haunted reliquary", Family::Arcane,
                { { { kAvConjuration, "Conjuration" }, { kAvDestruction, "Destruction" }, { kNone, "" } } }, 2,
                { { "undead", "cave", nullptr } }, 2,
                { { RT::Collectables, RT::Arcane } } },
            { "Drain the mage-trap nexus", Family::Arcane,
                { { { kAvDestruction, "Destruction" }, { kAvEnchanting, "Enchanting" }, { kNone, "" } } }, 2,
                { { "daedra", "fire", nullptr } }, 2,
                { { RT::Arcane, RT::Gear } } },
            { "Chart the ley scar", Family::Arcane,
                { { { kAvAlteration, "Alteration" }, { kAvIllusion, "Illusion" }, { kNone, "" } } }, 2,
                { { "wilderness", "divine", nullptr } }, 2,
                { { RT::Experience, RT::Alchemy } } },
            { "Silence the whispering idol", Family::Arcane,
                { { { kAvIllusion, "Illusion" }, { kAvRestoration, "Restoration" }, { kAvDestruction, "Destruction" } } },
                3, { { "daedra", "undead", nullptr } }, 2,
                { { RT::Collectables, RT::Arcane } } },

            // Dig / Excavation — smithing mats + museum collectables; themed alchemy/gear outliers
            { "Survey a Nordic ruin", Family::Dig,
                { { { kAvSmithing, "Smithing" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "undead", "cave", nullptr } }, 2,
                { { RT::Smithing, RT::Collectables } } },
            { "Dwemer dig under Markarth", Family::Dig,
                { { { kAvEnchanting, "Enchanting" }, { kAvAlchemy, "Alchemy" }, { kNone, "" } } }, 2,
                { { "dwemer", "cave", nullptr } }, 2,
                { { RT::Smithing, RT::Collectables } } },
            { "Recover Falmer keystones", Family::Dig,
                { { { kAvAlchemy, "Alchemy" }, { kAvSmithing, "Smithing" }, { kNone, "" } } }, 2,
                { { "falmer", "dwemer", "cave" } }, 3,
                { { RT::Alchemy, RT::Collectables } } },
            { "Map the barrow annex", Family::Dig,
                { { { kAvSmithing, "Smithing" }, { kAvAlchemy, "Alchemy" }, { kNone, "" } } }, 2,
                { { "undead", "cave", nullptr } }, 2,
                { { RT::Smithing, RT::Collectables } } },
            { "Salvage the automaton scrap", Family::Dig,
                { { { kAvEnchanting, "Enchanting" }, { kAvSmithing, "Smithing" }, { kNone, "" } } }, 2,
                { { "dwemer", "cave", nullptr } }, 2,
                { { RT::Smithing, RT::Gear } } },
            { "Excavate the frost crypt", Family::Dig,
                { { { kAvAlchemy, "Alchemy" }, { kAvEnchanting, "Enchanting" }, { kNone, "" } } }, 2,
                { { "undead", "cave", "frost" } }, 3,
                { { RT::Alchemy, RT::Collectables } } },
            { "Probe the deep shaft", Family::Dig,
                { { { kAvSmithing, "Smithing" }, { kAvAlchemy, "Alchemy" }, { kAvEnchanting, "Enchanting" } } }, 3,
                { { "falmer", "cave", nullptr } }, 2,
                { { RT::Smithing, RT::Gear } } },

            // Social
            { "Negotiate caravan passage", Family::Social,
                { { { kAvSpeech, "Speech" }, { kNone, "" }, { kNone, "" } } }, 1,
                { { "divine", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Experience } } },
            { "Settle the hold feud", Family::Social,
                { { { kAvSpeech, "Speech" }, { kAvIllusion, "Illusion" }, { kNone, "" } } }, 2,
                { { "divine", "nightlife", nullptr } }, 2,
                { { RT::Gold, RT::Experience } } },
            { "Broker the mercenary contract", Family::Social,
                { { { kAvSpeech, "Speech" }, { kAvOneHanded, "One-handed" }, { kNone, "" } } }, 2,
                { { "wilderness", "nightlife", nullptr } }, 2,
                { { RT::Gold, RT::Gear } } },
            { "Calm the temple riot", Family::Social,
                { { { kAvSpeech, "Speech" }, { kAvRestoration, "Restoration" }, { kNone, "" } } }, 2,
                { { "divine", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Experience } } },
            { "Win the jarl's banquet wager", Family::Social,
                { { { kAvSpeech, "Speech" }, { kAvPickpocket, "Pickpocket" }, { kNone, "" } } }, 2,
                { { "nightlife", "divine", nullptr } }, 2,
                { { RT::Gold, RT::Collectables } } },
            { "Recruit for the Order", Family::Social,
                { { { kAvSpeech, "Speech" }, { kAvLightArmor, "Light Armor" }, { kNone, "" } } }, 2,
                { { "wilderness", "divine", nullptr } }, 2,
                { { RT::Experience, RT::Gold } } },
            { "Mediate the dockside strike", Family::Social,
                { { { kAvSpeech, "Speech" }, { kAvBlock, "Block" }, { kNone, "" } } }, 2,
                { { "nightlife", nullptr, nullptr } }, 1,
                { { RT::Gold, RT::Experience } } },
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

        // Rarity lightly correlated with tier.
        int RollRarity(int tier, std::mt19937& rng) {
            std::uniform_int_distribution<int> jitter(-1, 1);
            const int base = std::clamp(tier + jitter(rng), 1, 5);
            std::uniform_int_distribution<int> fine(0, 1);
            return std::clamp(base + (fine(rng) ? 0 : jitter(rng)), 1, 5);
        }

        // Difficulty tracks tier (like rarity) but is rolled independently — rarity is loot, not a triple tax.
        int RollDifficulty(int tier, std::mt19937& rng) {
            return RollRarity(tier, rng);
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
            o.requirement = RequirementFor(tier, difficulty, CurrentScoring()->mission);

            const int skillsToUse = SkillDemandCount(tier, rarity, arch.skillCount);
            const float skillMin = SkillMinForTier(tier);
            for (int i = 0; i < skillsToUse; ++i) {
                const float min = (i == 0) ? skillMin : std::max(20.0f, skillMin - 12.0f * static_cast<float>(i));
                o.demands.push_back(
                    { arch.skills[i].av, arch.skills[i].label, min });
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

            for (const auto rt : arch.rewards) {
                o.rewardTypes.push_back(rt);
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
            const int rarity = RollRarity(tier, rng);
            const int difficulty = RollDifficulty(tier, rng);
            const std::uint32_t salt =
                seed ^ static_cast<std::uint32_t>(i * 2654435761u) ^ static_cast<std::uint32_t>(archIdx << 8);
            pool.push_back(Compose(arch, zone, tier, difficulty, rarity, salt));
        }
        return pool;
    }
}
