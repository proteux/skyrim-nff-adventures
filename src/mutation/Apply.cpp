#include "mutation/Apply.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Rewards.h"
#include "model/FormRef.h"
#include "mutation/BeastForm.h"
#include "mutation/Beastblood.h"
#include "mutation/EyesApply.h"
#include "mutation/HairApply.h"
#include "mutation/HairTintApply.h"
#include "mutation/CatalogData.h"
#include "mutation/Hemomancy.h"
#include "mutation/Ids.h"
#include "mutation/Lifecycle.h"
#include "mutation/OverlayApply.h"
#include "mutation/SoftDeps.h"
#include "mutation/Vice.h"
#include "portrait/SKEEBodyMorph.h"

#include <algorithm>
#include <cstring>

namespace nffa::mutation {
    namespace {
        skee::IBodyMorphInterface* g_morph = nullptr;
        constexpr const char* kMorphKey = "NFFA";

        constexpr RE::FormID kGoldRing = 0x877A7;
        constexpr RE::FormID kSkooma = 0x57A7A;
        constexpr RE::FormID kAle = 0x34C5E;
        constexpr RE::FormID kSanguinareVampiris = 0xB8780;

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

        void ApplyBody(RE::Actor* actor, FollowerState& state, bool booth) {
            if (!g_morph || !actor) {
                NFFA_DEBUG("BodyMorph: skip {} (morphApi={} actor={})", state.key, g_morph != nullptr,
                    actor != nullptr);
                return;
            }
            ClearOurMorphs(actor);
            for (const auto& name : state.morphsApplied) {
                g_morph->ClearMorph(actor, name.c_str(), kMorphKey);
            }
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
            const auto morphs = WantedMorphs(state);
            for (const auto& [name, amount] : morphs) {
                SetMorph(actor, name.c_str(), g_morph->GetMorph(actor, name.c_str(), kMorphKey) + amount);
            }
            if (!booth) {
                state.morphsApplied.clear();
                for (const auto& [name, _] : morphs) {
                    state.morphsApplied.push_back(name);
                }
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

        // Re-assert on every apply — alpha does not survive load / cell transitions the way abilities do. Do not
        // force 1.0 unless we lowered it — other systems may own alpha.
        void SyncOpacity(RE::Actor* actor, FollowerState& state, bool booth) {
            if (const float opacity = WantedOpacity(state); opacity >= 0.0f) {
                actor->SetAlpha(opacity);
                state.opacityApplied |= !booth;
            } else if (state.opacityApplied && !booth) {
                actor->SetAlpha(1.0f);
                state.opacityApplied = false;
            }
        }

        // Single appearance pipeline for live followers and portrait clones.
        // Add new *visual* mut effects here (or in a helper this calls) — never live-only.
        // allowRebuild only matters for the booth: see ApplyBoothAppearance.
        void ApplyAppearanceVisualsImpl(RE::Actor* actor, FollowerState& state, AppearanceKind kind,
            bool allowRebuild = true) {
            CoalesceVampMut(state);
            CoalesceWereMut(state);

            const bool booth = kind == AppearanceKind::Booth;
            const bool canRebuild = !booth || (allowRebuild && actor->Is3DLoaded());
            ApplyBody(actor, state, booth);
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
            SyncOpacity(actor, state, booth);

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
                    "Mutation: booth appearance {:08X} key={} hairTintRgb={} eyes={} hairShift={} rebuild={} opacity={:.2f}",
                    actor->GetFormID(), state.key, state.hairTintRgb, !state.eyesChosen.empty(), hairShift,
                    hairShift && canRebuild,
                    WantedOpacity(state));
            }
        }

        void ApplyAppearanceNow(RE::Actor* actor, FollowerState& state) {
            ApplyAppearanceVisualsImpl(actor, state, AppearanceKind::Live);
        }

        RE::ActorValue StatActorValue(std::string_view name) {
            using AV = RE::ActorValue;
            static constexpr std::pair<std::string_view, AV> kStats[] = {
                { "Health", AV::kHealth }, { "Magicka", AV::kMagicka }, { "Stamina", AV::kStamina },
                { "CarryWeight", AV::kCarryWeight }, { "SpeedMult", AV::kSpeedMult }, { "ResistFire", AV::kResistFire },
                { "ResistFrost", AV::kResistFrost }, { "ResistShock", AV::kResistShock },
                { "ResistMagic", AV::kResistMagic }, { "ResistPoison", AV::kPoisonResist },
                { "ResistDisease", AV::kResistDisease }, { "OneHanded", AV::kOneHanded },
                { "TwoHanded", AV::kTwoHanded }, { "Archery", AV::kArchery }, { "Block", AV::kBlock },
                { "Smithing", AV::kSmithing }, { "HeavyArmor", AV::kHeavyArmor }, { "LightArmor", AV::kLightArmor },
                { "Pickpocket", AV::kPickpocket }, { "Lockpicking", AV::kLockpicking }, { "Sneak", AV::kSneak },
                { "Alchemy", AV::kAlchemy }, { "Speech", AV::kSpeech }, { "Alteration", AV::kAlteration },
                { "Conjuration", AV::kConjuration }, { "Destruction", AV::kDestruction },
                { "Illusion", AV::kIllusion }, { "Restoration", AV::kRestoration }, { "Enchanting", AV::kEnchanting },
            };
            const auto it = std::ranges::find(kStats, name, &std::pair<std::string_view, AV>::first);
            return it == std::end(kStats) ? AV::kNone : it->second;
        }

