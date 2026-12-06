#include "mission/Score.h"

#include "Debug.h"
#include "mission/Chance.h"
#include "mission/GearFormulas.h"
#include "mission/Progression.h"
#include "mission/SkillFocus.h"

#include <algorithm>
#include <unordered_set>
#include <vector>

namespace nffa::mission {
    namespace {
        using AV = RE::ActorValue;
        // Matches NDND: two rings share BIPED ring bit 0x40.
        constexpr std::uint32_t kRingMask = 0x00000040u;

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

        float ArmorValue(RE::TESObjectARMO* armor) {
            if (!armor) {
                return 0.0f;
            }
            return ArmorPieceScore(static_cast<float>(armor->GetArmorRating()),
                static_cast<float>(armor->GetGoldValue()));
        }

        float WeaponValue(RE::TESObjectWEAP* weap) {
            if (!weap) {
                return 0.0f;
            }
            return WeaponPieceScore(weap->GetAttackDamage(), static_cast<float>(weap->GetGoldValue()),
                weap->IsStaff());
        }

        // One worn set: best non-overlapping armor (2 rings ok) + up to two best weapons.
        float ScoreEquippableKit(const std::vector<RE::TESObjectARMO*>& armors,
                                 const std::vector<RE::TESObjectWEAP*>& weapons) {
            struct Piece {
                RE::TESObjectARMO* armor = nullptr;
                float value = 0.0f;
                std::uint32_t mask = 0;
            };
            std::vector<Piece> pieces;
            pieces.reserve(armors.size());
            for (auto* armor : armors) {
                if (!armor) {
                    continue;
                }
                const auto mask = static_cast<std::uint32_t>(armor->GetSlotMask().get());
                if (mask == 0) {
                    continue;
                }
                pieces.push_back({ armor, ArmorValue(armor), mask });
            }
            std::sort(pieces.begin(), pieces.end(),
                [](const Piece& a, const Piece& b) { return a.value > b.value; });

            float score = 0.0f;
            std::uint32_t taken = 0;
            int rings = 0;
            for (const auto& p : pieces) {
                const std::uint32_t overlap = taken & p.mask;
                const bool usesRing = (p.mask & kRingMask) != 0;
                const bool blocked =
                    (overlap != 0 && overlap != kRingMask) || (usesRing && rings >= 2);
                if (blocked) {
                    continue;
                }
                score += p.value;
                if (usesRing) {
                    ++rings;
                }
                taken |= p.mask;
            }

            std::vector<float> weaponVals;
            weaponVals.reserve(weapons.size());
            for (auto* weap : weapons) {
                if (weap) {
                    weaponVals.push_back(WeaponValue(weap));
                }
            }
            std::sort(weaponVals.begin(), weaponVals.end(), [](float a, float b) { return a > b; });
            for (std::size_t i = 0; i < weaponVals.size() && i < 2; ++i) {
                score += weaponVals[i];
            }
            return score;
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

    float GearScoreFromChest(RE::TESObjectREFR* chest) {
        if (!chest) {
            return 0.0f;
        }
        std::vector<RE::TESObjectARMO*> armors;
        for (const auto& [form, pair] : chest->GetInventory()) {
            if (!form || pair.first <= 0) {
                continue;
            }
            if (auto* armor = form->As<RE::TESObjectARMO>()) {
                armors.push_back(armor);
            }
        }
        return ScoreEquippableKit(armors, {});
    }

    float GearScoreFromInventory(RE::Actor* actor) {
        if (!actor) {
            return 0.0f;
        }
        std::vector<RE::TESObjectARMO*> armors;
        std::vector<RE::TESObjectWEAP*> weapons;
        for (const auto& [form, pair] : actor->GetInventory()) {
            if (!form || pair.first <= 0) {
                continue;
            }
            if (auto* armor = form->As<RE::TESObjectARMO>()) {
                armors.push_back(armor);
            } else if (auto* weap = form->As<RE::TESObjectWEAP>()) {
                weapons.push_back(weap);
            }
        }
        return ScoreEquippableKit(armors, weapons);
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
        // Armor: Normal chest when present, else inventory. Weapons: always inventory.
        std::vector<RE::TESObjectARMO*> armors;
        std::vector<RE::TESObjectWEAP*> weapons;
        if (normalChest) {
            for (const auto& [form, pair] : normalChest->GetInventory()) {
                if (!form || pair.first <= 0) {
                    continue;
                }
                if (auto* armor = form->As<RE::TESObjectARMO>()) {
                    armors.push_back(armor);
                }
            }
        } else {
            for (const auto& [form, pair] : actor->GetInventory()) {
                if (!form || pair.first <= 0) {
                    continue;
                }
                if (auto* armor = form->As<RE::TESObjectARMO>()) {
                    armors.push_back(armor);
                }
            }
        }
        for (const auto& [form, pair] : actor->GetInventory()) {
            if (!form || pair.first <= 0) {
                continue;
            }
            if (auto* weap = form->As<RE::TESObjectWEAP>()) {
                weapons.push_back(weap);
            }
        }
        m.gear = ScoreEquippableKit(armors, weapons);
        m.gear += SpellbookScore(actor);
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
