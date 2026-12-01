#include "mutation/Apply.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Rewards.h"
#include "model/FormRef.h"
#include "mutation/SoftDeps.h"
#include "portrait/SKEEBodyMorph.h"

#include <algorithm>

namespace nffa::mutation {
    namespace {
        skee::IBodyMorphInterface* g_morph = nullptr;
        constexpr const char* kMorphKey = "NFFA";

        constexpr RE::FormID kGoldRing = 0x877A7;
        constexpr RE::FormID kSkooma = 0x57A7A;
        constexpr RE::FormID kAle = 0x34C5E;
        constexpr RE::FormID kSanguinareVampiris = 0xB8780;

        // PluginGen local IDs — Constant Ability + FX Persist Hit Shader (vanilla EFSH).
        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr RE::FormID kDivineFavorAb = 0x841;
        constexpr RE::FormID kArcaneAttunedAb = 0x843;
        constexpr RE::FormID kShadowSoftAb = 0x845;
        constexpr RE::FormID kWoodswalkerAb = 0x847;

        void SetMorph(RE::Actor* actor, const char* name, float v) {
            if (!g_morph || !actor) {
                return;
            }
            g_morph->SetMorph(actor, name, kMorphKey, v);
            g_morph->ApplyBodyMorphs(actor, true);
            g_morph->UpdateModelWeight(actor, false);
        }

        void ClearOurMorphs(RE::Actor* actor) {
            if (!g_morph || !actor) {
                return;
            }
            for (const char* n : { "BigTorso", "ChubbyArms", "ChubbyLegs", "Skinny", "MuscleAbs", "MuscleArms",
                     "MuscleLegs" }) {
                g_morph->ClearMorph(actor, n, kMorphKey);
            }
            g_morph->ApplyBodyMorphs(actor, true);
            g_morph->UpdateModelWeight(actor, false);
        }

        void ApplyBody(RE::Actor* actor, const FollowerState& state) {
            if (!g_morph) {
                return;
            }
            ClearOurMorphs(actor);
            if (state.Has(MutId::BodyHeavy)) {
                SetMorph(actor, "BigTorso", 0.55f);
                SetMorph(actor, "ChubbyArms", 0.4f);
                SetMorph(actor, "ChubbyLegs", 0.4f);
            } else if (state.Has(MutId::BodyGaunt)) {
                SetMorph(actor, "Skinny", 0.6f);
            } else if (state.Has(MutId::BodyMuscle)) {
                SetMorph(actor, "MuscleAbs", 0.5f);
                SetMorph(actor, "MuscleArms", 0.45f);
                SetMorph(actor, "MuscleLegs", 0.4f);
            }
            if (state.Has(MutId::HagravenBargain)) {
                SetMorph(actor, "Skinny", 0.25f);
            }
        }

        void ApplyAvTweaksOnce(RE::Actor* actor, const FollowerState& state) {
            if (!actor) {
                return;
            }
            auto* av = actor->AsActorValueOwner();
            if (!av) {
                return;
            }
            if (state.Has(MutId::Limp)) {
                av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kSpeedMult, -8.0f);
            }
            if (state.Has(MutId::SkillQuirkCombat)) {
                game::ApplySkillXp(actor, mission::Family::Combat, 2);
            }
            if (state.Has(MutId::SkillQuirkStealth)) {
                game::ApplySkillXp(actor, mission::Family::Stealth, 2);
            }
            if (state.Has(MutId::SkillQuirkArcane)) {
                game::ApplySkillXp(actor, mission::Family::Arcane, 2);
            }
            if (state.Has(MutId::SkillQuirkDig)) {
                game::ApplySkillXp(actor, mission::Family::Dig, 2);
            }
            if (state.Has(MutId::SkillQuirkSocial)) {
                game::ApplySkillXp(actor, mission::Family::Social, 2);
            }
            if (state.Has(MutId::BattleHardened)) {
                game::ApplySkillXp(actor, mission::Family::Combat, 2);
            }
        }

