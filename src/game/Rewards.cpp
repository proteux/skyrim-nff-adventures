#include "game/Rewards.h"

#include "Debug.h"
#include "game/CritLootName.h"
#include "mission/Chance.h"
#include "model/FormRef.h"

#include <chrono>
#include <cmath>
#include <random>
#include <vector>

namespace nffa::game {
    namespace {
        constexpr const char* kLotd = "LegacyoftheDragonborn.esm";
        constexpr int kMaxGearItems = 40;

        struct LootEntry {
            const char* plugin;
            std::uint32_t localId;
            int minRarity;  // 1–5
        };

        struct GearPoolEntry {
            std::string plugin;
            std::uint32_t localId = 0;
            std::int32_t goldValue = 0;
        };

        struct EnchPoolEntry {
            std::string plugin;
            std::uint32_t localId = 0;
            bool forWeapon = false;  // false → armor/constant
            bool forStaff = false;
        };

        std::vector<GearPoolEntry> g_gearPool;
        std::vector<EnchPoolEntry> g_enchPool;
        RE::TESObjectREFR* g_haulChest = nullptr;
        bool g_haulMenuSession = false;

        void Add(mission::ActiveMission& m, std::string plugin, std::uint32_t local, std::int32_t count,
            const char* category) {
            if (count <= 0) {
                return;
            }
            for (auto& existing : m.loot) {
                if (existing.enchLocalId != 0 || existing.critical || !existing.customName.empty()) {
                    continue;
                }
                if (existing.plugin == plugin && existing.localId == local &&
                    (existing.category.empty() || !category || existing.category == category)) {
                    existing.count += count;
                    if (existing.category.empty() && category) {
                        existing.category = category;
                    }
                    return;
                }
            }
            mission::StagedItem s;
            s.plugin = std::move(plugin);
            s.localId = local;
            s.count = count;
            s.category = category ? category : "";
            m.loot.push_back(std::move(s));
        }

        bool LotdPresent() {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && data->LookupModByName(kLotd) != nullptr;
        }

        const LootEntry kCollectables[] = {
            { "Skyrim.esm", 0x1B22C, 1 },
            { "Skyrim.esm", 0x1AFB2, 1 },
            { "Skyrim.esm", 0x63B46, 2 },
            { "Skyrim.esm", 0x63B45, 2 },
            { "Skyrim.esm", 0x63B42, 3 },
            { "Skyrim.esm", 0x63B43, 3 },
            { "Skyrim.esm", 0x63B47, 4 },
            { "Skyrim.esm", 0x63B44, 4 },
            { "Skyrim.esm", 0x2E4FF, 5 },
            { "Skyrim.esm", 0x3AD5B, 5 },
        };

