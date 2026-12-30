#include "game/Rewards.h"

#include "Debug.h"
#include "game/CritLootName.h"
#include "game/Nff.h"
#include "game/OutfitKit.h"
#include "mission/Chance.h"
#include "mission/CharacterLevel.h"
#include "mission/GearLoot.h"
#include "mission/Score.h"
#include "mission/Scoring.h"
#include "mission/SkillFocus.h"
#include "model/FormRef.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <format>
#include <memory>
#include <random>
#include <string_view>
#include <vector>

namespace nffa::game {
    namespace {
        constexpr const char* kLotd = "LegacyoftheDragonborn.esm";
        constexpr int kMaxPoolItems = 40;
        constexpr int kMaxStack = 12;
        constexpr std::int32_t kCurioMinValue = 25;
        constexpr std::int32_t kLotdMiscMinValue = 5;

        struct ValuedPoolEntry {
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

        struct SpellPoolEntry {
            std::string plugin;
            std::uint32_t localId = 0;
            RE::ActorValue school = RE::ActorValue::kNone;
            std::int32_t minSkill = 0;
        };

        mission::GearTables g_gear;  // ids are runtime FormIDs
        std::shared_ptr<const mission::Scoring> g_gearScoring;  // settings g_gear was built with
        std::vector<ValuedPoolEntry> g_smithingPool;
        std::vector<ValuedPoolEntry> g_alchemyPool;
        std::vector<ValuedPoolEntry> g_arcanePool;
        std::vector<SpellPoolEntry> g_spellPool;
        std::vector<ValuedPoolEntry> g_collectablesPool;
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

        bool HasUsableName(RE::TESForm* form) {
            const char* name = form ? form->GetName() : nullptr;
            return name && name[0];
        }

        bool ContainsCi(std::string_view hay, std::string_view needle) {
            if (needle.empty() || hay.size() < needle.size()) {
                return false;
            }
            for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i) {
                bool ok = true;
                for (std::size_t j = 0; j < needle.size(); ++j) {
                    if (std::tolower(static_cast<unsigned char>(hay[i + j])) !=
                        std::tolower(static_cast<unsigned char>(needle[j]))) {
                        ok = false;
                        break;
                    }
                }
                if (ok) {
                    return true;
                }
            }
            return false;
        }

        bool EditorOrNameHas(RE::TESForm* form, std::string_view token) {
            if (!form) {
                return false;
            }
            if (const char* ed = form->GetFormEditorID(); ed && ContainsCi(ed, token)) {
                return true;
            }
            if (const char* name = form->GetName(); name && ContainsCi(name, token)) {
                return true;
            }
            return false;
        }

        bool MiscHasKeyword(RE::TESObjectMISC* misc, std::string_view kw) {
            return misc && misc->HasKeywordString(kw);
        }

        bool IsGoldCoin(const model::FormRef& ref) {
            return ref.localId == 0xF && ContainsCi(ref.plugin, "skyrim");
        }

        bool IsJewelryArmor(RE::TESObjectARMO* armor) {
            if (!armor) {
                return false;
            }
            using S = RE::BGSBipedObjectForm::BipedObjectSlot;
            const bool ring = armor->HasPartOf(S::kRing);
            const bool amulet = armor->HasPartOf(S::kAmulet);
            if (!ring && !amulet) {
                return false;
            }
            static constexpr S kBodyish[] = { S::kHead, S::kHair, S::kBody, S::kHands, S::kForearms, S::kFeet,
                S::kCalves, S::kShield, S::kTail, S::kLongHair, S::kCirclet, S::kEars };
            for (auto slot : kBodyish) {
                if (armor->HasPartOf(slot)) {
                    return false;
                }
            }
            return true;
        }

        bool LooksLikeGem(RE::TESObjectMISC* misc) {
            if (!misc) {
                return false;
            }
            if (MiscHasKeyword(misc, "VendorItemGem")) {
                return true;
            }
            static constexpr const char* kGemTokens[] = { "Gem", "Diamond", "Emerald", "Sapphire", "Ruby", "Amethyst",
                "Garnet", "Flawless" };
            for (auto* t : kGemTokens) {
                if (EditorOrNameHas(misc, t)) {
                    return true;
                }
            }
            return false;
        }

