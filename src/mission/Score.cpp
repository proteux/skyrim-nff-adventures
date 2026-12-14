#include "mission/Score.h"

#include "Debug.h"
#include "mission/Chance.h"
#include "mission/GearFormulas.h"
#include "mission/Progression.h"
#include "mission/Scoring.h"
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

        float SpellPoints(RE::SpellItem* spell, const SpellScoring& cfg) {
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
            return SpellTierPoints(gate, cfg);
        }

        // One item form, ready to value any of its copies in Power.
        struct GearValuer {
            float base = 0.0f;
            float enchant = 0.0f;  // the form's own enchantment
            float weight = 0.0f;
            bool weapon = false;
            bool pairs = false;
            bool body = false;
            bool valid = false;
            GearScoring cfg;

            explicit GearValuer(RE::TESForm* form) {
                if (!form) {
                    return;
                }
                const auto scoring = CurrentScoring();
                cfg = scoring->gear;
                weight = scoring->power.gear;
                if (auto* armor = form->As<RE::TESObjectARMO>()) {
                    base = ArmorPieceScore(static_cast<float>(armor->GetArmorRating()),
                        static_cast<float>(armor->GetGoldValue()), cfg);
                    const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                    pairs = (mask & model::kRingBit) != 0;
                    body = (mask & static_cast<std::uint32_t>(RE::BGSBipedObjectForm::BipedObjectSlot::kBody)) != 0;
                    enchant = EnchantmentValue(armor->formEnchanting, false, cfg);
                } else if (auto* weap = form->As<RE::TESObjectWEAP>()) {
                    weapon = true;
                    base = WeaponPieceScore(weap->GetAttackDamage(), static_cast<float>(weap->GetGoldValue()),
                        weap->IsStaff(), cfg);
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
                    points += TemperBonus(health->health, body, cfg);
                }
                return points * weight;
            }
        };
    }

    std::vector<float> GearCopyValues(RE::TESForm* form, std::int32_t count, const RE::InventoryEntryData* entry) {
        const GearValuer valuer(form);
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
        const GearValuer valuer(form);
        return valuer.valid ? valuer.base + valuer.enchant : 0.0f;
    }

    Kit CollectWornKit(RE::Actor* actor, RE::TESObjectREFR* normalChest) {
        Kit kit;
        if (!actor) {
            return kit;
        }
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
            const GearValuer valuer(form);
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
        const auto cfg = CurrentScoring();
        float raw = 0.0f;
        std::unordered_set<RE::FormID> seen;

        const auto consider = [&](RE::SpellItem* spell) {
            if (!spell || !seen.insert(spell->GetFormID()).second) {
                return;
            }
            raw += SpellPoints(spell, cfg->spells);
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
        return SpellbookScoreFromRaw(raw, cfg->spells) * cfg->power.spells;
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
        const auto cfg = CurrentScoring();
        m.level = static_cast<float>(actor->GetLevel()) * cfg->power.perLevel;
        m.skills = SkillScore(actor, family) * cfg->power.perSkillPoint;
        const auto worn = CollectWornKit(actor, normalChest);
        for (const auto& copy : worn.armor) {
            m.gear += copy.value;
        }
        for (const auto& copy : worn.weapons) {
            m.gear += copy.value;
        }
        m.spells = SpellbookScore(actor);
        m.pillar = SkillPillar(actor);
        // Supplies and traits are applied by Engine preview.
        m.total = m.level + m.skills + m.gear + m.spells;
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
            out.demandsMet.assign(offer.demands.size(), false);
            return out;
        }

        float sum = 0.0f;
        std::unordered_set<int> pillars;
        for (const auto& m : members) {
            sum += m.total;
            pillars.insert(m.pillar);
        }
        const auto cfg = CurrentScoring();
        const float diversity = pillars.size() > 1 ? cfg->team.mixedSpecialties : 1.0f;
        out.teamPower = sum * diversity;

        out.gateFactor = 1.0f;
        out.demandsMet.assign(offer.demands.size(), false);  // Engine/Preview fill from DemandMet
        out.successChance = SuccessChance(out.teamPower, out.gateFactor, offer.requirement, cfg->odds);
        return out;
    }
}