        const LootEntry kCrafting[] = {
            { "Skyrim.esm", 0x5ACE4, 1 },
            { "Skyrim.esm", 0x5ACE5, 1 },
            { "Skyrim.esm", 0x3AD5F, 2 },
            { "Skyrim.esm", 0x3AD60, 2 },
            { "Skyrim.esm", 0x3AD61, 3 },
            { "Skyrim.esm", 0x3AD63, 3 },
            { "Skyrim.esm", 0x5AD93, 4 },
            { "Skyrim.esm", 0x5ADA0, 4 },
            { "Skyrim.esm", 0x5AD9D, 5 },
            { "Skyrim.esm", 0x3AD5B, 5 },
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

        bool HasUsableName(RE::TESForm* form) {
            const char* name = form ? form->GetName() : nullptr;
            return name && name[0];
        }

        bool IsLootableWeapon(RE::TESObjectWEAP* weap) {
            if (!weap || !HasUsableName(weap) || weap->GetGoldValue() < 1) {
                return false;
            }
            if (!weap->GetPlayable() || weap->IsBound()) {
                return false;
            }
            return true;
        }

        bool IsLootableArmor(RE::TESObjectARMO* armor) {
            if (!armor || !HasUsableName(armor) || armor->GetGoldValue() < 1) {
                return false;
            }
            if ((armor->formFlags & RE::TESObjectARMO::RecordFlags::kNonPlayable) != 0) {
                return false;
            }
            return true;
        }

        bool FormHasBuiltinEnchant(RE::TESBoundObject* bound) {
            if (auto* weap = bound->As<RE::TESObjectWEAP>()) {
                return weap->formEnchanting != nullptr;
            }
            if (auto* armor = bound->As<RE::TESObjectARMO>()) {
                return armor->formEnchanting != nullptr;
            }
            return true;
        }

        void EnsurePools() {
            if (g_gearPool.empty()) {
                RebuildGearLootPool();
            }
        }

        // Prefer pieces near the remaining budget / slots band so chests aren't iron-dagger spam.
        void SpendGearBudget(mission::ActiveMission& out, int budget, std::mt19937& rng) {
            EnsurePools();
            if (g_gearPool.empty() || budget < 1) {
                return;
            }
            int remaining = budget;
            int placed = 0;
            const int targetSlots = std::clamp(budget / 90, 2, 5);
            while (remaining > 0 && placed < kMaxGearItems) {
                std::size_t hi = 0;
                while (hi < g_gearPool.size() && g_gearPool[hi].goldValue <= remaining) {
                    ++hi;
                }
                if (hi == 0) {
                    break;
                }

                const int slotsLeft = std::max(1, targetSlots - placed);
                const int ideal = std::max(1, remaining / slotsLeft);
                const int bandLo = std::max(1, ideal * 2 / 5);
                const int bandHi = std::min(remaining, ideal + ideal * 3 / 5);

                std::vector<std::size_t> band;
                band.reserve(hi);
                for (std::size_t i = 0; i < hi; ++i) {
                    const auto v = g_gearPool[i].goldValue;
                    if (v >= bandLo && v <= bandHi) {
                        band.push_back(i);
                    }
                }
                if (band.empty()) {
                    // Widen: upper half of affordable pool, else everything affordable.
                    const std::size_t mid = hi / 2;
                    for (std::size_t i = mid; i < hi; ++i) {
                        band.push_back(i);
                    }
                    if (band.empty()) {
                        for (std::size_t i = 0; i < hi; ++i) {
                            band.push_back(i);
                        }
                    }
                }

                std::uint64_t weightSum = 0;
                for (const auto idx : band) {
                    weightSum += static_cast<std::uint64_t>(std::max(1, g_gearPool[idx].goldValue));
                }
                std::uniform_int_distribution<std::uint64_t> pickW(1, std::max<std::uint64_t>(1, weightSum));
                std::uint64_t roll = pickW(rng);
                std::size_t chosen = band.front();
                for (const auto idx : band) {
                    const auto w = static_cast<std::uint64_t>(std::max(1, g_gearPool[idx].goldValue));
                    if (roll <= w) {
                        chosen = idx;
                        break;
                    }
                    roll -= w;
                }

                const auto& e = g_gearPool[chosen];
                Add(out, e.plugin, e.localId, 1, "Gear");
                remaining -= e.goldValue;
                ++placed;
            }
        }

        std::uint16_t EnchCharge(RE::EnchantmentItem* ench, bool weaponLike) {
            if (!ench || !weaponLike) {
                return 0;
            }
            const auto ov = ench->data.chargeOverride;
            if (ov > 0) {
                return static_cast<std::uint16_t>(std::min(ov, 65535));
            }
            return 1000;
        }

        void TryCriticalEnchant(mission::ActiveMission& out, int rarity, float performance, std::mt19937& rng) {
            EnsurePools();
            if (g_enchPool.empty()) {
                return;
            }
            const float chance = mission::CritEnchantChance(rarity, performance);
            std::uniform_real_distribution<float> roll(0.0f, 1.0f);
            if (roll(rng) >= chance) {
                return;
            }

            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) {
                return;
            }

            std::vector<std::size_t> candidates;
            for (std::size_t i = 0; i < out.loot.size(); ++i) {
                auto& item = out.loot[i];
                if (item.category != "Gear" || item.enchLocalId != 0 || item.critical) {
                    continue;
                }
                auto* form = data->LookupForm(item.localId, item.plugin);
                auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
                if (!bound || FormHasBuiltinEnchant(bound)) {
                    continue;
                }
                candidates.push_back(i);
            }
            if (candidates.empty()) {
                return;
            }

            std::uniform_int_distribution<std::size_t> pickItem(0, candidates.size() - 1);
            const std::size_t idx = candidates[pickItem(rng)];
            auto& line = out.loot[idx];

            auto* form = data->LookupForm(line.localId, line.plugin);
            auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
            if (!bound) {
                return;
            }
            const bool isWeapon = bound->As<RE::TESObjectWEAP>() != nullptr;
            const bool isStaff = isWeapon && bound->As<RE::TESObjectWEAP>()->IsStaff();

            std::vector<const EnchPoolEntry*> enchCandidates;
            for (const auto& e : g_enchPool) {
                if (isStaff) {
                    if (e.forStaff || e.forWeapon) {
                        enchCandidates.push_back(&e);
                    }
                } else if (isWeapon) {
                    if (e.forWeapon && !e.forStaff) {
                        enchCandidates.push_back(&e);
                    }
                } else if (!e.forWeapon && !e.forStaff) {
                    enchCandidates.push_back(&e);
                }
            }
            if (enchCandidates.empty()) {
                return;
            }

            std::uniform_int_distribution<std::size_t> pickEnch(0, enchCandidates.size() - 1);
            const auto* chosen = enchCandidates[pickEnch(rng)];
            auto* enchForm = data->LookupForm(chosen->localId, chosen->plugin);
            auto* ench = enchForm ? enchForm->As<RE::EnchantmentItem>() : nullptr;
            if (!ench) {
                return;
            }

            const char* baseName = bound->GetName();
            const char* enchName = ench->GetName();
            const std::string custom = MakeCritLootName(baseName ? baseName : "Relic", enchName ? enchName : "", rng);

            if (line.count > 1) {
                --line.count;
                mission::StagedItem crit = line;
                crit.count = 1;
                crit.enchPlugin = chosen->plugin;
                crit.enchLocalId = chosen->localId;
                crit.critical = true;
                crit.customName = custom;
                out.loot.push_back(std::move(crit));
            } else {
                line.enchPlugin = chosen->plugin;
                line.enchLocalId = chosen->localId;
                line.critical = true;
                line.count = 1;
                line.customName = custom;
            }
        }