        bool LooksLikeSmithing(RE::TESObjectMISC* misc) {
            if (!misc || LooksLikeGem(misc)) {
                return false;
            }
            if (MiscHasKeyword(misc, "VendorItemOreIngot") || MiscHasKeyword(misc, "VendorItemAnimalHide") ||
                MiscHasKeyword(misc, "VendorItemAnimalPart")) {
                return true;
            }
            static constexpr const char* kTokens[] = { "Ingot", "Ore", "Leather", "Hide", "DragonBone", "DragonScale",
                "Bone", "Scale", "Strips", "Firewood", "Charcoal" };
            for (auto* t : kTokens) {
                if (EditorOrNameHas(misc, t)) {
                    return true;
                }
            }
            return false;
        }

        bool IsLotdMuseumMisc(RE::TESObjectMISC* misc, const model::FormRef& ref) {
            if (!misc) {
                return false;
            }
            if (ContainsCi(ref.plugin, "legacyofthedragonborn") || ContainsCi(ref.plugin, "dbm_")) {
                return true;
            }
            if (const char* ed = misc->GetFormEditorID(); ed && ContainsCi(ed, "DBM_")) {
                return true;
            }
            return false;
        }

        bool IsPlayableMisc(RE::TESObjectMISC* misc) {
            if (!misc || !HasUsableName(misc) || misc->GetGoldValue() < 1) {
                return false;
            }
            if ((misc->formFlags & RE::TESObjectMISC::RecordFlags::kNonPlayable) != 0) {
                return false;
            }
            return true;
        }

        // Daedric artifacts, items no vendor buys, and LotD's museum replicas.
        bool IsUnique(RE::TESForm* form, const RE::BGSKeywordForm* keywords) {
            return keywords->HasKeywordString("DaedricArtifact") || keywords->HasKeywordString("VendorNoSale") ||
                   ContainsCi(model::RefOf(form).plugin, kLotd);
        }

        // Child clothing only has models for child races.
        bool FitsAdults(const RE::TESObjectARMO* armor) {
            constexpr RE::FormID kDefaultRace = 0x19;
            constexpr RE::FormID kNordRace = 0x13746;
            const auto adult = [](const RE::TESRace* race) {
                return race && (race->GetFormID() == kDefaultRace || race->GetFormID() == kNordRace);
            };
            for (const auto* addon : armor->armorAddons) {
                if (!addon) {
                    continue;
                }
                if (adult(addon->race)) {
                    return true;
                }
                for (const auto* race : addon->additionalRaces) {
                    if (adult(race)) {
                        return true;
                    }
                }
            }
            return false;
        }

        bool IsLootableWeapon(RE::TESObjectWEAP* weap) {
            if (!weap || !HasUsableName(weap) || weap->GetGoldValue() < 1) {
                return false;
            }
            if (!weap->GetPlayable() || weap->IsBound()) {
                return false;
            }
            // Plain weapons only, so the player has something to enchant. A blank staff does nothing.
            return (weap->formEnchanting != nullptr) == weap->IsStaff() && !IsUnique(weap, weap);
        }

        // Summed strength of helpful magic effects: Magicka, its regeneration and the five schools.
        float MagicStrength(const RE::EnchantmentItem* enchantment) {
            using AV = RE::ActorValue;
            const auto magical = [](AV v) {
                return v == AV::kMagicka || v == AV::kMagickaRate || v == AV::kMagickaRateMult ||
                       (v >= AV::kAlteration && v <= AV::kRestoration) ||
                       (v >= AV::kAlterationModifier && v <= AV::kRestorationModifier) ||
                       (v >= AV::kAlterationPowerModifier && v <= AV::kRestorationPowerModifier);
            };
            float total = 0.0f;
            if (enchantment) {
                for (const auto* effect : enchantment->effects) {
                    const auto* base = effect ? effect->baseEffect : nullptr;
                    if (base && magical(base->data.primaryAV) && !base->IsHostile() && !base->IsDetrimental()) {
                        total += std::fabs(effect->effectItem.magnitude);
                    }
                }
            }
            return total;
        }

