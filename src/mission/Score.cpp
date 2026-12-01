#include "mission/Score.h"

#include "Debug.h"
#include "mission/Chance.h"
#include "mission/Progression.h"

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

        float ArmorValue(RE::TESObjectARMO* armor) {
            if (!armor) {
                return 0.0f;
            }
            float v = static_cast<float>(armor->GetArmorRating());
            v += static_cast<float>(armor->GetGoldValue()) * 0.02f;
            return v;
        }

        float WeaponValue(RE::TESObjectWEAP* weap) {
            if (!weap) {
                return 0.0f;
            }
            float v = weap->GetAttackDamage();
            v += static_cast<float>(weap->GetGoldValue()) * 0.02f;
            return v;
        }
    }

    float GearScoreFromChest(RE::TESObjectREFR* chest) {
        if (!chest) {
            return 0.0f;
        }
        const auto inv = chest->GetInventory();
        float score = 0.0f;
        for (const auto& [form, pair] : inv) {
            if (!form || pair.first <= 0) {
                continue;
            }
            if (auto* armor = form->As<RE::TESObjectARMO>()) {
                score += ArmorValue(armor) * static_cast<float>(pair.first);
            } else if (auto* weap = form->As<RE::TESObjectWEAP>()) {
                score += WeaponValue(weap) * static_cast<float>(pair.first);
            }
        }
        return score;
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
            return (Av(actor, AV::kOneHanded) + Av(actor, AV::kTwoHanded) + Av(actor, AV::kArchery) + Av(actor, AV::kBlock) +
                       Av(actor, AV::kHeavyArmor) + Av(actor, AV::kLightArmor)) /
                   6.0f;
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
        m.gear = GearScoreFromChest(normalChest);
        if (m.gear <= 0.0f) {
            // Fallback until Normal chest is resolved via Papyrus.
            if (auto* changes = actor->GetInventoryChanges(); changes && changes->entryList) {
                for (auto* entry : *changes->entryList) {
                    if (!entry || !entry->object || entry->countDelta <= 0) {
                        continue;
                    }
                    if (auto* armor = entry->object->As<RE::TESObjectARMO>()) {
                        m.gear += ArmorValue(armor);
                    } else if (auto* weap = entry->object->As<RE::TESObjectWEAP>()) {
                        m.gear += WeaponValue(weap);
                    }
                }
            }
        }
        m.pillar = SkillPillar(actor);
        m.total = m.level * 2.0f + m.skills * 1.5f + m.gear * 0.5f;
        return m;
    }

    bool DemandMet(const std::vector<RE::Actor*>& actors, const SkillDemand& demand) {
        const auto av = static_cast<RE::ActorValue>(demand.actorValue);
        const bool resist = IsResistanceAv(demand.actorValue);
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
            if (value >= demand.minimum) {
                return true;
            }
        }
        return false;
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
