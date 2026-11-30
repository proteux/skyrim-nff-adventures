#include "mission/Catalog.h"

#include "mission/Chance.h"

#include <format>
#include <random>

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

        MissionOffer Make(const char* id, const char* title, const char* zone, Family fam, int tier, float hours, float req,
            std::vector<SkillDemand> demands, std::vector<SupplyNeed> supplies, std::int32_t goldBaseline, int difficulty,
            int rarity, std::vector<RewardType> rewardTypes, std::vector<std::string> tags = {}) {
            MissionOffer o;
            o.id = id;
            o.title = title;
            o.zone = zone;
            o.family = fam;
            o.tier = tier;
            o.durationHours = hours;
            o.requirement = req;
            o.demands = std::move(demands);
            o.supplies = std::move(supplies);
            o.difficulty = std::clamp(difficulty, 1, 5);
            o.rarity = std::clamp(rarity, 1, 5);
            o.rewardTypes = std::move(rewardTypes);
            o.baseGold = static_cast<std::int32_t>(
                static_cast<float>(goldBaseline) * RarityCostFactor(o.rarity) + 0.5f);
            o.tags = std::move(tags);
            return o;
        }

        float MinForTier(int tier) { return 20.0f + static_cast<float>(tier) * 12.0f; }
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
        const int maxTier = std::clamp(1 + orderRank / 3, 1, 5);
        std::mt19937 rng(seed);

        std::vector<MissionOffer> catalog;
        const float m1 = MinForTier(1);
        const float m2 = MinForTier(2);
        const float m3 = MinForTier(3);
        const float m4 = MinForTier(4);
        const float m5 = MinForTier(5);

        // durationHours = on-site work; travel is computed from member map position at send time.
        // Make(..., goldBaseline, difficulty, rarity, rewardTypes, tags)
        catalog.push_back(Make("c1", "Clear the roadside camp", "Whiterun Hold", Family::Combat, 1, 2, 80,
            { { static_cast<std::uint32_t>(AV::kOneHanded), "One-handed", m1 } }, { Food(), Arrows() }, 40, 2, 2,
            { RT::Gold, RT::Gear, RT::Experience }, { "wilderness" }));
        catalog.push_back(Make("c2", "Hold the bridge", "The Pale", Family::Combat, 2, 4, 140,
            { { static_cast<std::uint32_t>(AV::kBlock), "Block", m2 }, { static_cast<std::uint32_t>(AV::kHeavyArmor), "Heavy Armor", m2 } },
            { Food(), Arrows() }, 80, 3, 3, { RT::Gold, RT::Gear, RT::Experience }, { "wilderness" }));
        catalog.push_back(Make("s1", "Lift a merchant's purse", "Riften", Family::Stealth, 1, 2, 90,
            { { static_cast<std::uint32_t>(AV::kPickpocket), "Pickpocket", m1 } }, { Food(), Lockpicks() }, 50, 2, 2,
            { RT::Gold, RT::Collectables, RT::Experience }, { "nightlife" }));
        catalog.push_back(Make("s2", "Crack the East Empire strongbox", "Solitude", Family::Stealth, 3, 5, 200,
            { { static_cast<std::uint32_t>(AV::kSneak), "Sneak", m3 }, { static_cast<std::uint32_t>(AV::kLockpicking), "Lockpicking", m3 } },
            { Food(), Lockpicks() }, 120, 4, 4, { RT::Gold, RT::Collectables, RT::Gear }, { "nightlife" }));
        catalog.push_back(Make("a1", "Quiet a restless barrow", "Eastmarch", Family::Arcane, 2, 3, 150,
            { { static_cast<std::uint32_t>(AV::kDestruction), "Destruction", m2 } }, { Food(), SoulGem() }, 90, 3, 3,
            { RT::Crafting, RT::Experience, RT::Gold }, { "undead", "cave" }));
        catalog.push_back(Make("a2", "Seal the atronach breach", "Winterhold", Family::Arcane, 4, 6, 280,
            { { static_cast<std::uint32_t>(AV::kConjuration), "Conjuration", m4 },
                { static_cast<std::uint32_t>(AV::kAlteration), "Alteration", m3 } },
            { Food(), SoulGem() }, 180, 4, 5, { RT::Crafting, RT::Collectables, RT::Experience }, { "daedra", "fire" }));
        catalog.push_back(Make("d1", "Survey a Nordic ruin", "The Reach", Family::Dig, 1, 3, 100,
            { { static_cast<std::uint32_t>(AV::kSmithing), "Smithing", m1 } }, { Food(), Ingot() }, 55, 2, 2,
            { RT::Crafting, RT::Collectables, RT::Gold }, { "undead", "cave" }));
        catalog.push_back(Make("d2", "Dwemer dig under Markarth", "The Reach", Family::Dig, 4, 7, 260,
            { { static_cast<std::uint32_t>(AV::kEnchanting), "Enchanting", m4 }, { static_cast<std::uint32_t>(AV::kAlchemy), "Alchemy", m3 } },
            { Food(), Ingot() }, 160, 4, 4, { RT::Crafting, RT::Collectables, RT::Gear }, { "dwemer", "cave" }));
        catalog.push_back(Make("o1", "Negotiate caravan passage", "Falkreath", Family::Social, 2, 3, 120,
            { { static_cast<std::uint32_t>(AV::kSpeech), "Speech", m2 } }, { Food() }, 70, 2, 2,
            { RT::Gold, RT::Experience }, { "divine" }));
        catalog.push_back(Make("c3", "Hunt the frost troll den", "Haafingar", Family::Combat, 3, 5, 220,
            { { static_cast<std::uint32_t>(AV::kTwoHanded), "Two-handed", m3 }, { static_cast<std::uint32_t>(AV::kArchery), "Archery", m2 } },
            { Food(), Arrows() }, 130, 4, 3, { RT::Gold, RT::Gear, RT::Crafting }, { "wilderness", "cave" }));
        catalog.push_back(Make("s3", "Infiltrate the smugglers", "Dawnstar", Family::Stealth, 5, 8, 320,
            { { static_cast<std::uint32_t>(AV::kSneak), "Sneak", m5 }, { static_cast<std::uint32_t>(AV::kPickpocket), "Pickpocket", m4 },
                { static_cast<std::uint32_t>(AV::kLockpicking), "Lockpicking", m4 } },
            { Food(), Lockpicks() }, 220, 5, 5, { RT::Gold, RT::Collectables, RT::Gear, RT::Experience },
            { "nightlife", "cave" }));
        catalog.push_back(Make("d3", "Recover Falmer keystones", "Blackreach", Family::Dig, 5, 9, 340,
            { { static_cast<std::uint32_t>(AV::kAlchemy), "Alchemy", m5 }, { static_cast<std::uint32_t>(AV::kSmithing), "Smithing", m4 } },
            { Food(), Ingot() }, 240, 5, 5, { RT::Crafting, RT::Collectables, RT::Gold, RT::Experience },
            { "falmer", "dwemer", "cave" }));

        std::vector<MissionOffer> filtered;
        for (auto& o : catalog) {
            if (o.tier <= maxTier) {
                filtered.push_back(std::move(o));
            }
        }
        std::shuffle(filtered.begin(), filtered.end(), rng);

        // Unique offers only — at low order rank the filtered catalog is smaller
        // than 6; padding with repeats made the board show the same contracts twice.
        std::vector<MissionOffer> pool;
        for (std::size_t i = 0; i < filtered.size() && pool.size() < 6; ++i) {
            auto o = filtered[i];
            o.id = std::format("{}-{}", o.id, seed ^ static_cast<std::uint32_t>(i * 2654435761u));
            pool.push_back(std::move(o));
        }
        return pool;
    }
}
