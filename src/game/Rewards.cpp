#include "game/Rewards.h"

#include "Debug.h"

#include <random>

namespace nffa::game {
    namespace {
        constexpr const char* kLotd = "LegacyoftheDragonborn.esm";

        struct LootEntry {
            const char* plugin;
            std::uint32_t localId;
            int minRarity;  // 1–5
        };

        void Add(mission::ActiveMission& m, const char* plugin, std::uint32_t local, std::int32_t count,
            const char* category) {
            if (count <= 0) {
                return;
            }
            for (auto& existing : m.loot) {
                if (existing.plugin == plugin && existing.localId == local) {
                    existing.count += count;
                    if (existing.category.empty() && category) {
                        existing.category = category;
                    }
                    return;
                }
            }
            m.loot.push_back({ plugin, local, count, category ? category : "" });
        }

        bool LotdPresent() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && data->LookupModByName(kLotd) != nullptr;
        }

        // Verified Skyrim.esm locals (UESP).
        const LootEntry kGear[] = {
            { "Skyrim.esm", 0x1391A, 1 },  // Iron Sword
            { "Skyrim.esm", 0x13922, 1 },  // Iron Helmet
            { "Skyrim.esm", 0x1392A, 2 },  // Steel Sword
            { "Skyrim.esm", 0x1394D, 2 },  // Steel Armor
            { "Skyrim.esm", 0x13952, 3 },  // Orcish Sword
            { "Skyrim.esm", 0x13953, 3 },  // Orcish Armor
            { "Skyrim.esm", 0x1395B, 4 },  // Dwarven Sword
            { "Skyrim.esm", 0x1394B, 4 },  // Elven Sword
            { "Skyrim.esm", 0x13961, 5 },  // Glass Sword
            { "Skyrim.esm", 0x13962, 5 },  // Ebony Sword
        };

        const LootEntry kCollectables[] = {
            { "Skyrim.esm", 0x1B22C, 1 },  // Book1
            { "Skyrim.esm", 0x1AFB2, 1 },  // Ruined Book
            { "Skyrim.esm", 0x63B46, 2 },  // Amethyst
            { "Skyrim.esm", 0x63B45, 2 },  // Garnet
            { "Skyrim.esm", 0x63B42, 3 },  // Ruby
            { "Skyrim.esm", 0x63B43, 3 },  // Sapphire
            { "Skyrim.esm", 0x63B47, 4 },  // Diamond
            { "Skyrim.esm", 0x63B44, 4 },  // Emerald
            { "Skyrim.esm", 0x2E4FF, 5 },  // Grand Soul Gem
            { "Skyrim.esm", 0x3AD5B, 5 },  // Daedra Heart
        };

        const LootEntry kCrafting[] = {
            { "Skyrim.esm", 0x5ACE4, 1 },  // Iron Ingot
            { "Skyrim.esm", 0x5ACE5, 1 },  // Steel Ingot
            { "Skyrim.esm", 0x3AD5F, 2 },  // Fire Salts
            { "Skyrim.esm", 0x3AD60, 2 },  // Frost Salts
            { "Skyrim.esm", 0x3AD61, 3 },  // Void Salts
            { "Skyrim.esm", 0x3AD63, 3 },  // Ectoplasm
            { "Skyrim.esm", 0x5AD93, 4 },  // Corundum Ingot
            { "Skyrim.esm", 0x5ADA0, 4 },  // Quicksilver Ingot
            { "Skyrim.esm", 0x5AD9D, 5 },  // Ebony Ingot
            { "Skyrim.esm", 0x3AD5B, 5 },  // Daedra Heart
        };

        void RollFromTable(mission::ActiveMission& out, const LootEntry* table, std::size_t n, int rarityCeiling,
            float performance, std::mt19937& rng, const char* category) {
            const int effective =
                std::clamp(static_cast<int>(std::lround(static_cast<float>(rarityCeiling) * performance)), 1, rarityCeiling);
            std::vector<const LootEntry*> pool;
            pool.reserve(n);
            for (std::size_t i = 0; i < n; ++i) {
                if (table[i].minRarity <= effective) {
                    pool.push_back(&table[i]);
                }
            }
            if (pool.empty()) {
                return;
            }
            const int rolls = std::max(1, static_cast<int>(std::lround(1.0f + static_cast<float>(effective) * performance)));
            std::uniform_int_distribution<std::size_t> pick(0, pool.size() - 1);
            for (int r = 0; r < rolls; ++r) {
                const auto* e = pool[pick(rng)];
                Add(out, e->plugin, e->localId, 1, category);
            }
        }

