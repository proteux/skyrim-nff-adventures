#include "mission/Score.h"

#include "Debug.h"
#include "mission/Chance.h"
#include "mission/GearFormulas.h"
#include "mission/Progression.h"
#include "mission/SkillFocus.h"
#include "model/ArmorPick.h"

#include <algorithm>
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

        bool IsTeachableSchool(AV school) {
            return school == AV::kAlteration || school == AV::kConjuration || school == AV::kDestruction ||
                   school == AV::kIllusion || school == AV::kRestoration;
        }

        float EnchantmentValue(const RE::EnchantmentItem* enchantment, bool weapon) {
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
            return useful ? EnchantmentBonus(magnitude) : 0.0f;
        }

        float SpellPoints(RE::SpellItem* spell) {
            if (!spell || spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell) {
                return 0.0f;
            }
            if (!IsTeachableSchool(spell->GetAssociatedSkill())) {
                return 0.0f;
            }
            std::int32_t minSkill = 0;
            if (auto* effect = spell->GetCostliestEffectItem(); effect && effect->baseEffect) {
                minSkill = effect->baseEffect->GetMinimumSkillLevel();
            }
            const auto gate = SpellMinSkillForEffectLevel(minSkill);
            return SpellTierPoints(gate);
        }
    }

    std::vector<float> GearCopyValues(RE::TESForm* form, std::int32_t count, const RE::InventoryEntryData* entry) {
        if (!form || count <= 0) {
            return {};
        }
        float base = 0.0f;
        bool pairs = false;
        const RE::EnchantmentItem* builtIn = nullptr;
        auto* weap = form->As<RE::TESObjectWEAP>();
        if (auto* armor = form->As<RE::TESObjectARMO>()) {
            base = ArmorPieceScore(static_cast<float>(armor->GetArmorRating()),
                static_cast<float>(armor->GetGoldValue()));
            pairs = (static_cast<std::uint32_t>(armor->GetSlotMask().get()) & model::kRingBit) != 0;
            builtIn = armor->formEnchanting;
        } else if (weap) {
            base = WeaponPieceScore(weap->GetAttackDamage(), static_cast<float>(weap->GetGoldValue()),
                weap->IsStaff());
            pairs = weap->IsOneHandedSword() || weap->IsOneHandedDagger() || weap->IsOneHandedAxe() ||
                    weap->IsOneHandedMace();
            builtIn = weap->formEnchanting;
        } else {
            return {};
        }

        const bool isWeapon = weap != nullptr;
        std::vector<float> values(static_cast<std::size_t>(UsableCopies(count, pairs)),
            base + EnchantmentValue(builtIn, isWeapon));
        if (entry && entry->extraLists) {
            for (const auto* list : *entry->extraLists) {
                const auto* extra = list ? list->GetByType<RE::ExtraEnchantment>() : nullptr;
                if (!extra || !extra->enchantment) {
                    continue;
                }
                const auto copies = UsableCopies(std::min(count, std::max(1, list->GetCount())), pairs);
                values.insert(values.end(), static_cast<std::size_t>(copies),
                    base + EnchantmentValue(extra->enchantment, isWeapon));
            }
        }
        std::sort(values.begin(), values.end(), [](float a, float b) { return a > b; });
        values.resize(static_cast<std::size_t>(UsableCopies(count, pairs)));
        return values;
    }

    Kit CollectKit(RE::Actor* actor, RE::TESObjectREFR* normalChest) {
        Kit kit;
        if (!actor) {
            return kit;
        }
        if (normalChest) {
            for (const auto& [form, pair] : normalChest->GetInventory()) {
                if (auto* armor = form ? form->As<RE::TESObjectARMO>() : nullptr) {
                    for (const float value : GearCopyValues(armor, pair.first, nullptr)) {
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
            for (const float value : GearCopyValues(form, pair.first, pair.second.get())) {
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
        std::vector<model::ArmorPiece> pieces;
        pieces.reserve(kit.armor.size());
        for (const auto& copy : kit.armor) {
            pieces.push_back({ static_cast<std::uint32_t>(copy.form->GetSlotMask().get()), copy.value });
        }
        for (const auto i : model::PickWearableSet(pieces)) {
            best.armor.push_back(kit.armor[i]);
        }
        best.weapons = kit.weapons;
        std::stable_sort(best.weapons.begin(), best.weapons.end(),
            [](const auto& a, const auto& b) { return a.value > b.value; });
        if (best.weapons.size() > 2) {
            best.weapons.resize(2);
        }
        return best;
    }

    float SpellbookScore(RE::Actor* actor) {
        if (!actor) {
            return 0.0f;
        }
        float raw = 0.0f;
        std::unordered_set<RE::FormID> seen;

        const auto consider = [&](RE::SpellItem* spell) {
            if (!spell || !seen.insert(spell->GetFormID()).second) {
                return;
            }
            raw += SpellPoints(spell);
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
        return SpellbookScoreFromRaw(raw);
    }

    float SkillScore(RE::Actor* actor, Family family) {
        if (!actor) {
            return 0.0f;
        }
        switch (family) {
        case Family::Stealth:
            return (Av(actor, AV::kSneak) + Av(actor, AV::kLockpicking) + Av(actor, AV::kPickpocket)) / 3.0f;
        case Family::Arcane:
            return (Av(actor, AV::kDestruction) + Av(actor, AV::kConjuration) + Av(actor, AV::kRestoration) +
                       Av(actor, AV::kAlteration) + Av(actor, AV::kIllusion)) /
                   5.0f;
        case Family::Dig:
            return (Av(actor, AV::kSmithing) + Av(actor, AV::kAlchemy) + Av(actor, AV::kEnchanting) + Av(actor, AV::kSpeech)) /
                   4.0f;
        case Family::Social:
            return Av(actor, AV::kSpeech);
        case Family::Combat:
        default:
            return CombatSkillBlend(Av(actor, AV::kOneHanded), Av(actor, AV::kTwoHanded), Av(actor, AV::kArchery),
                Av(actor, AV::kDestruction), Av(actor, AV::kBlock), Av(actor, AV::kHeavyArmor),
                Av(actor, AV::kLightArmor));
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

    MemberPower ScoreMember(RE::Actor* actor, Family family, RE::TESObjectREFR* normalChest) {
        MemberPower m;
        if (!actor) {
            return m;
        }
        m.formId = actor->GetFormID();
        m.level = static_cast<float>(actor->GetLevel());
        m.skills = SkillScore(actor, family);
        const auto best = PickBestKit(CollectKit(actor, normalChest));
        for (const auto& copy : best.armor) {
            m.gear += copy.value;
        }
        for (const auto& copy : best.weapons) {
            m.gear += copy.value;
        }
        m.spells = SpellbookScore(actor);
        m.gear += m.spells;
        m.pillar = SkillPillar(actor);
        // Consumable power is applied by Engine preview after packing lookup.
        m.total = m.level * 2.0f + m.skills * 1.5f + m.gear * 0.5f + m.consumable;
        return m;
    }

    bool DemandMet(const std::vector<RE::Actor*>& actors, const SkillDemand& demand) {
        const auto av = static_cast<RE::ActorValue>(demand.actorValue);
        const bool resist = IsResistanceAv(demand.actorValue);
        // Skills pool across the party (16+16 meets a 32 Restoration gate).
        // Resists stay personal — one member must clear the threshold.
        float skillSum = 0.0f;
        for (auto* a : actors) {
            if (!a) {
                continue;
            }
            auto* owner = a->AsActorValueOwner();
            if (!owner) {
                continue;
            }
            // Skills: permanent (ignore temp fortify). Resists: current (worn gear counts).
            const float value = resist ? owner->GetActorValue(av) : owner->GetPermanentActorValue(av);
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

    TeamScore ScoreTeam(const std::vector<MemberPower>& members, const MissionOffer& offer) {
        TeamScore out;
        const std::size_t n = members.size();
        if (n == 0) {
            out.successChance = 0.0f;
            out.undersizeFactor = UndersizeFactor(0);
            out.demandsMet.assign(offer.demands.size(), false);
            return out;
        }

        float sum = 0.0f;
        std::unordered_set<int> pillars;
        for (const auto& m : members) {
            sum += m.total;
            pillars.insert(m.pillar);
        }
        const float diversity = pillars.size() > 1 ? 1.08f : 1.0f;
        out.undersizeFactor = UndersizeFactor(n);
        out.teamPower = sum * diversity * out.undersizeFactor;

        out.gateFactor = 1.0f;
        out.demandsMet.assign(offer.demands.size(), false);  // Engine/Preview fill from DemandMet
        out.successChance = SuccessChance(out.teamPower, out.gateFactor, offer.requirement);
        return out;
    }
}
