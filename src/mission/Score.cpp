#include "mission/Score.h"

#include "Debug.h"
#include "mission/Chance.h"
#include "mission/GearFormulas.h"
#include "mission/Progression.h"
#include "mission/Resist.h"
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

        // Spells from their own record and any added in play (not their race's).
        template <class Fn>
        void ForEachOwnSpell(RE::Actor* actor, Fn&& fn) {
            const auto* base = actor->GetActorBase();
            if (const auto* data = base && base->actorEffects ? base->actorEffects : nullptr; data && data->spells) {
                for (std::uint32_t i = 0; i < data->numSpells; ++i) {
                    fn(data->spells[i]);
                }
            }
            for (auto* spell : actor->GetActorRuntimeData().addedSpells) {
                fn(spell);
            }
        }

        // Always-on abilities: race, own record, added in play, and perks.
        std::unordered_set<const RE::SpellItem*> AbilitiesOf(RE::Actor* actor) {
            std::unordered_set<const RE::SpellItem*> out;
            const auto consider = [&](const RE::SpellItem* spell) {
                if (spell && spell->GetSpellType() == RE::MagicSystem::SpellType::kAbility) {
                    out.insert(spell);
                }
            };
            ForEachOwnSpell(actor, consider);
            if (const auto* race = actor->GetRace(); race && race->actorEffects && race->actorEffects->spells) {
                for (std::uint32_t i = 0; i < race->actorEffects->numSpells; ++i) {
                    consider(race->actorEffects->spells[i]);
                }
            }
            const auto* base = actor->GetActorBase();
            if (!base || !base->perks) {
                return out;
            }
            std::unordered_set<const RE::BGSPerk*> perks;
            for (std::uint32_t i = 0; i < base->perkCount; ++i) {
                if (const auto* perk = base->perks[i].perk) {
                    perks.insert(perk);
                }
            }
            // Each rank is a perk of its own: with several listed, only the highest counts.
            const auto hasHigherRank = [&](const RE::BGSPerk* perk) {
                int guard = 0;
                for (const auto* next = perk->nextPerk; next && next != perk && guard < 32; next = next->nextPerk, ++guard) {
                    if (perks.contains(next)) {
                        return true;
                    }
                }
                return false;
            };
            for (const auto* perk : perks) {
                if (hasHigherRank(perk)) {
                    continue;
                }
                for (const auto* entry : perk->perkEntries) {
                    if (entry && entry->GetType() == RE::PERK_ENTRY_TYPE::kAbility) {
                        consider(static_cast<const RE::BGSAbilityPerkEntry*>(entry)->ability);
                    }
                }
            }
            return out;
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

    namespace {
        // The copies that can be used at once, pinned ones first, then the best.
        template <class T>
        std::vector<GearCopy<T>> UsableBest(T* form, std::int32_t count, const RE::InventoryEntryData* entry,
            const Wearer& who, const PinTest& isPinned) {
            const GearValuer valuer(form, who);
            if (!valuer.valid || count <= 0) {
                return {};
            }
            const auto usable = UsableCopies(count, valuer.pairs);
            std::vector<GearCopy<T>> copies;
            const auto add = [&](std::int32_t n, const RE::ExtraDataList* list) {
                if (n <= 0) {
                    return;
                }
                GearCopy<T> copy{ form, valuer.Value(list), list };
                copy.pinned = isPinned && isPinned(form, list);
                copies.insert(copies.end(), static_cast<std::size_t>(UsableCopies(n, valuer.pairs)), copy);
            };
            auto plain = count;
            if (entry && entry->extraLists) {
                for (const auto* list : *entry->extraLists) {
                    if (list) {
                        const auto n = std::max(1, list->GetCount());
                        add(n, list);
                        plain -= n;
                    }
                }
            }
            add(plain, nullptr);
            std::ranges::stable_sort(copies, [](const auto& a, const auto& b) {
                return a.pinned != b.pinned ? a.pinned : a.value > b.value;
            });
            if (copies.size() > static_cast<std::size_t>(usable)) {
                copies.resize(static_cast<std::size_t>(usable));
            }
            return copies;
        }
    }

    float GearCopyValue(RE::TESForm* form, const RE::ExtraDataList* list, const Wearer& who) {
        const GearValuer valuer(form, who);
        return valuer.valid ? valuer.Value(list) : 0.0f;
    }

    const RE::EnchantmentItem* EnchantmentOf(const RE::TESForm* form, const RE::ExtraDataList* list) {
        if (const auto* extra = list ? list->GetByType<RE::ExtraEnchantment>() : nullptr; extra && extra->enchantment) {
            return extra->enchantment;
        }
        const auto* item = form ? form->As<RE::TESEnchantableForm>() : nullptr;
        return item ? item->formEnchanting : nullptr;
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
                        kit.armor.push_back({ armor, valuer.Value(list), list });
                    } else {
                        kit.weapons.push_back({ weap, valuer.Value(list), list });
                    }
                }
            }
        }
        return kit;
    }

    Kit CollectKit(RE::Actor* actor, RE::TESObjectREFR* normalChest, const PinTest& isPinned) {
        Kit kit;
        if (!actor) {
            return kit;
        }
        kit.dualWields = CanDualWield(actor);
        const auto who = WearerOf(actor);
        if (normalChest) {
            for (const auto& [form, pair] : normalChest->GetInventory()) {
                if (auto* armor = form ? form->As<RE::TESObjectARMO>() : nullptr) {
                    kit.armor.append_range(UsableBest(armor, pair.first, pair.second.get(), who, isPinned));
                }
            }
        }
        for (const auto& [form, pair] : actor->GetInventory()) {
            auto* armor = form && !normalChest ? form->As<RE::TESObjectARMO>() : nullptr;
            auto* weap = form ? form->As<RE::TESObjectWEAP>() : nullptr;
            if (armor) {
                kit.armor.append_range(UsableBest(armor, pair.first, pair.second.get(), who, isPinned));
            } else if (weap) {
                kit.weapons.append_range(UsableBest(weap, pair.first, pair.second.get(), who, isPinned));
            }
        }
        return kit;
    }

    Kit PickBestKit(const Kit& kit) {
        Kit best;
        best.dualWields = kit.dualWields;
        std::vector<model::ArmorPiece> pieces;
        pieces.reserve(kit.armor.size());
        for (const auto& copy : kit.armor) {
            pieces.push_back({ static_cast<std::uint32_t>(copy.form->GetSlotMask().get()), copy.value, copy.pinned });
        }
        for (const auto i : model::PickWearableSet(pieces)) {
            best.armor.push_back(kit.armor[i]);
        }

        std::vector<WeaponOption> options;
        options.reserve(kit.weapons.size());
        for (const auto& copy : kit.weapons) {
            options.push_back({ GearClassOf(copy.form), copy.value, copy.pinned });
        }
        const auto shield = std::ranges::find_if(best.armor, [](const auto& copy) { return copy.form->IsShield(); });
        const float offHand = CurrentScoring()->gear.offHand;
        const auto plan =
            PlanWeapons(options, shield != best.armor.end() ? shield->value : 0.0f, kit.dualWields, offHand,
                shield != best.armor.end() && shield->pinned);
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
                best.weapons.push_back({ copy.form, copy.value, copy.list, share, use, copy.pinned });
            }
        };
        keep(plan.main, GearUse::Main, 1.0f);
        keep(plan.offHand, GearUse::OffHand, offHand);
        keep(plan.backup, GearUse::Backup, 1.0f);
        return best;
    }

    std::vector<KnownSpell> KnownSpells(RE::Actor* actor) {
        std::vector<KnownSpell> known;
        if (!actor) {
            return known;
        }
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
            known.push_back(
                { spell, static_cast<std::size_t>(it - kSchools.begin()), required, Av(actor, school) });
        };

        ForEachOwnSpell(actor, consider);
        return known;
    }

    float SpellbookScore(const std::vector<KnownSpell>& known, Family family) {
        const auto cfg = CurrentScoring();
        const auto& weights = cfg->spells.schools[static_cast<std::size_t>(family)];
        std::vector<float> points;
        points.reserve(known.size());
        for (const auto& k : known) {
            points.push_back(SpellPoints(k.required, k.skill, weights[k.school], cfg->spells));
        }
        return SpellbookPoints(std::move(points), cfg->spells) * cfg->power.spells;
    }

    float SpellbookScore(RE::Actor* actor, Family family) {
        return SpellbookScore(KnownSpells(actor), family);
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

    float ResistWith(RE::Actor* actor, RE::ActorValue av, const Kit& gear) {
        auto* owner = actor ? actor->AsActorValueOwner() : nullptr;
        if (!owner) {
            return 0.0f;
        }
        // One copy's resist: its own custom enchantment, else the base form's.
        const auto resistOf = [&](const RE::TESObjectARMO* armor, const RE::ExtraDataList* list) {
            return ResistFrom(EnchantmentOf(armor, list), av);
        };
        float value = owner->GetActorValue(av);
        std::unordered_set<const RE::Effect*> listed;
        // Take off what worn armor adds now. The game drops these effects while an actor is far away, so
        // go by the effects themselves: what they have on may not be in the value.
        if (auto* target = actor->AsMagicTarget()) {
            if (auto* effects = target->GetActiveEffectList()) {
                for (const auto* active : *effects) {
                    if (active) {
                        listed.insert(active->effect);
                    }
                    const auto* base = active && active->effect ? active->effect->baseEffect : nullptr;
                    if (!base || base->data.primaryAV != av || !active->source || !active->source->IsArmor() ||
                        active->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled)) {
                        continue;
                    }
                    const float magnitude = std::fabs(active->magnitude);
                    value -= base->IsDetrimental() ? -magnitude : magnitude;
                }
            }
        }
        // It drops their abilities too (race, perks), so put those back.
        if (const bool loaded = actor->Is3DLoaded(); !loaded) {
            std::vector<AbilityResist> abilities;
            for (const auto* spell : AbilitiesOf(actor)) {
                for (const auto* effect : spell->effects) {
                    const auto* base = effect ? effect->baseEffect : nullptr;
                    if (!base || base->data.primaryAV != av) {
                        continue;
                    }
                    const float magnitude = effect->effectItem.magnitude;
                    abilities.push_back({ base->IsDetrimental() ? -magnitude : magnitude,
                        effect->conditions.head != nullptr || base->conditions.head != nullptr,
                        listed.contains(effect) });
                }
            }
            value += DroppedAbilities(loaded, abilities);
        }
        for (const auto& copy : gear.armor) {
            value += resistOf(copy.form, copy.list);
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
