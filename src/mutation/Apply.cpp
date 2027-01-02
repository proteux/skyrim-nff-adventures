#include "mutation/Apply.h"
#include "mutation/Roll.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Rewards.h"
#include "model/FormRef.h"
#include "mutation/BeastForm.h"
#include "mutation/Beastblood.h"
#include "mutation/EyesApply.h"
#include "mutation/HairApply.h"
#include "mutation/HairTintApply.h"
#include "mutation/Hemomancy.h"
#include "mutation/Ids.h"
#include "mutation/OverlayApply.h"
#include "mutation/SoftDeps.h"
#include "mutation/Vice.h"
#include "portrait/SKEEBodyMorph.h"

#include <algorithm>
#include <array>
#include <cstring>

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

        // Sacrosanct hemomancy ladder — local IDs in Sacrosanct - Vampires of Skyrim.esp
        // (Blood Seed / Brand / Garden / Scourge / Guillotine; same set as Sacrosanct NPC DISTR).
        constexpr const char* kSacrosanctEsp = "Sacrosanct - Vampires of Skyrim.esp";
        constexpr RE::FormID kHemomancyLadder[] = {
            0x7F19,   // 1 Blood Seed
            0xCE5D,   // 2 Blood Brand
            0xF60C,   // 3 Blood Garden
            0xCE61,   // 4 Blood Scourge
            0x11DAF,  // 5 Blood Guillotine
        };

        // Growl mortal Beastblood ladder — DISTR-proven NPC abilities.
        constexpr const char* kGrowlEsp = "Growl - Werebeasts of Skyrim.esp";
        constexpr const char* kSkyrimEsm = "Skyrim.esm";
        constexpr RE::FormID kBeastbloodBenefits = 0xF5BA0;   // Skyrim.esm
        constexpr RE::FormID kBeastbloodDrawbacks = 0x4C7A7;  // Growl
        constexpr RE::FormID kLycanRegen1 = 0xC0F46;
        constexpr RE::FormID kLycanSpeed = 0xC0F49;
        constexpr RE::FormID kLycanRegen2 = 0xC0F4F;
        // Racial Abs (Growl) — matched by editor-id substring.
        struct RacialSpell {
            const char* needle;
            RE::FormID localId;
        };
        constexpr RacialSpell kRacialSpells[] = {
            { "Khajiit", 0xD0295 },
            { "Redguard", 0xD028E },
            { "Nord", 0xD028A },
            { "Orc", 0xD0286 },
            { "HighElf", 0xD0280 },
            { "WoodElf", 0xD027B },
            { "Imperial", 0xD0279 },
        };

        void SetMorph(RE::Actor* actor, const char* name, float v) {
            if (!g_morph || !actor) {
                return;
            }
            g_morph->SetMorph(actor, name, kMorphKey, v);
        }

        void FlushMorphs(RE::Actor* actor) {
            if (!g_morph || !actor) {
                return;
            }
            // Apply all pending keyed offsets, then force an immediate weight rebuild so
            // armor/clothes pick up the change without waiting for another equip event.
            g_morph->ApplyBodyMorphs(actor, false);
            g_morph->UpdateModelWeight(actor, true);
        }

        void ClearOurMorphs(RE::Actor* actor) {
            if (!g_morph || !actor) {
                return;
            }
            for (const char* n : { "BigTorso", "ChubbyArms", "ChubbyLegs", "BreastBigger", "BreastSmaller", "Skinny",
                     "MuscleAbs", "MuscleArms", "MuscleLegs", "Shoulders", "Arms", "Waist" }) {
                g_morph->ClearMorph(actor, n, kMorphKey);
            }
        }

        void ApplyBody(RE::Actor* actor, const FollowerState& state) {
            if (!g_morph || !actor) {
                NFFA_DEBUG("BodyMorph: skip {} (morphApi={} actor={})", state.key, g_morph != nullptr,
                    actor != nullptr);
                return;
            }
            ClearOurMorphs(actor);
            // bodyIntensity 0..1 scales ~2× BodySlide targets under "NFFA" so a single
            // mid-intensity hit still reads under armor. Immediate FlushMorphs after.
            // Additive vs OBody/RaceMenu keys — same pattern as MTF's proteux-mtf.racemenu key.
            const float t = std::clamp(state.bodyIntensity, 0.0f, 1.0f);
            const char* kind = "none";
            if (state.Has(MutId::BodyHeavy) && t > 0.0f) {
                kind = "Heavy";
                SetMorph(actor, "BigTorso", 2.2f * t);
                SetMorph(actor, "ChubbyArms", 2.0f * t);
                SetMorph(actor, "ChubbyLegs", 2.0f * t);
                SetMorph(actor, "BreastBigger", 1.6f * t);
                SetMorph(actor, "Waist", 1.4f * t);
            } else if (state.Has(MutId::BodyGaunt) && t > 0.0f) {
                kind = "Gaunt";
                SetMorph(actor, "Skinny", 2.4f * t);
                SetMorph(actor, "BreastSmaller", 1.8f * t);
                SetMorph(actor, "Waist", -1.6f * t);
                SetMorph(actor, "Arms", -1.2f * t);
            } else if (state.Has(MutId::BodyMuscle) && t > 0.0f) {
                kind = "Muscle";
                SetMorph(actor, "MuscleAbs", 2.2f * t);
                SetMorph(actor, "MuscleArms", 2.0f * t);
                SetMorph(actor, "MuscleLegs", 2.0f * t);
                SetMorph(actor, "Shoulders", 1.8f * t);
                SetMorph(actor, "Arms", 1.4f * t);
            }
            if (state.Has(MutId::HagravenBargain)) {
                const float skinny = g_morph->GetMorph(actor, "Skinny", kMorphKey);
                SetMorph(actor, "Skinny", skinny + 0.25f);
            }
            FlushMorphs(actor);
            NFFA_DEBUG("BodyMorph: {} {} intensity={:.2f}", state.key, kind, t);
        }

        // Legacy VampireCosmetic → VampireReal so wash/eyes/hairTint use one MutId.
        void CoalesceVampMut(FollowerState& state) {
            if (!state.Has(MutId::VampireCosmetic)) {
                return;
            }
            state.muts.erase(std::remove(state.muts.begin(), state.muts.end(), MutId::VampireCosmetic),
                state.muts.end());
            if (!state.Has(MutId::VampireReal)) {
                state.muts.push_back(MutId::VampireReal);
            }
            state.needsApply = true;
            logger::info("Mutation: VampireCosmetic -> VampireReal (coalesce)");
        }

        // Legacy WereCosmetic → WereReal so WP overlays use one MutId.
        void CoalesceWereMut(FollowerState& state) {
            if (!state.Has(MutId::WereCosmetic)) {
                return;
            }
            state.muts.erase(std::remove(state.muts.begin(), state.muts.end(), MutId::WereCosmetic),
                state.muts.end());
            if (!state.Has(MutId::WereReal)) {
                state.muts.push_back(MutId::WereReal);
            }
            state.needsApply = true;
            logger::info("Mutation: WereCosmetic -> WereReal (coalesce)");
        }

        void SyncHauntedOpacity(RE::Actor* actor, const FollowerState& state);

        // Single appearance pipeline for live followers and portrait clones.
        // Add new *visual* mut effects here (or in a helper this calls) — never live-only.
        // allowRebuild only matters for the booth: see ApplyBoothAppearance.
        void ApplyAppearanceVisualsImpl(RE::Actor* actor, FollowerState& state, AppearanceKind kind,
            bool allowRebuild = true) {
            CoalesceVampMut(state);
            CoalesceWereMut(state);

            const bool booth = kind == AppearanceKind::Booth;
            const bool canRebuild = !booth || (allowRebuild && actor->Is3DLoaded());
            ApplyBody(actor, state);
            ApplyOverlays(actor, state, /*rebuildAssignments=*/!booth);
            if (canRebuild) {
                ApplyHair(actor, state);  // resets 3D when the hair part changes
            }
            ApplyHairTint(actor, state, /*bypassGrace=*/booth);
            ApplyEyes(actor, state,
                EyesApplyOpts{
                    .bypassGrace = booth,
                    .remeshFallback = !booth,
                    .restoreIfNone = !booth,
                });
            SyncHauntedOpacity(actor, state);

            // HairShift remesh is intentional; soft tint/eyes never remesh FaceGen hair.
            if (booth) {
                const bool hairShift =
                    !state.hairChosen.empty() || state.Has(MutId::HairShift);
                if (hairShift && canRebuild && FaceRebuildSafe()) {
                    RefreshFaceGenAppearance(actor);
                    actor->DoReset3D(false);
                    actor->Update3DModel();
                }
                logger::info(
                    "Mutation: booth appearance {:08X} key={} hairTintRgb={} eyes={} hairShift={} rebuild={} haunted={}",
                    actor->GetFormID(), state.key, state.hairTintRgb, !state.eyesChosen.empty(), hairShift,
                    hairShift && canRebuild,
                    state.Has(MutId::Haunted));
            }
        }

        void ApplyAppearanceNow(RE::Actor* actor, FollowerState& state) {
            ApplyAppearanceVisualsImpl(actor, state, AppearanceKind::Live);
        }

        void ApplyAvTweaksOnce(RE::Actor* actor, FollowerState& state) {
            if (!actor) {
                return;
            }
            auto* av = actor->AsActorValueOwner();
            if (!av) {
                return;
            }
            // WereReal anti-limp (+20 SpeedMult) — SyncWereSpeed is idempotent via wereSpeedApplied.
            SyncWereSpeed(actor, state);
            for (auto id : state.TakeUnappliedStats()) {
                for (const auto& t : kStatTweaks) {
                    if (t.id == id) {
                        av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent,
                            static_cast<RE::ActorValue>(t.actorValue), t.delta);
                    }
                }
                switch (id) {
                case MutId::SkillQuirkCombat:
                case MutId::BattleHardened: game::ApplySkillXp(actor, mission::Family::Combat, 2); break;
                case MutId::SkillQuirkStealth: game::ApplySkillXp(actor, mission::Family::Stealth, 2); break;
                case MutId::SkillQuirkArcane: game::ApplySkillXp(actor, mission::Family::Arcane, 2); break;
                case MutId::SkillQuirkDig: game::ApplySkillXp(actor, mission::Family::Dig, 2); break;
                case MutId::SkillQuirkSocial: game::ApplySkillXp(actor, mission::Family::Social, 2); break;
                default: break;
                }
            }
        }

        void UndoStats(RE::Actor* actor, const std::vector<StatTweak>& tweaks) {
            auto* av = actor ? actor->AsActorValueOwner() : nullptr;
            for (const auto& t : tweaks) {
                if (av) {
                    av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent,
                        static_cast<RE::ActorValue>(t.actorValue), -t.delta);
                }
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

        // Haunted: keep the follower at 65% opacity. Re-assert on every apply — alpha
        // does not survive load / cell transitions the way abilities do. Do not force
        // 1.0 when absent — other systems may own alpha.
        void SyncHauntedOpacity(RE::Actor* actor, const FollowerState& state) {
            if (!actor || !state.Has(MutId::Haunted)) {
                return;
            }
            actor->SetAlpha(0.65f);
        }

        // Trophies / rings go on the follower themselves — NFF Normal chest is outfit kit, not loot.
        void AddToActorInventory(RE::Actor* actor, RE::TESBoundObject* bound, std::int32_t count) {
            if (!actor || !bound || count <= 0) {
                return;
            }
            actor->AddObjectToContainer(bound, nullptr, count, nullptr);
        }

        // Runs for every item of every follower on every tick. LookupFormID searches the whole plugin list by
        // name, so the IDs are looked up once; the load order can't change while the game runs.
        bool IsCursedWeapon(const RE::TESForm* form) {
            static const auto ids = [] {
                std::array<RE::FormID, kCursedWeapons.size()> out{};
                if (auto* data = RE::TESDataHandler::GetSingleton()) {
                    std::ranges::transform(kCursedWeapons, out.begin(),
                        [data](const CursedWeapon& w) { return data->LookupFormID(w.localId, kCursedPlugin); });
                }
                return out;
            }();
            return form && form->GetFormID() != 0 && std::ranges::contains(ids, form->GetFormID());
        }

        bool HoldsCursedWeapon(RE::TESObjectREFR* ref) {
            if (!ref) {
                return false;
            }
            const auto counts = ref->GetInventoryCounts([](RE::TESBoundObject& o) { return IsCursedWeapon(&o); });
            return std::ranges::any_of(counts, [](const auto& c) { return c.second > 0; });
        }

        // Takes one ordinary copy, never one that was enchanted, tempered or renamed.
        bool TakePlainCopy(RE::TESObjectREFR* ref, const RE::TESBoundObject* item) {
            if (!ref || !item) {
                return false;
            }
            for (const auto& [form, pair] : ref->GetInventory([&](RE::TESBoundObject& o) { return &o == item; })) {
                std::int32_t plain = pair.first;
                RE::ExtraDataList* from = nullptr;
                if (pair.second && pair.second->extraLists) {
                    for (auto* list : *pair.second->extraLists) {
                        if (!list) {
                            continue;
                        }
                        if (list->HasType<RE::ExtraEnchantment>() || list->HasType<RE::ExtraHealth>() ||
                            list->HasType<RE::ExtraTextDisplayData>()) {
                            plain -= list->GetCount();
                        } else if (!from) {
                            from = list;
                        }
                    }
                }
                if (plain > 0) {
                    ref->RemoveItem(form, 1, RE::ITEM_REMOVE_REASON::kRemove, from, nullptr);
                    return true;
                }
            }
            return false;
        }

        // Before 0.64 the curse came with an ordinary weapon. Whoever still has it gets one of ours instead; for
        // the rest the curse is over.
        void UpgradeOldCurse(RE::Actor* actor, Ledger& ledger, FollowerState& state) {
            auto* data = RE::TESDataHandler::GetSingleton();
            const auto old = [](const GearDelta& g) { return g.cursed && g.plugin != kCursedPlugin; };
            for (auto& g : state.gear) {
                if (!old(g)) {
                    continue;
                }
                const auto id = PickCursedWeapon(4, actor->GetFormID(), CursedTaken(ledger));
                auto* form = data ? data->LookupForm(g.localId, g.plugin) : nullptr;
                auto* item = form ? form->As<RE::TESBoundObject>() : nullptr;
                if (id != 0 && data->LookupForm(id, kCursedPlugin) &&
                    (TakePlainCopy(actor, item) || TakePlainCopy(game::NormalOutfitChest(actor), item))) {
                    g.plugin = kCursedPlugin;
                    g.localId = id;
                    g.count = 1;
                    g.given = false;
                    g.mutId = MutId::CursedTrophy;
                    logger::info("Mutation: {} swapped an old cursed weapon for {:03X}", state.key, id);
                }
            }
            std::erase_if(state.gear, old);
        }

        void ApplyGear(RE::Actor* actor, FollowerState& state) {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!actor || !data) {
                return;
            }
            for (auto& g : state.gear) {
                if (g.removeInstead) {
                    // Damaged kit: weapons from inventory; armor from Normal chest (else inv).
                    RE::TESObjectREFR* container = actor;
                    RE::TESBoundObject* victim = nullptr;
                    for (const auto& [form, pair] : actor->GetInventory()) {
                        if (form && pair.first > 0 && form->As<RE::TESObjectWEAP>() && !IsCursedWeapon(form)) {
                            victim = form->As<RE::TESBoundObject>();
                            break;
                        }
                    }
                    if (!victim) {
                        auto* chest = game::NormalOutfitChest(actor);
                        container = chest ? static_cast<RE::TESObjectREFR*>(chest)
                                          : static_cast<RE::TESObjectREFR*>(actor);
                        for (const auto& [form, pair] : container->GetInventory()) {
                            if (form && pair.first > 0 && form->As<RE::TESObjectARMO>()) {
                                victim = form->As<RE::TESBoundObject>();
                                break;
                            }
                        }
                    }
                    if (victim) {
                        container->RemoveItem(victim, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                    }
                    g.removeInstead = false;
                    g.count = 0;
                    continue;
                }
                if (g.given || g.localId == 0 || g.count <= 0) {
                    continue;
                }
                auto* form = data->LookupForm(g.localId, g.plugin);
                auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
                if (!bound) {
                    continue;
                }
                AddToActorInventory(actor, bound, g.count);
                g.given = true;
            }
        }

        void SyncSpellFromPlugin(RE::Actor* actor, bool want, const char* plugin, RE::FormID localId) {
            if (!actor) {
                return;
            }
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) {
                return;
            }
            auto* form = data->LookupForm(localId, plugin);
            auto* spell = form ? form->As<RE::SpellItem>() : nullptr;
            if (!spell) {
                return;
            }
            const bool hasSpell = actor->HasSpell(spell);
            if (want && !hasSpell) {
                actor->AddSpell(spell);
            } else if (!want && hasSpell) {
                actor->RemoveSpell(spell);
            }
        }

        void SyncSacrosanctHemomancy(RE::Actor* actor, int rank) {
            const int capped = std::clamp(rank, 0, kMaxHemomancyRank);
            for (int i = 0; i < kMaxHemomancyRank; ++i) {
                SyncSpellFromPlugin(actor, i < capped, kSacrosanctEsp, kHemomancyLadder[i]);
            }
        }

        RE::FormID RacialSpellForActor(RE::Actor* actor) {
            if (!actor) {
                return 0;
            }
            auto* race = actor->GetRace();
            if (!race) {
                return 0;
            }
            const char* edid = race->GetFormEditorID();
            if (!edid || !*edid) {
                return 0;
            }
            for (const auto& row : kRacialSpells) {
                if (std::strstr(edid, row.needle)) {
                    return row.localId;
                }
            }
            return 0;
        }

        void SyncGrowlBeastblood(RE::Actor* actor, int rank) {
            const int capped = std::clamp(rank, 0, kMaxBeastbloodRank);
            // Rank 1: Beastblood benefits (Skyrim) + drawbacks (Growl)
            SyncSpellFromPlugin(actor, capped >= 1, kSkyrimEsm, kBeastbloodBenefits);
            SyncSpellFromPlugin(actor, capped >= 1, kGrowlEsp, kBeastbloodDrawbacks);
            SyncSpellFromPlugin(actor, capped >= 2, kGrowlEsp, kLycanRegen1);
            SyncSpellFromPlugin(actor, capped >= 3, kGrowlEsp, kLycanSpeed);
            SyncSpellFromPlugin(actor, capped >= 4, kGrowlEsp, kLycanRegen2);
            const RE::FormID racial = RacialSpellForActor(actor);
            // Only sync the matched racial; never leave a wrong-race racial on them.
            for (const auto& row : kRacialSpells) {
                SyncSpellFromPlugin(actor, capped >= 5 && racial == row.localId, kGrowlEsp, row.localId);
            }
        }

        void ApplyVampireWere(RE::Actor* actor, FollowerState& state) {
            if (!actor) {
                return;
            }
            CoalesceVampMut(state);
            CoalesceWereMut(state);
            const auto& d = Deps();
            const bool vamp = state.Has(MutId::VampireReal);
            const bool were = state.Has(MutId::WereReal);

            if (vamp) {
                if (d.sacrosanct) {
                    EnsureHemomancyFloor(state);
                    SyncSacrosanctHemomancy(actor, state.vampHemomancyRank);
                    if (auto* disease = RE::TESForm::LookupByID<RE::SpellItem>(kSanguinareVampiris)) {
                        if (actor->HasSpell(disease)) {
                            actor->RemoveSpell(disease);
                        }
                    }
                } else {
                    SyncSacrosanctHemomancy(actor, 0);
                    if (d.betterVampires) {
                        // Cosmetics only — do not fight Better Vampires disease/turn systems.
                    } else if (auto* disease = RE::TESForm::LookupByID<RE::SpellItem>(kSanguinareVampiris)) {
                        if (!actor->HasSpell(disease)) {
                            actor->AddSpell(disease);
                        }
                    }
                }
            } else {
                SyncSacrosanctHemomancy(actor, 0);
            }

            if (were) {
                EnsureRaceOriginal(actor, state);
                if (d.growl) {
                    EnsureBeastbloodFloor(state);
                    SyncGrowlBeastblood(actor, state.wereBeastbloodRank);
                } else {
                    SyncGrowlBeastblood(actor, 0);
                    // Moonlight-only or neither: looks (+ optional NFFA Beast Form). No Growl ladder.
                }
            } else {
                SyncGrowlBeastblood(actor, 0);
                if (state.wereTransformed) {
                    RevertBeastForm(actor, state);
                }
            }
        }

        bool CallHairUtilRefresh(RE::Actor* actor) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !actor) {
                return false;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(actor));
            return vm->DispatchStaticCall("nffa_HairUtil", "RefreshAppearance", args, callback);
        }

        void StripFollowerMutationsImpl(RE::Actor* actor, FollowerState& state) {
            if (!actor) {
                return;
            }
            const bool wasHaunted = state.Has(MutId::Haunted);
            std::vector<StatTweak> undo;
            std::ranges::copy_if(kStatTweaks, std::back_inserter(undo),
                [&](const StatTweak& t) { return std::ranges::contains(state.statsApplied, t.id); });
            UndoStats(actor, undo);
            state.statsApplied.clear();
            state.muts.clear();
            std::erase_if(state.gear, [](const GearDelta& g) { return !g.cursed; });  // still handed out
            state.pendingTalks.clear();
            state.pendingOverlayStacks.clear();
            state.bodyIntensity = 0.0f;
            state.vampHemomancyRank = 0;
            state.wereBeastbloodRank = 0;
            state.withdrawalUntilDays = 0.0f;
            state.highUntilDays = 0.0f;  // TickVices takes the visible parts off
            if (state.wereTransformed) {
                RevertBeastForm(actor, state);
            }
            state.wereBeastUntilDays = 0.0f;
            state.wereBeastCombatLinked = false;
            SyncWereSpeed(actor, state);  // clears +20 if wereSpeedApplied
            state.raceOriginal = {};
            state.needsApply = false;

            // Overlays first while assignments are still known — never drop them without ClearOne.
            ForceClearOverlays(actor, state);
            ApplyBody(actor, state);
            ApplyHair(actor, state);
            ApplyHairTint(actor, state);
            ApplyEyes(actor, state);
            ApplyVampireWere(actor, state);
            ApplyBoonAbilities(actor, state);
            // Undo our opacity only when we had set it.
            if (wasHaunted) {
                actor->SetAlpha(1.0f);
            }

            // Magelight can delay Papyrus QueueNiNodeUpdate; force a mesh rebuild now.
            CallHairUtilRefresh(actor);
            state.headRebuilt = true;
            actor->DoReset3D(false);
            actor->Update3DModel();
            logger::info("Mutation: stripped appearance for {}", state.key);
        }
    }

    void InitAppearanceApis() {
        if (!g_morph) {
            auto* messaging = SKSE::GetMessagingInterface();
            if (messaging) {
                skee::InterfaceExchangeMessage msg{};
                if (messaging->Dispatch(skee::InterfaceExchangeMessage::kMessage_ExchangeInterface, &msg, sizeof(msg),
                        "skee") &&
                    msg.interfaceMap) {
                    if (auto* iface = msg.interfaceMap->QueryInterface("BodyMorph")) {
                        g_morph = static_cast<skee::IBodyMorphInterface*>(iface);
                        logger::info("Mutation Apply: SKEE BodyMorph ready");
                    }
                } else {
                    logger::info("Mutation Apply: SKEE not present (body morphs disabled)");
                }
            }
        }
        // Override is independent — BodyMorph keeps working if this fails.
        InitOverrideApi();
        SetAppearanceApplyHook(&ApplyAppearanceNow);
    }

    void ApplyAppearanceVisuals(RE::Actor* actor, FollowerState& state, AppearanceKind kind) {
        if (!actor) {
            return;
        }
        ApplyAppearanceVisualsImpl(actor, state, kind);
    }

    void ApplyBoothAppearance(RE::Actor* clone, FollowerState& state, bool allowRebuild) {
        if (!clone) {
            return;
        }
        ApplyAppearanceVisualsImpl(clone, state, AppearanceKind::Booth, allowRebuild);
    }

    void ApplyFollower(RE::Actor* actor, FollowerState& state) {
        if (!actor) {
            return;
        }
        // BodyMorph ApplyBodyMorphs / NiOverride.AddOverlays during PostLoad CTD in skee
        // (SKSETaskInstallOverlay null). Defer until TickAppearanceWrites grace finishes.
        if (AppearanceWritesAllowed() && actor->Is3DLoaded()) {
            ApplyAppearanceNow(actor, state);
        } else {
            NoteAppearanceDeferred(actor->GetFormID());
        }
        ApplyGear(actor, state);
        ApplyVampireWere(actor, state);
        ApplyBoonAbilities(actor, state);
        SyncHauntedOpacity(actor, state);
        ApplyAvTweaksOnce(actor, state);
        state.needsApply = false;
    }

    bool CureFollower(RE::Actor* actor, FollowerState& state, MutId id) {
        if (!actor) {
            return false;
        }
        CureEffects effects;
        if (!CureState(state, id, effects)) {
            return false;
        }
        UndoStats(actor, effects.undoStats);
        if (effects.restoreOpacity) {
            actor->SetAlpha(1.0f);
        }
        ApplyFollower(actor, state);
        logger::info("Mutation: {} cured of {}", state.key, MutIdName(id));
        return true;
    }

    bool SyncCursedWeapon(RE::Actor* actor, Ledger& ledger, const std::string& key) {
        if (!actor || key.empty()) {
            return false;
        }
        const auto it = ledger.followers.find(key);
        if (it != ledger.followers.end()) {
            UpgradeOldCurse(actor, ledger, it->second);
            if (std::ranges::any_of(it->second.gear, [](const GearDelta& g) { return g.cursed && !g.given; })) {
                ApplyGear(actor, it->second);
            }
        }
        const bool carrying = HoldsCursedWeapon(actor) || HoldsCursedWeapon(game::NormalOutfitChest(actor));
        if (it == ledger.followers.end() && !carrying) {
            return false;
        }
        auto& state = ledger.Ensure(key);
        if (!state.SyncCurse(carrying, static_cast<std::uint8_t>(actor->GetFormID() & 1u))) {
            return false;
        }
        logger::info("Mutation: {} {} a cursed weapon", key, carrying ? "now carries" : "no longer carries");
        return true;
    }

    void StripFollowerMutations(RE::Actor* actor, FollowerState& state) {
        StripFollowerMutationsImpl(actor, state);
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
                // Gear/boons only here during post-load; appearance is deferred.
                state.needsApply = false;
                ApplyFollower(actor, state);
            }
        }
    }

    ViceAsk OnFollowerActivated(RE::Actor* actor, FollowerState* state, float nowGameDays) {
        // Pending mutation/marriage reveals resolve through dialogue (WantsWord topic), not HUD.
        if (!actor || !state) {
            return ViceAsk::None;
        }

        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return ViceAsk::None;
        }

        if (const auto* as = actor->AsActorState();
            as && as->GetSitSleepState() == RE::SIT_SLEEP_STATE::kIsSleeping) {
            return ViceAsk::None;
        }

        auto takeOrBeg = [&](RE::FormID id, const char* beg, ViceAsk given) {
            auto* item = RE::TESForm::LookupByID<RE::TESBoundObject>(id);
            if (!item) {
                return ViceAsk::None;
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
                    state->withdrawalUntilDays = nowGameDays + kWithdrawalDays;
                }
            }
            return have > 0 ? given : ViceAsk::Refused;
        };

        if (state->Has(MutId::SkoomaHabit)) {
            if (state->highUntilDays > nowGameDays) {
                return ViceAsk::None;  // still on the last bottle
            }
            const auto result =
                takeOrBeg(kSkooma, "They ask, quietly, if you have any skooma.", ViceAsk::SkoomaGiven);
            if (result == ViceAsk::SkoomaGiven) {
                state->highUntilDays = nowGameDays + kHighDays;
            }
            return result;
        }
        if (state->Has(MutId::AlcoholHabit)) {
            return takeOrBeg(kAle, "They ask if you've got a spare drink.", ViceAsk::AleGiven);
        }
        return ViceAsk::None;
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
            AddToActorInventory(a, ring, 1);
        }
        if (b) {
            AddToActorInventory(b, ring, 1);
        }
    }
}