        void SyncBoonAbility(RE::Actor* actor, bool hasMut, RE::FormID localId) {
            if (!actor) {
                return;
            }
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) {
                return;
            }
            auto* form = data->LookupForm(localId, kEsp);
            auto* spell = form ? form->As<RE::SpellItem>() : nullptr;
            if (!spell) {
                return;
            }
            const bool hasSpell = actor->HasSpell(spell);
            if (hasMut && !hasSpell) {
                actor->AddSpell(spell);
            } else if (!hasMut && hasSpell) {
                actor->RemoveSpell(spell);
            }
        }

        void ApplyBoonAbilities(RE::Actor* actor, const FollowerState& state) {
            SyncBoonAbility(actor, state.Has(MutId::DivineFavor), kDivineFavorAb);
            SyncBoonAbility(actor, state.Has(MutId::ArcaneAttuned), kArcaneAttunedAb);
            SyncBoonAbility(actor, state.Has(MutId::ShadowSoft), kShadowSoftAb);
            SyncBoonAbility(actor, state.Has(MutId::Woodswalker), kWoodswalkerAb);
        }

        void AddToChestOrActor(RE::Actor* actor, RE::TESBoundObject* bound, std::int32_t count) {
            if (!actor || !bound || count <= 0) {
                return;
            }
            if (auto* chest = game::NormalOutfitChest(actor)) {
                chest->AddObjectToContainer(bound, nullptr, count, nullptr);
                return;
            }
            actor->AddObjectToContainer(bound, nullptr, count, nullptr);
        }

        void ApplyGear(RE::Actor* actor, FollowerState& state) {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!actor || !data) {
                return;
            }
            for (auto& g : state.gear) {
                if (g.removeInstead) {
                    auto* chest = game::NormalOutfitChest(actor);
                    RE::TESObjectREFR* container = chest ? static_cast<RE::TESObjectREFR*>(chest)
                                                        : static_cast<RE::TESObjectREFR*>(actor);
                    const auto inv = container->GetInventory();
                    RE::TESBoundObject* victim = nullptr;
                    for (const auto& [form, pair] : inv) {
                        if (!form || pair.first <= 0) {
                            continue;
                        }
                        if (form->As<RE::TESObjectWEAP>() || form->As<RE::TESObjectARMO>()) {
                            victim = form->As<RE::TESBoundObject>();
                            break;
                        }
                    }
                    if (victim) {
                        container->RemoveItem(victim, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                    }
                    g.removeInstead = false;
                    g.count = 0;
                    continue;
                }
                if (g.localId == 0 || g.count <= 0) {
                    continue;
                }
                auto* form = data->LookupForm(g.localId, g.plugin);
                auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
                if (!bound) {
                    continue;
                }
                auto* chest = game::NormalOutfitChest(actor);
                RE::TESObjectREFR* container = chest ? static_cast<RE::TESObjectREFR*>(chest)
                                                    : static_cast<RE::TESObjectREFR*>(actor);
                std::int32_t have = 0;
                if (container) {
                    const auto inv = container->GetInventory();
                    for (const auto& [f, pair] : inv) {
                        if (f == bound) {
                            have = pair.first;
                            break;
                        }
                    }
                }
                if (have < g.count) {
                    AddToChestOrActor(actor, bound, g.count - have);
                }
            }
        }

        void ApplyVampireWere(RE::Actor* actor, FollowerState& state) {
            if (!actor) {
                return;
            }
            const auto& d = Deps();

            if (state.Has(MutId::VampireReal)) {
                if (d.VampireOverhaul()) {
                    state.muts.erase(std::remove(state.muts.begin(), state.muts.end(), MutId::VampireReal),
                        state.muts.end());
                    state.Add(MutId::VampireCosmetic);
                    logger::info("Mutation: VampireReal -> Cosmetic (vampire overhaul present)");
                } else if (auto* disease = RE::TESForm::LookupByID<RE::SpellItem>(kSanguinareVampiris)) {
                    actor->AddSpell(disease);
                }
            }

            if (state.Has(MutId::WereReal)) {
                // NPC beast-race swap is unsafe; always cosmetic for drop-in compatibility.
                state.muts.erase(std::remove(state.muts.begin(), state.muts.end(), MutId::WereReal), state.muts.end());
                state.Add(MutId::WereCosmetic);
                if (d.WereOverhaul()) {
                    logger::info("Mutation: WereReal -> Cosmetic (were overhaul present)");
                } else {
                    logger::info("Mutation: WereReal -> Cosmetic (NPC race swap skipped)");
                }
            }
        }
    }

    void InitAppearanceApis() {
        if (g_morph) {
            return;
        }
        auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging) {
            return;
        }
        skee::InterfaceExchangeMessage msg{};
        if (!messaging->Dispatch(skee::InterfaceExchangeMessage::kMessage_ExchangeInterface, &msg, sizeof(msg), "skee") ||
            !msg.interfaceMap) {
            logger::info("Mutation Apply: SKEE not present (body morphs disabled)");
            return;
        }
        auto* iface = msg.interfaceMap->QueryInterface("BodyMorph");
        if (!iface) {
            return;
        }
        g_morph = static_cast<skee::IBodyMorphInterface*>(iface);
        logger::info("Mutation Apply: SKEE BodyMorph ready");
    }

    void ApplyFollower(RE::Actor* actor, FollowerState& state) {
        if (!actor) {
            return;
        }
        const bool fresh = state.needsApply;
        ApplyBody(actor, state);
        ApplyGear(actor, state);
        ApplyVampireWere(actor, state);
        ApplyBoonAbilities(actor, state);
        if (fresh) {
            ApplyAvTweaksOnce(actor, state);
        }
        state.needsApply = false;
    }

    void ReapplyAll(Ledger& ledger) {
        for (auto& [key, state] : ledger.followers) {
            model::FormRef ref;
            const auto colon = key.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            ref.plugin = key.substr(0, colon);
            try {
                ref.localId = static_cast<std::uint32_t>(std::stoul(key.substr(colon + 1), nullptr, 16));
            } catch (...) {
                continue;
            }
            auto* form = model::Resolve(ref);
            auto* actor = form ? form->As<RE::Actor>() : nullptr;
            if (actor) {
                // Morphs/gear must survive load; do not re-bump AVs.
                state.needsApply = false;
                ApplyFollower(actor, state);
            }
        }
    }

    bool OnFollowerActivated(RE::Actor* actor, FollowerState* state, float nowGameDays) {
        if (!actor || !state) {
            return false;
        }
        bool shown = false;
        if (!state->pendingHints.empty()) {
            Notify(state->pendingHints.front().c_str());
            state->pendingHints.erase(state->pendingHints.begin());
            shown = true;
        }

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return shown;
        }

        auto takeOrBeg = [&](RE::FormID id, const char* beg) {
            auto* item = RE::TESForm::LookupByID<RE::TESBoundObject>(id);
            if (!item) {
                return;
            }
            const auto inv = player->GetInventory();
            std::int32_t have = 0;
            for (const auto& [f, pair] : inv) {
                if (f == item) {
                    have = pair.first;
                    break;
                }
            }
            if (have > 0) {
                player->RemoveItem(item, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                actor->AddObjectToContainer(item, nullptr, 1, nullptr);
                Notify("They take it gratefully.");
                state->withdrawalUntilDays = 0.0f;
            } else {
                Notify(beg);
                if (state->withdrawalUntilDays < nowGameDays) {
                    state->withdrawalUntilDays = nowGameDays + 0.5f;
                }
            }
            shown = true;
        };

        if (state->Has(MutId::SkoomaHabit)) {
            takeOrBeg(kSkooma, "They ask, quietly, if you have any skooma.");
        } else if (state->Has(MutId::AlcoholHabit)) {
            takeOrBeg(kAle, "They ask if you've got a spare drink.");
        }
        return shown;
    }

    std::int32_t GamblingSkim(const Ledger& ledger, const std::vector<std::uint32_t>& memberIds, std::int32_t goldLoot) {
        if (goldLoot <= 0) {
            return goldLoot;
        }
        int gamblers = 0;
        for (auto id : memberIds) {
            auto ref = model::RefOfRuntimeId(id);
            if (ref.empty()) {
                continue;
            }
            auto it = ledger.followers.find(ref.key());
            if (it != ledger.followers.end() && it->second.Has(MutId::GamblingItch)) {
                ++gamblers;
            }
        }
        if (gamblers <= 0) {
            return goldLoot;
        }
        const std::int32_t skim = std::max(1, goldLoot * gamblers / (4 + gamblers));
        return std::max(0, goldLoot - skim);
    }

    void GrantMarriageRings(RE::Actor* a, RE::Actor* b) {
        auto* ring = RE::TESForm::LookupByID<RE::TESBoundObject>(kGoldRing);
        if (!ring) {
            return;
        }
        if (a) {
            AddToChestOrActor(a, ring, 1);
        }
        if (b) {
            AddToChestOrActor(b, ring, 1);
        }
    }
}
