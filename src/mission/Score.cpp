#include "mission/Score.h"

#include "Debug.h"
#include "mission/Chance.h"
#include "mission/GearFormulas.h"
#include "mission/Progression.h"
#include "mission/Scoring.h"
#include "mission/SkillFocus.h"
#include "mission/WeaponPick.h"
#include "model/ArmorPick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace nffa::mission {
    namespace {
        using AV = RE::ActorValue;

        // Permanent = base + lasting mods (training / our mission XP). Skips temporary
        // fortify from worn gear and spells, which often pushed custom followers to a flat 100.
        float Av(RE::Actor* a, AV v) {
            if (!a) {
                return 0.0f;
            }
            auto* owner = a->AsActorValueOwner();
            if (!owner) {
                return 0.0f;
            }
            return owner->GetPermanentActorValue(v);
        }

        // Same order as SpellScoring::schools.
        constexpr std::array kSchools{ AV::kDestruction, AV::kConjuration, AV::kRestoration, AV::kAlteration,
            AV::kIllusion };

        float EnchantmentValue(const RE::EnchantmentItem* enchantment, bool weapon, const GearScoring& cfg) {
            if (!enchantment) {
                return 0.0f;
            }
            float magnitude = 0.0f;
            bool useful = false;
            for (const auto* effect : enchantment->effects) {
                const auto* base = effect ? effect->baseEffect : nullptr;
                // Harmful effects help on a weapon but are a curse on worn armor.
                if (!base || (!weapon && (base->IsHostile() || base->IsDetrimental()))) {
                    continue;
                }
                useful = true;
                magnitude += std::fabs(effect->effectItem.magnitude);
            }
            return useful ? EnchantmentBonus(magnitude, cfg) : 0.0f;
        }

        float ResistFrom(const RE::EnchantmentItem* enchantment, AV av) {
            float sum = 0.0f;
            if (enchantment) {
                for (const auto* effect : enchantment->effects) {
                    const auto* base = effect ? effect->baseEffect : nullptr;
                    if (base && base->data.primaryAV == av) {
                        sum += base->IsDetrimental() ? -effect->effectItem.magnitude : effect->effectItem.magnitude;
                    }
                }
            }
            return sum;
        }

        // One item form, ready to value any of its copies in Power.
        struct GearValuer {
            float base = 0.0f;  // own stats, scaled by how well it suits the wearer
            float fit = 1.0f;
            float enchant = 0.0f;  // the form's own enchantment
            float weight = 0.0f;
            bool weapon = false;
            bool pairs = false;
            bool body = false;
            bool valid = false;
            GearScoring cfg;

            explicit GearValuer(RE::TESForm* form, const Wearer& who) {
                if (!form) {
                    return;
                }
                const auto scoring = CurrentScoring();
                cfg = scoring->gear;
                weight = scoring->power.gear;
                const auto cls = GearClassOf(form);
                fit = Suitability(cls, who, cfg);
                if (auto* armor = form->As<RE::TESObjectARMO>()) {
                    const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                    base = ArmorPieceScore(cls, static_cast<float>(armor->GetArmorRating()),
                               static_cast<float>(armor->GetGoldValue()), mask, who.magic, cfg) *
                           fit;
                    body = (mask & static_cast<std::uint32_t>(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)) != 0;
                    enchant = EnchantmentValue(armor->formEnchanting, false, cfg);
                } else if (auto* weap = form->As<RE::TESObjectWEAP>()) {
                    weapon = true;
                    base = WeaponPieceScore(cls, weap->GetAttackDamage(),
                               static_cast<float>(weap->GetGoldValue()), cfg) *
                           fit;
                    pairs = weap->IsOneHandedSword() || weap->IsOneHandedDagger() || weap->IsOneHandedAxe() ||
                            weap->IsOneHandedMace();
                    enchant = EnchantmentValue(weap->formEnchanting, true, cfg);
                } else {
                    return;
                }
                valid = true;
            }

            // list carries this copy's custom enchantment and tempering; null for a plain copy.
            float Value(const RE::ExtraDataList* list) const {
                float points = base;
                const auto* extra = list ? list->GetByType<RE::ExtraEnchantment>() : nullptr;
                points += extra && extra->enchantment ? EnchantmentValue(extra->enchantment, weapon, cfg) : enchant;
                if (const auto* health = list ? list->GetByType<RE::ExtraHealth>() : nullptr) {
                    points += TemperBonus(health->health, body, cfg) * fit;
                }
                return points * weight;
            }
        };
    }

    GearClass GearClassOf(const RE::TESForm* form) {
        if (const auto* armor = form ? form->As<RE::TESObjectARMO>() : nullptr) {
            return armor->IsShield()     ? GearClass::Shield
                   : armor->IsHeavyArmor() ? GearClass::HeavyArmor
                   : armor->IsLightArmor() ? GearClass::LightArmor
                                           : GearClass::Cloth;
        }
        if (const auto* weap = form ? form->As<RE::TESObjectWEAP>() : nullptr) {
            return weap->IsStaff()                               ? GearClass::Staff
                   : weap->IsBow() || weap->IsCrossbow()           ? GearClass::Bow
                   : weap->IsTwoHandedSword() || weap->IsTwoHandedAxe() ? GearClass::TwoHanded
                                                                        : GearClass::OneHanded;
        }
        return GearClass::Cloth;
    }

    Wearer WearerOf(RE::Actor* actor) {
        Wearer who;
        who.heavyArmor = Av(actor, AV::kHeavyArmor);
        who.lightArmor = Av(actor, AV::kLightArmor);
        who.block = Av(actor, AV::kBlock);
        who.oneHanded = Av(actor, AV::kOneHanded);
        who.twoHanded = Av(actor, AV::kTwoHanded);
        who.archery = Av(actor, AV::kArchery);
        for (const auto school : kSchools) {
            who.magic = std::max(who.magic, Av(actor, school));
        }
        return who;
    }

    bool CanDualWield(RE::Actor* actor) {
        auto* base = actor ? actor->GetActorBase() : nullptr;
        const auto* style = base ? base->GetCombatStyle() : nullptr;
        return style && style->HasFlag(RE::TESCombatStyle::FLAG::kAllowDualWielding);
    }

    std::vector<float> GearCopyValues(RE::TESForm* form, std::int32_t count, const RE::InventoryEntryData* entry,
        const Wearer& who) {
        const GearValuer valuer(form, who);
        if (!valuer.valid || count <= 0) {
            return {};
        }
        std::vector<float> values(
            static_cast<std::size_t>(UsableCopies(count, valuer.pairs)), valuer.Value(nullptr));
        if (entry && entry->extraLists) {
            for (const auto* list : *entry->extraLists) {
                if (!list || !(list->HasType<RE::ExtraEnchantment>() || list->HasType<RE::ExtraHealth>())) {
                    continue;
                }
                const auto copies = UsableCopies(std::min(count, std::max(1, list->GetCount())), valuer.pairs);
                values.insert(values.end(), static_cast<std::size_t>(copies), valuer.Value(list));
            }
        }
        std::sort(values.begin(), values.end(), [](float a, float b) { return a > b; });
        values.resize(static_cast<std::size_t>(UsableCopies(count, valuer.pairs)));
        return values;
    }

    float GearPoints(RE::TESForm* form) {
        const GearValuer valuer(form, {});
        return valuer.valid ? valuer.base + valuer.enchant : 0.0f;
    }

    Kit CollectWornKit(RE::Actor* actor, RE::TESObjectREFR* normalChest) {
        Kit kit;
        if (!actor) {
            return kit;
        }
        const auto who = WearerOf(actor);
        std::unordered_set<RE::FormID> inChest;
        if (normalChest) {
            for (const auto& [form, pair] : normalChest->GetInventory()) {
                if (form && pair.first > 0) {
                    inChest.insert(form->GetFormID());
                }
            }
        }
        for (const auto& [form, pair] : actor->GetInventory()) {
            auto* armor = form ? form->As<RE::TESObjectARMO>() : nullptr;
            auto* weap = form ? form->As<RE::TESObjectWEAP>() : nullptr;
            const auto* entry = pair.second.get();
            if ((!armor && !weap) || pair.first <= 0 || !entry || !entry->extraLists) {
                continue;
            }
            if (armor && normalChest && !inChest.contains(form->GetFormID())) {
                continue;
            }
            const GearValuer valuer(form, who);
            auto left = UsableCopies(pair.first, valuer.pairs);
            for (const auto* list : *entry->extraLists) {
                if (!list) {
                    continue;
                }
                // One list can be worn in both hands when the copies are identical.
                const int hands = (list->HasType<RE::ExtraWorn>() ? 1 : 0) +
                                  (list->HasType<RE::ExtraWornLeft>() ? 1 : 0);
                for (int i = 0; i < hands && left > 0; ++i, --left) {
                    if (armor) {
                        kit.armor.push_back({ armor, valuer.Value(list) });
                    } else {
                        kit.weapons.push_back({ weap, valuer.Value(list) });
                    }
                }
            }
        }
        return kit;
    }

    Kit CollectKit(RE::Actor* actor, RE::TESObjectREFR* normalChest) {
        Kit kit;
        if (!actor) {
            return kit;
        }
        kit.chest = normalChest;
        kit.dualWields = CanDualWield(actor);
        const auto who = WearerOf(actor);
        if (normalChest) {
            for (const auto& [form, pair] : normalChest->GetInventory()) {
                if (auto* armor = form ? form->As<RE::TESObjectARMO>() : nullptr) {
                    for (const float value : GearCopyValues(armor, pair.first, pair.second.get(), who)) {
                        kit.armor.push_back({ armor, value });
                    }
                }
            }
        }
        for (const auto& [form, pair] : actor->GetInventory()) {
            auto* armor = form && !normalChest ? form->As<RE::TESObjectARMO>() : nullptr;
            auto* weap = form ? form->As<RE::TESObjectWEAP>() : nullptr;
            if (!armor && !weap) {
                continue;
            }
            for (const float value : GearCopyValues(form, pair.first, pair.second.get(), who)) {
                if (armor) {
                    kit.armor.push_back({ armor, value });
                } else {
                    kit.weapons.push_back({ weap, value });
                }
            }
        }
        return kit;
    }

    Kit PickBestKit(const Kit& kit) {
        Kit best;
        best.chest = kit.chest;
        best.dualWields = kit.dualWields;
        std::vector<model::ArmorPiece> pieces;
        pieces.reserve(kit.armor.size());
        for (const auto& copy : kit.armor) {
            pieces.push_back({ static_cast<std::uint32_t>(copy.form->GetSlotMask().get()), copy.value });
        }
        for (const auto i : model::PickWearableSet(pieces)) {
            best.armor.push_back(kit.armor[i]);
        }

        std::vector<WeaponOption> options;
        options.reserve(kit.weapons.size());
        for (const auto& copy : kit.weapons) {
            options.push_back({ GearClassOf(copy.form), copy.value });
        }
        const auto shield = std::ranges::find_if(best.armor, [](const auto& copy) { return copy.form->IsShield(); });
        const float offHand = CurrentScoring()->gear.offHand;
        const auto plan =
            PlanWeapons(options, shield != best.armor.end() ? shield->value : 0.0f, kit.dualWields, offHand);
        if (shield != best.armor.end()) {
            if (plan.shield == ShieldUse::None) {
                best.armor.erase(shield);
            } else if (plan.shield == ShieldUse::Backup) {
                shield->use = GearUse::Backup;
            }
        }
        const auto keep = [&](int i, GearUse use, float share) {
            if (i >= 0) {
                const auto& copy = kit.weapons[static_cast<std::size_t>(i)];
                best.weapons.push_back({ copy.form, copy.value, share, use });
            }
        };
        keep(plan.main, GearUse::Main, 1.0f);
        keep(plan.offHand, GearUse::OffHand, offHand);
        keep(plan.backup, GearUse::Backup, 1.0f);
        return best;
    }

    float SpellbookScore(RE::Actor* actor, Family family) {
        if (!actor) {
            return 0.0f;
        }
        const auto cfg = CurrentScoring();
        const auto& weights = cfg->spells.schools[static_cast<std::size_t>(family)];
        std::vector<float> points;
        std::unordered_set<RE::FormID> seen;

        const auto consider = [&](RE::SpellItem* spell) {
            if (!spell || !seen.insert(spell->GetFormID()).second) {
                return;
            }
            if (spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell) {
                return;
            }
            const auto school = spell->GetAssociatedSkill();
            const auto it = std::find(kSchools.begin(), kSchools.end(), school);
            if (it == kSchools.end()) {
                return;
            }
            std::int32_t required = 0;
            if (auto* effect = spell->GetCostliestEffectItem(); effect && effect->baseEffect) {
                required = effect->baseEffect->GetMinimumSkillLevel();
            }
            points.push_back(SpellPoints(required, Av(actor, school),
                weights[static_cast<std::size_t>(it - kSchools.begin())], cfg->spells));
        };

        if (auto* base = actor->GetActorBase()) {
            if (auto* data = base->actorEffects; data && data->spells) {
                for (std::uint32_t i = 0; i < data->numSpells; ++i) {
                    consider(data->spells[i]);
                }
            }
        }
        for (auto* spell : actor->GetActorRuntimeData().addedSpells) {
            consider(spell);
        }
        return SpellbookPoints(std::move(points), cfg->spells) * cfg->power.spells;
    }

    float SkillScore(RE::Actor* actor, Family family) {
        if (!actor) {
            return 0.0f;
        }
        const auto best = [&]<std::size_t N>(const std::array<AV, N>& skills) {
            std::array<float, N> values{};
            std::transform(skills.begin(), skills.end(), values.begin(), [&](AV v) { return Av(actor, v); });
            return BestThree(values);
        };
        switch (family) {
        case Family::Stealth:
            return best(std::array{ AV::kSneak, AV::kLockpicking, AV::kPickpocket, AV::kArchery, AV::kLightArmor });
        case Family::Arcane:
            return best(kSchools);
        case Family::Dig:
            return best(std::array{ AV::kSmithing, AV::kAlchemy, AV::kEnchanting, AV::kSpeech });
        case Family::Social:
            return Av(actor, AV::kSpeech);
        case Family::Combat:
        default:
            return best(std::array{ AV::kOneHanded, AV::kTwoHanded, AV::kArchery, AV::kBlock, AV::kHeavyArmor,
                AV::kLightArmor, AV::kDestruction });
        }
    }

    int SkillPillar(RE::Actor* actor) {
        if (!actor) {
            return 0;
        }
        const float combat = SkillScore(actor, Family::Combat);
        const float stealth = SkillScore(actor, Family::Stealth);
        const float arcane = SkillScore(actor, Family::Arcane);
        const float dig = SkillScore(actor, Family::Dig);
        float best = combat;
        int pillar = 0;
        if (stealth > best) {
            best = stealth;
            pillar = 1;
        }
        if (arcane > best) {
            best = arcane;
            pillar = 2;
        }
        if (dig > best) {
            pillar = 3;
        }
        return pillar;
    }

    MemberPower ScoreMember(RE::Actor* actor, Family family, const Kit& gear) {
        MemberPower m;
        if (!actor) {
            return m;
        }
        m.formId = actor->GetFormID();
        const auto cfg = CurrentScoring();
        m.level = static_cast<float>(actor->GetLevel()) * cfg->power.perLevel;
        m.skills = SkillScore(actor, family) * cfg->power.perSkillPoint;
        for (const auto& copy : gear.armor) {
            m.gear += copy.Power();
        }
        for (const auto& copy : gear.weapons) {
            m.gear += copy.Power();
        }
        m.spells = SpellbookScore(actor, family);
        m.pillar = SkillPillar(actor);
        // Supplies and traits are applied by Engine preview.
        m.total = m.level + m.skills + m.gear + m.spells;
        return m;
    }

    int CopyRank(const RE::ExtraDataList* list) {
        return list ? (list->HasType<RE::ExtraEnchantment>() ? 2 : 0) + (list->HasType<RE::ExtraHealth>() ? 1 : 0)
                    : 0;
    }

    RE::ExtraDataList* BestCopy(const RE::InventoryEntryData* entry) {
        RE::ExtraDataList* pick = nullptr;
        int pickRank = 0;
        if (entry && entry->extraLists) {
            for (auto* list : *entry->extraLists) {
                if (const int rank = CopyRank(list); rank > pickRank) {
                    pick = list;
                    pickRank = rank;
                }
            }
        }
        return pick;
    }

    float ResistWith(RE::Actor* actor, RE::ActorValue av, const Kit& gear) {
        auto* owner = actor ? actor->AsActorValueOwner() : nullptr;
        if (!owner) {
            return 0.0f;
        }
        // One copy's resist: its own custom enchantment, else the base form's.
        const auto resistOf = [&](const RE::TESObjectARMO* armor, const RE::ExtraDataList* list) {
            const auto* extra = list ? list->GetByType<RE::ExtraEnchantment>() : nullptr;
            return ResistFrom(extra && extra->enchantment ? extra->enchantment : armor->formEnchanting, av);
        };
        // The copy they have on (ExtraWorn / ExtraWornLeft), or null for a plain one.
        const auto wornList = [](const RE::InventoryEntryData* entry) -> const RE::ExtraDataList* {
            if (entry && entry->extraLists) {
                for (const auto* list : *entry->extraLists) {
                    if (list && (list->HasType<RE::ExtraWorn>() || list->HasType<RE::ExtraWornLeft>())) {
                        return list;
                    }
                }
            }
            return nullptr;
        };
        float value = owner->GetActorValue(av);  // current: includes what they have on
        const auto isArmor = [](RE::TESBoundObject& o) { return o.IsArmor(); };
        const auto inventory = actor->GetInventory(isArmor);
        for (const auto& [form, pair] : inventory) {
            const auto* armor = form ? form->As<RE::TESObjectARMO>() : nullptr;
            if (armor && pair.second && pair.second->IsWorn()) {
                value -= resistOf(armor, wornList(pair.second.get()));
            }
        }
        // Then the kit's own copies: from the chest if it holds the piece (they wear a plain one), else
        // from inventory, where the kit may swap in a better copy than the one they have on.
        const auto stored = gear.chest ? gear.chest->GetInventory(isArmor) : RE::TESObjectREFR::InventoryItemMap{};
        for (const auto& copy : gear.armor) {
            const RE::InventoryEntryData* entry = nullptr;
            if (const auto kept = stored.find(copy.form); kept != stored.end()) {
                entry = kept->second.second.get();
            } else if (const auto own = inventory.find(copy.form); own != inventory.end()) {
                entry = own->second.second.get();
            }
            value += resistOf(copy.form, BestCopy(entry));
        }
        return value;
    }

    bool DemandMet(const std::vector<RE::Actor*>& actors, const std::vector<Kit>& gear, const SkillDemand& demand) {
        const auto av = static_cast<RE::ActorValue>(demand.actorValue);
        const bool resist = IsResistanceAv(demand.actorValue);
        // Skills pool across the party (16+16 meets a 32 Restoration gate).
        // Resists stay personal — one member must clear the threshold.
        float skillSum = 0.0f;
        for (std::size_t i = 0; i < actors.size(); ++i) {
            auto* a = actors[i];
            if (!a) {
                continue;
            }
            auto* owner = a->AsActorValueOwner();
            if (!owner) {
                continue;
            }
            // Skills: permanent (ignore temp fortify). Resists: current (gear counts).
            const float value = resist ? ResistWith(a, av, gear[i]) : owner->GetPermanentActorValue(av);
            if (resist) {
                if (value >= demand.minimum) {
                    return true;
                }
            } else {
                skillSum += value;
            }
        }
        return !resist && skillSum >= demand.minimum;
    }

    float TeamPower(const std::vector<MemberPower>& members) {
        float sum = 0.0f;
        std::unordered_set<int> pillars;
        for (const auto& m : members) {
            sum += m.total;
            pillars.insert(m.pillar);
        }
        return pillars.size() > 1 ? sum * CurrentScoring()->team.mixedSpecialties : sum;
    }
}