        std::int32_t CritGoldValue(RE::TESBoundObject* bound) {
            const auto base = bound ? bound->GetGoldValue() : 0;
            return base + std::max(50, base / 2);
        }

        bool MatchesCritExtras(RE::ExtraDataList* list, RE::EnchantmentItem* wantEnch, const std::string& wantName) {
            if (!list) {
                return false;
            }
            if (wantEnch) {
                auto* xe = list->GetByType<RE::ExtraEnchantment>();
                if (!xe || xe->enchantment != wantEnch) {
                    return false;
                }
            }
            if (!wantName.empty()) {
                auto* xt = list->GetByType<RE::ExtraTextDisplayData>();
                if (!xt || !xt->displayName.c_str() || wantName != xt->displayName.c_str()) {
                    return false;
                }
            }
            return true;
        }

        std::int32_t ItemCountOn(RE::TESObjectREFR* refr, RE::TESBoundObject* bound) {
            if (!refr || !bound) {
                return 0;
            }
            if (auto* changes = refr->GetInventoryChanges()) {
                return changes->GetItemCount(bound);
            }
            return 0;
        }

        // ExtraDataList has no linked ctor in CommonLibSSE — deposit plain, then EnchantObject + rename.
        void DepositOne(RE::TESObjectREFR* container, RE::TESBoundObject* bound, const mission::StagedItem& item,
            RE::TESDataHandler* data) {
            RE::EnchantmentItem* ench = nullptr;
            if (item.enchLocalId != 0) {
                auto* ef = data->LookupForm(item.enchLocalId, item.enchPlugin);
                ench = ef ? ef->As<RE::EnchantmentItem>() : nullptr;
            }
            if (!ench && item.customName.empty()) {
                container->AddObjectToContainer(bound, nullptr, item.count, nullptr);
                return;
            }
            if (item.count > 1) {
                container->AddObjectToContainer(bound, nullptr, item.count - 1, nullptr);
            }
            container->AddObjectToContainer(bound, nullptr, 1, nullptr);
            auto* changes = container->GetInventoryChanges();
            if (!changes) {
                return;
            }
            const bool weaponLike = bound->As<RE::TESObjectWEAP>() != nullptr;
            RE::ExtraDataList* extras = nullptr;
            if (ench) {
                extras = changes->EnchantObject(bound, nullptr, ench, EnchCharge(ench, weaponLike));
            }
            if (!item.customName.empty() && extras) {
                extras->SetOverrideName(item.customName.c_str());
            }
        }