        // Anything the player could be handed as gear, enchanted or not.
        bool IsWearableArmor(RE::TESObjectARMO* armor) {
            if (!armor || !HasUsableName(armor) || armor->GetGoldValue() < 1) {
                return false;
            }
            if ((armor->formFlags & RE::TESObjectARMO::RecordFlags::kNonPlayable) != 0) {
                return false;
            }
            // Jewelry goes to collectables, not gear.
            return !IsJewelryArmor(armor) && !IsUnique(armor, armor) && FitsAdults(armor);
        }

        bool IsLootableJewelry(RE::TESObjectARMO* armor) {
            if (!armor || !HasUsableName(armor) || armor->GetGoldValue() < 1) {
                return false;
            }
            if ((armor->formFlags & RE::TESObjectARMO::RecordFlags::kNonPlayable) != 0) {
                return false;
            }
            return IsJewelryArmor(armor);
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

        void BuildGearSets(RE::TESDataHandler* data) {
            if (!data) {
                return;
            }
            g_gearScoring = mission::CurrentScoring();
            const auto& loot = g_gearScoring->loot;
            std::vector<mission::LootPiece> armor;
            std::vector<mission::LootPiece> robes;
            std::vector<mission::LootWeapon> weapons;
            for (auto* form : data->GetFormArray<RE::TESObjectARMO>()) {
                if (!IsWearableArmor(form)) {
                    continue;
                }
                const auto mask = static_cast<std::uint32_t>(form->GetSlotMask().get());
                const auto ref = model::RefOf(form);
                if (mask == 0 || ref.empty()) {
                    continue;
                }
                mission::LootPiece piece{ form->GetFormID(), mask, mission::GearPoints(form), {},
                    mission::GearClassOf(form), static_cast<float>(form->GetArmorRating()) };
                if (form->formEnchanting) {
                    // Plain items leave the player something to enchant. Mages are the exception:
                    // a robe is its enchantment.
                    const float magic = MagicStrength(form->formEnchanting);
                    const auto body = mission::SlotBit(32) | mission::kHeadSlots;
                    if (piece.cls == mission::GearClass::Cloth && magic > 0.0f && (mask & body) != 0) {
                        piece.strength = magic + 0.05f * static_cast<float>(form->GetGoldValue());
                        robes.push_back(std::move(piece));
                    }
                    continue;
                }
                std::vector<std::string> keywords;
                for (const auto* kw : form->GetKeywords()) {
                    if (const char* id = kw ? kw->GetFormEditorID() : nullptr) {
                        keywords.emplace_back(id);
                    }
                }
                piece.key = mission::GearSetKey(ref.plugin, keywords, form->GetName());
                armor.push_back(std::move(piece));
            }
            for (auto* form : data->GetFormArray<RE::TESObjectWEAP>()) {
                if (IsLootableWeapon(form) && !model::RefOf(form).empty()) {
                    const auto cls = mission::GearClassOf(form);
                    weapons.push_back({ form->GetFormID(),
                        mission::GearPoints(form) / mission::WeaponBoost(cls, g_gearScoring->gear), cls });
                }
            }
            const auto armorCount = armor.size();
            g_gear = mission::BuildGearTables(std::move(armor), std::move(weapons), std::move(robes));
            logger::info("Gear loot: {} armor pieces in {} sets ({} loose), {} weapons, {} enchanted robes and hoods",
                armorCount, g_gear.sets.size(), g_gear.loose.size(), g_gear.weapons.size(), g_gear.robes.size());
            for (int t = 1; t <= 5; ++t) {
                for (const auto style : { mission::GearClass::HeavyArmor, mission::GearClass::LightArmor }) {
                    std::string names;
                    for (const auto i : mission::SetsForKit(g_gear, mission::KitTarget(t, t, loot), loot, style)) {
                        const auto& set = g_gear.sets[i];
                        names += std::format("{}{} ({:.0f})", names.empty() ? "" : ", ", set.key, set.value);
                    }
                    logger::info("Gear sets, tier {} {}: {}", t,
                        style == mission::GearClass::HeavyArmor ? "heavy" : "light", names);
                }
            }
        }

        void EnsurePools() {
            if (!g_gearScoring && g_smithingPool.empty() && g_alchemyPool.empty() && g_arcanePool.empty() &&
                g_collectablesPool.empty()) {
                RebuildGearLootPool();
            }
        }

        void PushSorted(std::vector<ValuedPoolEntry>& pool, ValuedPoolEntry e) {
            pool.push_back(std::move(e));
        }

        void SortPool(std::vector<ValuedPoolEntry>& pool) {
            std::sort(pool.begin(), pool.end(),
                [](const ValuedPoolEntry& a, const ValuedPoolEntry& b) { return a.goldValue < b.goldValue; });
        }

        // Value-band + value-weighted spend; cheap units may stack so alchemy feels like a harvest.
        void SpendBudget(mission::ActiveMission& out, std::vector<ValuedPoolEntry>& pool, int budget,
            const char* category, std::mt19937& rng, bool allowStacks) {
            EnsurePools();
            if (pool.empty() || budget < 1) {
                return;
            }
            int remaining = budget;
            int placed = 0;
            const int targetSlots = std::clamp(budget / 90, 2, 5);
            while (remaining > 0 && placed < kMaxPoolItems) {
                std::size_t hi = 0;
                while (hi < pool.size() && pool[hi].goldValue <= remaining) {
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
                    const auto v = pool[i].goldValue;
                    if (v >= bandLo && v <= bandHi) {
                        band.push_back(i);
                    }
                }
                if (band.empty()) {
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
                    weightSum += static_cast<std::uint64_t>(std::max(1, pool[idx].goldValue));
                }
                std::uniform_int_distribution<std::uint64_t> pickW(1, std::max<std::uint64_t>(1, weightSum));
                std::uint64_t roll = pickW(rng);
                std::size_t chosen = band.front();
                for (const auto idx : band) {
                    const auto w = static_cast<std::uint64_t>(std::max(1, pool[idx].goldValue));
                    if (roll <= w) {
                        chosen = idx;
                        break;
                    }
                    roll -= w;
                }

                const auto& e = pool[chosen];
                int count = 1;
                if (allowStacks && e.goldValue > 0) {
                    const int maxByBudget = remaining / e.goldValue;
                    if (maxByBudget > 1 && e.goldValue <= ideal) {
                        count = std::clamp(maxByBudget, 1, kMaxStack);
                    }
                }
                Add(out, e.plugin, e.localId, count, category);
                remaining -= e.goldValue * count;
                ++placed;
            }
        }

        // Returns the fitted pieces, so a relic can favor them over the random ones.
        std::vector<model::FormRef> RollGear(mission::ActiveMission& out, int tier, int rarity, float performance,
            const mission::Scoring& scoring, std::mt19937& rng) {
            EnsurePools();
            std::vector<mission::OwnedKit> team;
            std::vector<std::string> names;
            for (const auto id : out.memberFormIds) {
                auto* actor = ActorByFormId(id);
                if (!actor || scoring.power.gear <= 0.0f) {
                    continue;
                }
                const auto owned = CollectPinnedKit(actor);
                auto best = mission::PickBestKit(owned);
                // A shield they own but have no hand for still counts here, or they'd keep being given more.
                const auto isShield = [](const auto& copy) { return copy.form->IsShield(); };
                if (std::ranges::none_of(best.armor, isShield)) {
                    const mission::GearCopy<RE::TESObjectARMO>* shield = nullptr;
                    for (const auto& copy : owned.armor) {
                        if (isShield(copy) && (!shield || copy.value > shield->value)) {
                            shield = &copy;
                        }
                    }
                    if (shield) {
                        best.armor.push_back(*shield);
                    }
                }
                mission::OwnedKit kit;
                for (const auto& copy : best.weapons) {
                    if (copy.pinned) {
                        kit.weaponLocked = true;
                        if (mission::GearClassOf(copy.form) == mission::GearClass::TwoHanded) {
                            kit.lockedSlots |= mission::SlotBit(39);  // no hand for a shield
                        }
                    }
                }
                for (const auto& copy : best.armor) {
                    if (copy.pinned) {
                        kit.lockedSlots |= static_cast<std::uint32_t>(copy.form->GetSlotMask().get());
                    }
                    kit.armor.push_back({ copy.form->GetFormID(),
                        static_cast<std::uint32_t>(copy.form->GetSlotMask().get()), copy.value / scoring.power.gear });
                }
                kit.weapon = best.weapons.empty() ? 0.0f : best.weapons.front().value / scoring.power.gear;
                kit.wearer = mission::WearerOf(actor);
                kit.spells = scoring.power.spells > 0.0f
                                 ? mission::SpellbookScore(actor, mission::Family::Arcane) / scoring.power.spells
                                 : 0.0f;
                team.push_back(std::move(kit));
                names.emplace_back(actor->GetName());
            }
            const auto roll = mission::RollGearHaul(g_gear, team, tier, rarity, performance, scoring, rng);
            std::vector<model::FormRef> fitted;
            std::string items;
            for (std::size_t i = 0; i < roll.ids.size(); ++i) {
                auto* form = RE::TESForm::LookupByID(roll.ids[i]);
                const auto ref = model::RefOf(form);
                if (ref.empty()) {
                    continue;
                }
                Add(out, ref.plugin, ref.localId, 1, "Gear");
                fitted.push_back(ref);
                const auto owner = roll.owners[i];
                items += std::format("{}{} ({:.0f}, {})", items.empty() ? "" : ", ", form->GetName(),
                    mission::GearPoints(form), owner < 0 ? "anyone" : names[static_cast<std::size_t>(owner)]);
            }
            logger::info("Gear haul: tier {} rarity {} performance {:.2f}, for {}, set {}, {:.0f} points: {}", tier,
                rarity, performance, roll.member < 0 ? "anyone" : names[static_cast<std::size_t>(roll.member)],
                roll.set.empty() ? "none" : roll.set, roll.points, items);

            const auto extra = mission::RollRandomGear(g_gear, tier, rarity, scoring, rng);
            std::string extras;
            for (const auto id : extra.ids) {
                auto* form = RE::TESForm::LookupByID(id);
                const auto ref = model::RefOf(form);
                if (ref.empty()) {
                    continue;
                }
                Add(out, ref.plugin, ref.localId, 1, "Gear");
                extras += std::format("{}{} ({:.0f})", extras.empty() ? "" : ", ", form->GetName(),
                    mission::GearPoints(form));
            }
            logger::info("Gear haul extras: {} random pieces: {}", extra.ids.size(), extras);
            return fitted;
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

        void TryCriticalEnchant(mission::ActiveMission& out, int rarity, float performance,
            const mission::LootScoring& cfg, std::mt19937& rng, const std::vector<model::FormRef>& prefer) {
            EnsurePools();
            if (g_enchPool.empty()) {
                return;
            }
            const float chance = mission::CritEnchantChance(rarity, performance, cfg);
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
            // A relic belongs on gear picked for the team, not on a random piece, when it can.
            std::vector<std::size_t> preferred;
            for (const auto i : candidates) {
                const auto& item = out.loot[i];
                if (std::any_of(prefer.begin(), prefer.end(),
                        [&](const model::FormRef& r) { return r.plugin == item.plugin && r.localId == item.localId; })) {
                    preferred.push_back(i);
                }
            }
            if (!preferred.empty()) {
                candidates = std::move(preferred);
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

    bool IsTeachableMagicSchool(RE::ActorValue av) {
        using AV = RE::ActorValue;
        return av == AV::kAlteration || av == AV::kConjuration || av == AV::kDestruction || av == AV::kIllusion ||
               av == AV::kRestoration;
    }

    void RebuildSpellLearnPool() {
        g_spellPool.clear();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return;
        }
        using ST = RE::MagicSystem::SpellType;
        for (auto* spell : data->GetFormArray<RE::SpellItem>()) {
            if (!spell || !HasUsableName(spell) || spell->GetSpellType() != ST::kSpell) {
                continue;
            }
            const auto school = spell->GetAssociatedSkill();
            if (!IsTeachableMagicSchool(school)) {
                continue;
            }
            std::int32_t minSkill = 0;
            if (auto* effect = spell->GetCostliestEffectItem()) {
                if (effect->baseEffect) {
                    minSkill = effect->baseEffect->GetMinimumSkillLevel();
                }
            }
            if (mission::SpellMinSkillForEffectLevel(minSkill) < 0) {
                continue;  // Master — skip
            }
            const auto ref = model::RefOf(spell);
            if (ref.empty()) {
                continue;
            }
            g_spellPool.push_back({ ref.plugin, ref.localId, school, minSkill });
        }
        logger::info("Spell learn pool: {} teachable spells", g_spellPool.size());
    }

    std::string TryTeachMissionSpell(RE::Actor* actor, RE::ActorValue preferSchoolAv, std::uint32_t seed) {
        if (!actor || g_spellPool.empty() || !mission::ShouldTryLearnSpell(seed)) {
            return {};
        }
        auto* av = actor->AsActorValueOwner();
        if (!av) {
            return {};
        }
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return {};
        }

        RE::ActorValue school = preferSchoolAv;
        if (!IsTeachableMagicSchool(school)) {
            using AV = RE::ActorValue;
            const AV schools[] = { AV::kDestruction, AV::kRestoration, AV::kAlteration, AV::kConjuration, AV::kIllusion };
            float best = -1.0f;
            school = AV::kDestruction;
            for (auto s : schools) {
                const float v = av->GetPermanentActorValue(s);
                if (v > best) {
                    best = v;
                    school = s;
                }
            }
        }

        std::vector<const SpellPoolEntry*> preferred;
        std::vector<const SpellPoolEntry*> fallback;
        preferred.reserve(32);
        fallback.reserve(64);
        for (const auto& entry : g_spellPool) {
            const float skill = av->GetPermanentActorValue(entry.school);
            if (!mission::CanLearnSpellAtSkill(skill, entry.minSkill)) {
                continue;
            }
            auto* form = data->LookupForm(entry.localId, entry.plugin);
            auto* spell = form ? form->As<RE::SpellItem>() : nullptr;
            if (!spell || actor->HasSpell(spell)) {
                continue;
            }
            if (entry.school == school) {
                preferred.push_back(&entry);
            } else {
                fallback.push_back(&entry);
            }
        }
        const auto& pool = !preferred.empty() ? preferred : fallback;
        if (pool.empty()) {
            return {};
        }

        std::mt19937 rng(seed ^ 0x7EACu);
        std::uniform_int_distribution<std::size_t> pick(0, pool.size() - 1);
        const auto* chosen = pool[pick(rng)];
        auto* form = data->LookupForm(chosen->localId, chosen->plugin);
        auto* spell = form ? form->As<RE::SpellItem>() : nullptr;
        if (!spell) {
            return {};
        }
        actor->AddSpell(spell);
        const char* name = spell->GetName();
        return name && name[0] ? std::string(name) : std::string{};
    }

    void RefreshGearSets() {
        // Before the first scan there is nothing to refresh.
        if (g_gearScoring && *g_gearScoring != *mission::CurrentScoring()) {
            BuildGearSets(RE::TESDataHandler::GetSingleton());
        }
    }

    void RebuildGearLootPool() {
        g_smithingPool.clear();
        g_alchemyPool.clear();
        g_arcanePool.clear();
        g_collectablesPool.clear();
        g_enchPool.clear();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) {
            return;
        }

        BuildGearSets(data);
        for (auto* armor : data->GetFormArray<RE::TESObjectARMO>()) {
            const auto ref = model::RefOf(armor);
            if (ref.empty()) {
                continue;
            }
            if (IsLootableJewelry(armor)) {
                PushSorted(g_collectablesPool, { ref.plugin, ref.localId, armor->GetGoldValue() });
            }
        }

        for (auto* gem : data->GetFormArray<RE::TESSoulGem>()) {
            if (!IsPlayableMisc(gem)) {
                continue;
            }
            const auto ref = model::RefOf(gem);
            if (ref.empty() || IsGoldCoin(ref)) {
                continue;
            }
            PushSorted(g_arcanePool, { ref.plugin, ref.localId, gem->GetGoldValue() });
        }

        for (auto* ing : data->GetFormArray<RE::IngredientItem>()) {
            if (!ing || !HasUsableName(ing) || ing->GetGoldValue() < 1) {
                continue;
            }
            const auto ref = model::RefOf(ing);
            if (ref.empty()) {
                continue;
            }
            PushSorted(g_alchemyPool, { ref.plugin, ref.localId, ing->GetGoldValue() });
        }

        for (auto* misc : data->GetFormArray<RE::TESObjectMISC>()) {
            if (!IsPlayableMisc(misc)) {
                continue;
            }
            // Soul gems are TESSoulGem subclass — skip if already classified as soul gem form type.
            if (misc->As<RE::TESSoulGem>()) {
                continue;
            }
            const auto ref = model::RefOf(misc);
            if (ref.empty() || IsGoldCoin(ref)) {
                continue;
            }
            if (LooksLikeSmithing(misc)) {
                PushSorted(g_smithingPool, { ref.plugin, ref.localId, misc->GetGoldValue() });
                continue;
            }
            if (LooksLikeGem(misc) || IsLotdMuseumMisc(misc, ref)) {
                const auto floor = IsLotdMuseumMisc(misc, ref) ? kLotdMiscMinValue : 1;
                if (misc->GetGoldValue() >= floor) {
                    PushSorted(g_collectablesPool, { ref.plugin, ref.localId, misc->GetGoldValue() });
                }
                continue;
            }
            // High-value curios that aren't mats / gems / LotD — personal keepsakes.
            if (misc->GetGoldValue() >= kCurioMinValue) {
                PushSorted(g_collectablesPool, { ref.plugin, ref.localId, misc->GetGoldValue() });
            }
        }

        SortPool(g_smithingPool);
        SortPool(g_alchemyPool);
        SortPool(g_arcanePool);
        SortPool(g_collectablesPool);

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

        logger::info("Critical Success pool: {} enchantments", g_enchPool.size());
        logger::info("Material loot pools: smithing={} alchemy={} arcane={} collectables={}", g_smithingPool.size(),
            g_alchemyPool.size(), g_arcanePool.size(), g_collectablesPool.size());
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
        std::vector<model::FormRef> fittedGear;
        const auto scoring = mission::CurrentScoring();
        const int matBudget = mission::MaterialBudgetAmount(t, rar, perf, scoring->loot);
        for (auto rt : types) {
            switch (rt) {
            case mission::RewardType::Gold:
                goldBonus = true;
                break;
            case mission::RewardType::Experience:
                break;
            case mission::RewardType::Gear:
                fittedGear = RollGear(out, t, rar, perf, *scoring, rng);
                rolledGear = true;
                break;
            case mission::RewardType::Collectables:
                SpendBudget(out, g_collectablesPool, matBudget, "Collectables", rng, true);
                break;
            case mission::RewardType::Smithing:
                SpendBudget(out, g_smithingPool, matBudget, "Smithing", rng, true);
                break;
            case mission::RewardType::Alchemy:
                SpendBudget(out, g_alchemyPool, matBudget, "Alchemy", rng, true);
                break;
            case mission::RewardType::Arcane:
                SpendBudget(out, g_arcanePool, matBudget, "Arcane", rng, true);
                break;
            }
        }
        if (types.empty()) {
            goldBonus = true;
        }
        if (rolledGear) {
            TryCriticalEnchant(out, rar, perf, scoring->loot, rng, fittedGear);
        }
        out.goldLoot = mission::GoldHaulAmount(t, rar, perf, goldBonus, LotdPresent(), scoring->loot);
        (void)family;
    }

    void BuildLootForSuccess(int tier, mission::Family family, mission::ActiveMission& out) {
        using RT = mission::RewardType;
        BuildHaul(tier, 2, { RT::Gold, RT::Collectables, RT::Smithing }, 0.75f, family, out, 0);
    }

    std::vector<mission::SkillGain> ApplySkillXp(RE::Actor* actor, mission::Family family, int tier, float performance,
        RE::ActorValue focusAv, float scale) {
        std::vector<mission::SkillGain> gains;
        if (!actor) {
            return gains;
        }
        auto* av = actor->AsActorValueOwner();
        if (!av) {
            return gains;
        }
        const float bump = mission::SkillXpBump(tier, performance, scale);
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
            mission::MergeSkillGains(gains, SkillLabel(v), applied);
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
        if (focusAv != RE::ActorValue::kNone) {
            // Full primary bump on the starred skill (merges if already in the family mix).
            bumpAv(focusAv, bump);
        }
        return gains;
    }

    int ApplyCharacterLevel(RE::Actor* actor, int levels) {
        if (!actor || levels <= 0) {
            return 0;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return 0;
        }
        auto* npc = actor->GetActorBase();
        if (!npc) {
            return 0;
        }
        const auto playerLevel = static_cast<std::uint16_t>(player->GetLevel());
        int applied = 0;
        for (int i = 0; i < levels; ++i) {
            const auto curLevel = static_cast<std::uint16_t>(actor->GetLevel());
            if (curLevel == 0 || curLevel >= playerLevel) {
                break;
            }
            if (npc->HasPCLevelMult()) {
                npc->SetFlagBit(RE::ACTOR_BASE_DATA::Flag::kPCLevelMult, false, true);
            }
            const auto newLevel = static_cast<std::uint16_t>(curLevel + 1);
            npc->actorData.level = newLevel;
            npc->AddChange(RE::TESNPC::ChangeFlags::kBaseData);

            auto* av = actor->AsActorValueOwner();
            if (av) {
                const auto bump = mission::AttributeBumpForPillar(mission::SkillPillar(actor));
                if (bump.health > 0.0f) {
                    av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kHealth, bump.health);
                }
                if (bump.magicka > 0.0f) {
                    av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kMagicka, bump.magicka);
                }
                if (bump.stamina > 0.0f) {
                    av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kStamina, bump.stamina);
                }
            }
            ++applied;
            NFFA_DEBUG("Character level: {:08X} {} -> {} (pillar {})", actor->GetFormID(), curLevel, newLevel,
                mission::SkillPillar(actor));
        }
        return applied;
    }

    void SetHaulChest(RE::TESObjectREFR* chest) {
        g_haulChest = chest;
        if (chest) {
            logger::info("Haul chest {:08X}", chest->GetFormID());
        }
    }

    RE::TESObjectREFR* HaulChest() { return g_haulChest; }

    void SetHaulReady(bool ready) {
        constexpr RE::FormID kHaulReadyGlobal = 0x89A;
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* global = data ? data->LookupForm<RE::TESGlobal>(kHaulReadyGlobal, "NFFAdventures.esp") : nullptr;
        if (!global) {
            return;
        }
        const float value = ready ? 1.0f : 0.0f;
        if (global->value != value) {
            global->value = value;
            NFFA_DEBUG("HaulReady {}", ready);
        }
    }

    void SetRecipeKnown(RE::FormID globalId, bool known) {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (auto* global = data ? data->LookupForm<RE::TESGlobal>(globalId, "NFFAdventures.esp") : nullptr) {
            global->value = known ? 1.0f : 0.0f;
        }
    }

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
            container->RemoveItem(bound, take, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
            if (item.category == "Recipe") {
                // Knowledge isn't for sale: the note goes to the player.
                if (auto* player = RE::PlayerCharacter::GetSingleton()) {
                    player->AddObjectToContainer(bound, nullptr, take, nullptr);
                }
                continue;
            }
            gold += bound->GetGoldValue() * take;
        }
        return gold;
    }

    std::map<std::string, int> HaulValueByCategory(const mission::ActiveMission& m) {
        std::map<std::string, int> out;
        if (m.goldLoot > 0) {
            out["Gold"] = m.goldLoot;
        }
        auto* data = RE::TESDataHandler::GetSingleton();
        for (const auto& item : m.loot) {
            auto* form = data ? data->LookupForm(item.localId, item.plugin) : nullptr;
            auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
            if (!bound) {
                continue;
            }
            const bool crit = item.enchLocalId != 0 || !item.customName.empty();
            out[item.category.empty() ? "Loot" : item.category] +=
                crit ? CritGoldValue(bound) : bound->GetGoldValue() * item.count;
        }
        return out;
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
