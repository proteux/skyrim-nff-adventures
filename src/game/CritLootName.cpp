#include "game/CritLootName.h"

#include <array>
#include <format>

namespace nffa::game {
    namespace {
        constexpr std::array kOwners = {
            "Princling", "Wanderer", "Outlaw", "Jarl", "Thane", "Hermit", "Witch", "Warlord", "Scout", "Courier",
            "Pilgrim", "Reaver", "Bard", "Smith", "Apprentice", "Archmage", "Captain", "Ranger", "Poacher", "Merchant",
            "Exile", "Knight", "Squire", "Seafarer", "Frostbite", "Ashlander", "Nord", "Breton", "Dunmer", "Khajiit",
            "Argonian", "Orc", "Redguard", "Altmer", "Bandit", "Vigilant", "Companion", "Thief", "Assassin", "Priest",
            "Farmer", "Hunter", "Soldier", "Gladiator", "Scholar", "Alchemist", "Enchanter", "Blacksmith", "Miner",
            "Fisherman", "Noble", "Beggar", "Ghost", "Dragonborn",
        };

        constexpr std::array kAdjectives = {
            "Gleaming", "Rusted", "Ancient", "Bloodied", "Blessed", "Cursed", "Singing", "Silent", "Fierce", "Humble",
            "Gilded", "Scarred", "Runed", "Frostbitten", "Emberlit", "Moonlit", "Sunforged", "Stormworn", "Hollow",
            "Radiant", "Shadowed", "Jagged", "Polished", "Weathered", "Keen", "Heavy", "Light", "Wicked", "Sacred",
            "Profane", "Lucky", "Doomed", "Forgotten", "Famous", "Nameless", "Royal", "Ragged", "Pristine", "Twisted",
            "Shattered", "Bound", "Unbound", "Wild", "Tamed", "Hungry", "Patient", "Swift", "Stubborn", "Proud",
            "Bitter",
        };

        constexpr std::array kEffects = {
            "Fireball", "Frost", "Sparks", "Thunder", "Embers", "Winter", "Summer", "Dawn", "Dusk", "Stars",
            "Souls", "Fear", "Courage", "Wounding", "Warding", "Turning", "Burning", "Freezing", "Shocking",
            "Absorbing", "Draining", "Mending", "Banishing", "Summoning", "Chaos", "Order", "Venom", "Flame",
            "Ice", "Lightning", "Magicka", "Stamina", "Health", "Shadows", "Light", "Silence", "Song", "Ruin",
            "Glory", "Mercy", "Vengeance", "Hunger", "Thirst", "Luck", "Fate", "Doom", "Hope", "Dread",
            "Whispers", "Echoes", "Ash", "Snow", "Rain", "Wind", "Earth", "Sky", "Deep", "Heights", "Bones",
            "Blood", "Iron", "Glass",
        };

        template <std::size_t N>
        const char* Pick(const std::array<const char*, N>& list, std::mt19937& rng) {
            std::uniform_int_distribution<std::size_t> dist(0, N - 1);
            return list[dist(rng)];
        }

        std::string StripOfSuffix(std::string_view name) {
            const auto pos = name.rfind(" of ");
            if (pos == std::string_view::npos || pos < 3) {
                return std::string(name);
            }
            // Keep short base if the prefix is substantive.
            return std::string(name.substr(0, pos));
        }

        std::string EffectFromEnch(std::string_view enchName, std::mt19937& rng) {
            if (enchName.empty()) {
                return Pick(kEffects, rng);
            }
            std::string_view s = enchName;
            if (s.starts_with("Enchantment")) {
                s.remove_prefix(std::string_view("Enchantment").size());
                while (!s.empty() && (s.front() == ' ' || s.front() == '-')) {
                    s.remove_prefix(1);
                }
            }
            if (s.starts_with("of ")) {
                s.remove_prefix(3);
            }
            // Take last meaningful token if name is long ("Fortify Archery" → "Archery").
            if (s.size() > 18) {
                const auto sp = s.rfind(' ');
                if (sp != std::string_view::npos && sp + 1 < s.size()) {
                    s = s.substr(sp + 1);
                }
            }
            if (s.empty() || s.size() > 24) {
                return Pick(kEffects, rng);
            }
            return std::string(s);
        }
    }

    std::string MakeCritLootName(std::string_view baseItemName, std::string_view enchName, std::mt19937& rng) {
        const std::string item = StripOfSuffix(baseItemName.empty() ? "Relic" : baseItemName);
        const char* owner = Pick(kOwners, rng);
        const char* adj = Pick(kAdjectives, rng);
        const std::string effect = EffectFromEnch(enchName, rng);

        std::uniform_int_distribution<int> tmpl(0, 2);
        switch (tmpl(rng)) {
        case 0:
            return std::format("The {}'s {} of {}", owner, item, effect);
        case 1:
            return std::format("{} {} of {}", adj, item, effect);
        default:
            return std::format("{}'s {} {}", owner, adj, item);
        }
    }
}