        bool RemoveCritFrom(RE::TESObjectREFR* container, RE::TESBoundObject* bound, RE::EnchantmentItem* ench,
            const std::string& customName) {
            auto* changes = container->GetInventoryChanges();
            if (!changes || !changes->entryList) {
                return false;
            }
            for (auto* entry : *changes->entryList) {
                if (!entry || entry->GetObject() != bound || !entry->extraLists) {
                    continue;
                }
                for (auto* list : *entry->extraLists) {
                    if (!MatchesCritExtras(list, ench, customName)) {
                        continue;
                    }
                    container->RemoveItem(bound, 1, RE::ITEM_REMOVE_REASON::kRemove, list, nullptr);
                    return true;
                }
            }
            return false;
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

    void RebuildGearLootPool() {
        g_gearPool.clear();
        g_enchPool.clear();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return;
        }

        for (auto* weap : data->GetFormArray<RE::TESObjectWEAP>()) {
            if (!IsLootableWeapon(weap)) {
                continue;
            }
            const auto ref = model::RefOf(weap);
            if (ref.empty()) {
                continue;
            }
            g_gearPool.push_back({ ref.plugin, ref.localId, weap->GetGoldValue() });
        }
        for (auto* armor : data->GetFormArray<RE::TESObjectARMO>()) {
            if (!IsLootableArmor(armor)) {
                continue;
            }
            const auto ref = model::RefOf(armor);
            if (ref.empty()) {
                continue;
            }
            g_gearPool.push_back({ ref.plugin, ref.localId, armor->GetGoldValue() });
        }
        std::sort(g_gearPool.begin(), g_gearPool.end(),
            [](const GearPoolEntry& a, const GearPoolEntry& b) { return a.goldValue < b.goldValue; });

        using CT = RE::MagicSystem::CastingType;
        using ST = RE::MagicSystem::SpellType;
        for (auto* ench : data->GetFormArray<RE::EnchantmentItem>()) {
            if (!ench || !HasUsableName(ench)) {
                continue;
            }
            const auto spell = ench->GetSpellType();
            const auto cast = ench->GetCastingType();
            const auto ref = model::RefOf(ench);
            if (ref.empty()) {
                continue;
            }
            if (spell == ST::kStaffEnchantment) {
                g_enchPool.push_back({ ref.plugin, ref.localId, false, true });
            } else if (spell == ST::kEnchantment) {
                if (cast == CT::kConstantEffect) {
                    g_enchPool.push_back({ ref.plugin, ref.localId, false, false });
                } else {
                    g_enchPool.push_back({ ref.plugin, ref.localId, true, false });
                }
            }
        }

        logger::info("Gear loot pool: {} items, {} enchantments", g_gearPool.size(), g_enchPool.size());
    }