        const char* SkillLabel(RE::ActorValue v) {
            using AV = RE::ActorValue;
            switch (v) {
            case AV::kOneHanded:
                return "One-handed";
            case AV::kTwoHanded:
                return "Two-handed";
            case AV::kArchery:
                return "Archery";
            case AV::kBlock:
                return "Block";
            case AV::kSmithing:
                return "Smithing";
            case AV::kHeavyArmor:
                return "Heavy Armor";
            case AV::kLightArmor:
                return "Light Armor";
            case AV::kPickpocket:
                return "Pickpocket";
            case AV::kLockpicking:
                return "Lockpicking";
            case AV::kSneak:
                return "Sneak";
            case AV::kAlchemy:
                return "Alchemy";
            case AV::kSpeech:
                return "Speech";
            case AV::kAlteration:
                return "Alteration";
            case AV::kConjuration:
                return "Conjuration";
            case AV::kDestruction:
                return "Destruction";
            case AV::kIllusion:
                return "Illusion";
            case AV::kRestoration:
                return "Restoration";
            case AV::kEnchanting:
                return "Enchanting";
            default:
                return "Skill";
            }
        }
    }

    void BuildHaul(int tier, int rarity, const std::vector<mission::RewardType>& types, float performance,
        mission::Family family, mission::ActiveMission& out) {
        out.loot.clear();
        out.goldLoot = 0;
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        const int rar = std::clamp(rarity, 1, 5);
        const int t = std::clamp(tier, 1, 5);

        std::mt19937 rng(static_cast<std::uint32_t>(t * 7919u) ^ static_cast<std::uint32_t>(rar * 104729u) ^
                         static_cast<std::uint32_t>(perf * 10000.0f));

        bool wantsGold = false;
        bool wantsXp = false;
        for (auto rt : types) {
            switch (rt) {
            case mission::RewardType::Gold:
                wantsGold = true;
                break;
            case mission::RewardType::Experience:
                wantsXp = true;
                break;
            case mission::RewardType::Gear:
                RollFromTable(out, kGear, std::size(kGear), rar, perf, rng, "Gear");
                break;
            case mission::RewardType::Collectables:
                RollFromTable(out, kCollectables, std::size(kCollectables), rar, perf, rng, "Collectables");
                break;
            case mission::RewardType::Crafting:
                RollFromTable(out, kCrafting, std::size(kCrafting), rar, perf, rng, "Crafting");
                break;
            }
        }
        // Always a little gold on success unless types were empty; Experience-only still gets a tip.
        if (wantsGold || types.empty() || (wantsXp && out.loot.empty())) {
            const float base = 25.0f + static_cast<float>(t) * 20.0f + static_cast<float>(rar) * 18.0f;
            out.goldLoot = static_cast<std::int32_t>(base * perf + 0.5f);
            if (LotdPresent()) {
                out.goldLoot += static_cast<std::int32_t>(15 * t * perf + 0.5f);
            } else if (t >= 3) {
                out.goldLoot += static_cast<std::int32_t>(20 * t * perf * 0.5f + 0.5f);
            }
        }
        (void)family;
        (void)wantsXp;
    }

    void BuildLootForSuccess(int tier, mission::Family family, mission::ActiveMission& out) {
        using RT = mission::RewardType;
        BuildHaul(tier, std::clamp(tier, 1, 5), { RT::Gold, RT::Collectables, RT::Crafting }, 0.75f, family, out);
    }

    std::vector<mission::SkillGain> ApplySkillXp(RE::Actor* actor, mission::Family family, int tier, float performance) {
        std::vector<mission::SkillGain> gains;
        if (!actor) {
            return gains;
        }
        auto* av = actor->AsActorValueOwner();
        if (!av) {
            return gains;
        }
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        const float bump = std::min(2.0f + static_cast<float>(tier) * 0.75f, 6.0f) * perf;
        auto bumpAv = [&](RE::ActorValue v, float amount) {
            const float cur = av->GetPermanentActorValue(v);
            if (cur >= 90.0f || amount <= 0.0f) {
                return;
            }
            const float applied = std::min(amount, 90.0f - cur);
            if (applied <= 0.05f) {
                return;
            }
            av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, v, applied);
            gains.push_back({ SkillLabel(v), applied });
        };
        switch (family) {
        case mission::Family::Stealth:
            bumpAv(RE::ActorValue::kSneak, bump);
            bumpAv(RE::ActorValue::kPickpocket, bump * 0.7f);
            bumpAv(RE::ActorValue::kLockpicking, bump * 0.7f);
            bumpAv(RE::ActorValue::kOneHanded, bump * 0.25f);
            break;
        case mission::Family::Arcane:
            bumpAv(RE::ActorValue::kDestruction, bump);
            bumpAv(RE::ActorValue::kConjuration, bump * 0.6f);
            bumpAv(RE::ActorValue::kAlteration, bump * 0.5f);
            break;
        case mission::Family::Dig:
            bumpAv(RE::ActorValue::kSmithing, bump);
            bumpAv(RE::ActorValue::kAlchemy, bump * 0.7f);
            bumpAv(RE::ActorValue::kEnchanting, bump * 0.5f);
            break;
        case mission::Family::Social:
            bumpAv(RE::ActorValue::kSpeech, bump);
            bumpAv(RE::ActorValue::kSneak, bump * 0.2f);
            break;
        default:
            bumpAv(RE::ActorValue::kOneHanded, bump);
            bumpAv(RE::ActorValue::kBlock, bump * 0.5f);
            bumpAv(RE::ActorValue::kHeavyArmor, bump * 0.4f);
            bumpAv(RE::ActorValue::kArchery, bump * 0.3f);
            break;
        }
        return gains;
    }

    bool GiveStagedToActor(RE::Actor* actor, const mission::ActiveMission& m, bool includeGold) {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!actor || !data) {
            return false;
        }
        if (includeGold && m.goldLoot > 0) {
            actor->AddObjectToContainer(RE::TESForm::LookupByID<RE::TESBoundObject>(0xF), nullptr, m.goldLoot, nullptr);
        }
        for (const auto& item : m.loot) {
            auto* form = data->LookupForm(item.localId, item.plugin);
            if (!form) {
                continue;
            }
            if (auto* bound = form->As<RE::TESBoundObject>()) {
                actor->AddObjectToContainer(bound, nullptr, item.count, nullptr);
            }
        }
        return true;
    }

    bool GiveStagedToPlayer(const mission::ActiveMission& m) {
        return GiveStagedToActor(RE::PlayerCharacter::GetSingleton(), m, true);
    }

    std::int32_t ItemCountOn(RE::Actor* actor, RE::TESBoundObject* bound) {
        if (!actor || !bound) {
            return 0;
        }
        if (auto* changes = actor->GetInventoryChanges()) {
            return changes->GetItemCount(bound);
        }
        return 0;
    }

    std::int32_t LiquidateRemainingHaul(RE::Actor* actor, const mission::ActiveMission& m) {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!actor || !data) {
            return 0;
        }
        std::int32_t gold = 0;
        for (const auto& item : m.loot) {
            auto* form = data->LookupForm(item.localId, item.plugin);
            if (!form) {
                continue;
            }
            auto* bound = form->As<RE::TESBoundObject>();
            if (!bound) {
                continue;
            }
            const auto have = ItemCountOn(actor, bound);
            const auto take = std::min(have, item.count);
            if (take <= 0) {
                continue;
            }
            gold += bound->GetGoldValue() * take;
            actor->RemoveItem(bound, take, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
        }
        return gold;
    }

    void OpenActorInventory(RE::Actor* actor) {
        if (!actor) {
            return;
        }
        RE::ContainerMenu::OpenMenu(actor, RE::ContainerMenu::ContainerMode::kNPCMode);
    }
}