        // Adds or takes only what changed since last time, so reapplying never piles up.
        void SyncStats(RE::Actor* actor, FollowerState& state) {
            auto* av = actor->AsActorValueOwner();
            if (!av) {
                return;
            }
            for (const auto& [name, change] : StatChanges(state)) {
                const auto stat = StatActorValue(name);
                if (stat == RE::ActorValue::kNone) {
                    continue;
                }
                // Losing a health bonus while hurt must not kill them.
                if (stat == RE::ActorValue::kHealth && change < 0.0f &&
                    av->GetActorValue(stat) + change < 1.0f) {
                    av->RestoreActorValue(stat, -change);
                }
                av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, stat, change);
                logger::info("Mutation: {} {} {:+}", state.key, name, change);
            }
            state.statsApplied = WantedStats(state);
        }

        void SyncAbilities(RE::Actor* actor, FollowerState& state) {
            const auto spellOf = [](const model::FormRef& ref) -> RE::SpellItem* {
                auto* data = RE::TESDataHandler::GetSingleton();
                auto* form = data ? data->LookupForm(ref.localId, ref.plugin) : nullptr;
                return form ? form->As<RE::SpellItem>() : nullptr;
            };
            const auto listed = [](const std::vector<model::FormRef>& list, const model::FormRef& ref) {
                return std::ranges::contains(list, ref.key(), &model::FormRef::key);
            };
            const auto wanted = WantedSpells(state);
            std::vector<model::FormRef> applied;
            for (const auto& ref : state.spellsApplied) {
                auto* spell = spellOf(ref);  // null: its plugin is gone, and the ability with it
                if (listed(wanted, ref)) {
                    applied.push_back(ref);
                } else if (spell && actor->HasSpell(spell)) {
                    actor->RemoveSpell(spell);
                }
            }
            for (const auto& ref : wanted) {
                auto* spell = spellOf(ref);
                if (!spell || actor->HasSpell(spell)) {
                    continue;  // had it from somewhere else: not ours to take away later
                }
                actor->AddSpell(spell);
                if (!listed(applied, ref)) {
                    applied.push_back(ref);
                }
            }
            state.spellsApplied = std::move(applied);
        }

        // Trophies / rings go on the follower themselves — NFF Normal chest is outfit kit, not loot.
        void AddToActorInventory(RE::Actor* actor, RE::TESBoundObject* bound, std::int32_t count) {
            if (!actor || !bound || count <= 0) {
                return;
            }
            actor->AddObjectToContainer(bound, nullptr, count, nullptr);
        }

        // What a mutation gives once, when it is gained.
        void GiveFreshGifts(RE::Actor* actor, FollowerState& state) {
            auto* data = RE::TESDataHandler::GetSingleton();
            const auto fresh = std::move(state.freshMuts);
            state.freshMuts.clear();
            for (const auto id : fresh) {
                const auto* def = state.Has(id) ? FindMutDef(CanonicalMut(id)) : nullptr;
                if (!def) {
                    continue;
                }
                if (def->skillXp) {
                    game::ApplySkillXp(actor, def->skillXp->family, def->skillXp->points);
                }
                for (const auto& item : def->items) {
                    auto* form = data ? data->LookupForm(item.form.localId, item.form.plugin) : nullptr;
                    AddToActorInventory(actor, form ? form->As<RE::TESBoundObject>() : nullptr, item.count);
                }
            }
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
                        if (form && pair.first > 0 && form->As<RE::TESObjectWEAP>()) {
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
                if (g.localId == 0 || g.count <= 0) {
                    continue;
                }
                auto* form = data->LookupForm(g.localId, g.plugin);
                auto* bound = form ? form->As<RE::TESBoundObject>() : nullptr;
                if (!bound) {
                    continue;
                }
                std::int32_t have = 0;
                const auto inv = actor->GetInventory();
                for (const auto& [f, pair] : inv) {
                    if (f == bound) {
                        have = pair.first;
                        break;
                    }
                }
                if (have < g.count) {
                    AddToActorInventory(actor, bound, g.count - have);
                }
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
            state.muts.clear();
            state.freshMuts.clear();
            state.clocks.clear();
            state.gear.clear();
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
            ApplyBody(actor, state, false);
            ApplyHair(actor, state);
            ApplyHairTint(actor, state);
            ApplyEyes(actor, state);
            ApplyVampireWere(actor, state);
            SyncAbilities(actor, state);
            SyncStats(actor, state);
            SyncOpacity(actor, state, false);

            // Magelight can delay Papyrus QueueNiNodeUpdate; force a mesh rebuild now.
            CallHairUtilRefresh(actor);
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
        SyncAbilities(actor, state);
        SyncOpacity(actor, state, false);
        SyncStats(actor, state);
        // WereReal anti-limp (+20 SpeedMult) — idempotent via wereSpeedApplied.
        SyncWereSpeed(actor, state);
        GiveFreshGifts(actor, state);
        state.needsApply = false;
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