    void BuildHaul(int tier, int rarity, const std::vector<mission::RewardType>& types, float performance,
        mission::Family family, mission::ActiveMission& out, std::uint32_t seed) {
        out.loot.clear();
        out.goldLoot = 0;
        const float perf = std::clamp(performance, 0.2f, 1.0f);
        const int rar = std::clamp(rarity, 1, 5);
        const int t = std::clamp(tier, 1, 5);

        std::uint32_t entropy = seed;
        if (entropy == 0) {
            const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
            entropy = static_cast<std::uint32_t>(now) ^
                      (static_cast<std::uint32_t>(t) * 7919u) ^ (static_cast<std::uint32_t>(rar) * 104729u);
        }
        std::mt19937 rng(entropy);

        bool goldBonus = false;
        bool rolledGear = false;
        for (auto rt : types) {
            switch (rt) {
            case mission::RewardType::Gold:
                goldBonus = true;
                break;
            case mission::RewardType::Experience:
                break;
            case mission::RewardType::Gear: {
                SpendGearBudget(out, mission::GearBudgetAmount(t, rar, perf), rng);
                rolledGear = true;
                break;
            }
            case mission::RewardType::Collectables:
                RollFromTable(out, kCollectables, std::size(kCollectables), rar, perf, rng, "Collectables");
                break;
            case mission::RewardType::Crafting:
                RollFromTable(out, kCrafting, std::size(kCrafting), rar, perf, rng, "Crafting");
                break;
            }
        }
        if (types.empty()) {
            goldBonus = true;
        }
        if (rolledGear) {
            TryCriticalEnchant(out, rar, perf, rng);
        }
        // Every success pays a gold floor; Gold reward type multiplies it.
        out.goldLoot = mission::GoldHaulAmount(t, rar, perf, goldBonus, LotdPresent());
        (void)family;
    }

    void BuildLootForSuccess(int tier, mission::Family family, mission::ActiveMission& out) {
        using RT = mission::RewardType;
        BuildHaul(tier, std::clamp(tier, 1, 5), { RT::Gold, RT::Collectables, RT::Crafting }, 0.75f, family, out, 0);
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

    void SetHaulChest(RE::TESObjectREFR* chest) {
        g_haulChest = chest;
        if (chest) {
            logger::info("Haul chest {:08X}", chest->GetFormID());
        }
    }

    RE::TESObjectREFR* HaulChest() { return g_haulChest; }

    bool ConsumeHaulMenuSession() {
        const bool open = g_haulMenuSession;
        g_haulMenuSession = false;
        return open;
    }

    bool GiveStagedToContainer(RE::TESObjectREFR* container, const mission::ActiveMission& m, bool includeGold) {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!container || !data) {
            return false;
        }
        if (includeGold && m.goldLoot > 0) {
            container->AddObjectToContainer(RE::TESForm::LookupByID<RE::TESBoundObject>(0xF), nullptr, m.goldLoot,
                nullptr);
        }
        for (const auto& item : m.loot) {
            auto* form = data->LookupForm(item.localId, item.plugin);
            if (!form) {
                continue;
            }
            if (auto* bound = form->As<RE::TESBoundObject>()) {
                DepositOne(container, bound, item, data);
            }
        }
        return true;
    }

    bool GiveStagedToActor(RE::Actor* actor, const mission::ActiveMission& m, bool includeGold) {
        return GiveStagedToContainer(actor, m, includeGold);
    }

    bool GiveStagedToPlayer(const mission::ActiveMission& m) {
        return GiveStagedToContainer(RE::PlayerCharacter::GetSingleton(), m, true);
    }

    void MigrateHaulFromActor(RE::Actor* from, RE::TESObjectREFR* to, const mission::ActiveMission& m) {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!from || !to || from == to || !data) {
            return;
        }
        for (const auto& item : m.loot) {
            auto* form = data->LookupForm(item.localId, item.plugin);
            if (!form) {
                continue;
            }
            auto* bound = form->As<RE::TESBoundObject>();
            if (!bound) {
                continue;
            }

            RE::EnchantmentItem* ench = nullptr;
            if (item.enchLocalId != 0) {
                auto* ef = data->LookupForm(item.enchLocalId, item.enchPlugin);
                ench = ef ? ef->As<RE::EnchantmentItem>() : nullptr;
            }

            if (ench || !item.customName.empty()) {
                if (ItemCountOn(to, bound) >= 1) {
                    // Already on chest — best-effort; skip if extras already present.
                    continue;
                }
                if (RemoveCritFrom(from, bound, ench, item.customName)) {
                    DepositOne(to, bound, item, data);
                    NFFA_DEBUG("Haul migrate crit {:08X} Sera -> chest", bound->GetFormID());
                }
                continue;
            }

            const auto onChest = ItemCountOn(to, bound);
            const auto need = item.count - onChest;
            if (need <= 0) {
                continue;
            }
            const auto take = std::min(ItemCountOn(from, bound), need);
            if (take <= 0) {
                continue;
            }
            from->RemoveItem(bound, take, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            to->AddObjectToContainer(bound, nullptr, take, nullptr);
            NFFA_DEBUG("Haul migrate {:08X} x{} Sera -> chest", bound->GetFormID(), take);
        }
    }

    std::int32_t LiquidateRemainingHaul(RE::TESObjectREFR* container, const mission::ActiveMission& m) {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!container || !data) {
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

            RE::EnchantmentItem* ench = nullptr;
            if (item.enchLocalId != 0) {
                auto* ef = data->LookupForm(item.enchLocalId, item.enchPlugin);
                ench = ef ? ef->As<RE::EnchantmentItem>() : nullptr;
            }

            if (ench || !item.customName.empty()) {
                if (RemoveCritFrom(container, bound, ench, item.customName)) {
                    gold += CritGoldValue(bound);
                }
                continue;
            }

            const auto have = ItemCountOn(container, bound);
            const auto take = std::min(have, item.count);
            if (take <= 0) {
                continue;
            }
            gold += bound->GetGoldValue() * take;
            container->RemoveItem(bound, take, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
        }
        return gold;
    }

    std::int32_t CountRemainingHaul(RE::TESObjectREFR* container, const mission::ActiveMission& m) {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!container || !data) {
            return 0;
        }
        std::int32_t left = 0;
        for (const auto& item : m.loot) {
            auto* form = data->LookupForm(item.localId, item.plugin);
            if (!form) {
                continue;
            }
            auto* bound = form->As<RE::TESBoundObject>();
            if (!bound) {
                continue;
            }

            RE::EnchantmentItem* ench = nullptr;
            if (item.enchLocalId != 0) {
                auto* ef = data->LookupForm(item.enchLocalId, item.enchPlugin);
                ench = ef ? ef->As<RE::EnchantmentItem>() : nullptr;
            }

            if (ench || !item.customName.empty()) {
                auto* changes = container->GetInventoryChanges();
                if (!changes || !changes->entryList) {
                    continue;
                }
                for (auto* entry : *changes->entryList) {
                    if (!entry || entry->GetObject() != bound || !entry->extraLists) {
                        continue;
                    }
                    for (auto* list : *entry->extraLists) {
                        if (MatchesCritExtras(list, ench, item.customName)) {
                            ++left;
                            break;
                        }
                    }
                }
                continue;
            }

            left += std::min(ItemCountOn(container, bound), item.count);
        }
        return left;
    }

    void OpenContainer(RE::TESObjectREFR* container) {
        if (!container) {
            return;
        }
        if (container == g_haulChest) {
            g_haulMenuSession = true;
        }
        RE::ContainerMenu::OpenMenu(container, RE::ContainerMenu::ContainerMode::kLoot);
    }
}
