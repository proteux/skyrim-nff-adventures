#include "mutation/BeastForm.h"

#include "Debug.h"
#include "game/GearTrace.h"
#include "game/Nff.h"
#include "game/Task.h"
#include "mission/Engine.h"
#include "model/FormRef.h"
#include "mutation/Ids.h"
#include "mutation/OverlayApply.h"
#include "mutation/SoftDeps.h"

#include <RE/S/SleepWaitMenu.h>

#include <chrono>
#include <cmath>
#include <mutex>
#include <unordered_map>

namespace nffa::mutation {
    namespace {
        constexpr RE::FormID kWerewolfBeastRace = 0xCDD84;
        constexpr RE::FormID kWerewolfSkin = 0xA1A3E;  // Skyrim.esm
        // Masser: 24-day cycle, 8 phases × 3 days (SkyrimClimate / CK moon helper).
        constexpr int kMasserCycleDays = 24;
        // Lunar (and combat safety cap): 2 game hours.
        constexpr float kBeastDurationDays = 2.0f / 24.0f;
        // Short realtime cooldown after combat revert so they don't thrash every swing.
        constexpr auto kCombatCooldown = std::chrono::seconds(60);

        struct RuntimeCooldown {
            std::chrono::steady_clock::time_point cooldownUntil{};
        };

        std::mutex g_mx;
        std::unordered_map<std::uint32_t, RuntimeCooldown> g_runtime;

        float NowGameDays() {
            auto* cal = RE::Calendar::GetSingleton();
            return cal ? cal->GetDaysPassed() : 0.0f;
        }

        bool IsNightHour() {
            auto* cal = RE::Calendar::GetSingleton();
            if (!cal) {
                return false;
            }
            const float hour = cal->GetHour();
            return hour >= 19.0f || hour < 5.0f;
        }

        // Matches CreationKit moon helper: after noon, phase is for tonight.
        // Full Masser when phase day % 24 is 1, 2, or 3 (three nights).
        bool IsFullMoonNight() {
            if (!IsNightHour()) {
                return false;
            }
            // TEMP: skip Masser phase gate while validating lunar transform; restore after.
            return true;
            /*
            auto* cal = RE::Calendar::GetSingleton();
            if (!cal) {
                return false;
            }
            int day = static_cast<int>(std::floor(NowGameDays()));
            if (cal->GetHour() >= 12.0f) {
                ++day;
            }
            const int phase = ((day % kMasserCycleDays) + kMasserCycleDays) % kMasserCycleDays;
            return phase >= 1 && phase <= 3;
            */
        }

        // Once per calendar night within the full stretch (wereLastLunarDay).
        int CurrentLunarDay() { return static_cast<int>(std::floor(NowGameDays())); }

        // OnUpdateGameTime fires every 0.25h during Wait/Sleep — don't burn a lunar night mid-wait.
        bool PlayerIsWaitingOrSleeping() {
            auto* ui = RE::UI::GetSingleton();
            return ui && ui->IsMenuOpen(RE::SleepWaitMenu::MENU_NAME);
        }

        bool FollowerOnActiveMission(std::uint32_t formId) {
            for (const auto& m : mission::Engine::Get().Active()) {
                if (m.completed || m.pending) {
                    continue;
                }
                for (auto id : m.memberFormIds) {
                    if (id == formId) {
                        return true;
                    }
                }
            }
            return false;
        }

        bool SameLocationAsPlayer(RE::Actor* actor) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!actor || !player || !actor->Is3DLoaded()) {
                return false;
            }
            auto* aCell = actor->GetParentCell();
            auto* pCell = player->GetParentCell();
            if (aCell && pCell && aCell == pCell) {
                return true;
            }
            auto* aWs = actor->GetWorldspace();
            auto* pWs = player->GetWorldspace();
            if (!aWs || !pWs || aWs != pWs) {
                return false;
            }
            // Exterior: same worldspace and within ~2 cell-widths.
            constexpr float kMaxDist = 8192.0f;
            return player->GetPosition().GetDistance(actor->GetPosition()) <= kMaxDist;
        }

        RE::TESRace* WerewolfRace() { return RE::TESForm::LookupByID<RE::TESRace>(kWerewolfBeastRace); }

        void SyncWerewolfSkin(RE::Actor* actor, bool want) {
            if (!actor) {
                return;
            }
            auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(kWerewolfSkin);
            if (!spell) {
                return;
            }
            const bool has = actor->HasSpell(spell);
            if (want && !has) {
                actor->AddSpell(spell);
            } else if (!want && has) {
                actor->RemoveSpell(spell);
            }
        }

        // A race swap may wipe permanent modifiers. Put back what is gone, so the actor keeps matching
        // statsApplied and wereSpeedApplied, and a later cure takes off only what is there.
        void SwapRace(RE::Actor* actor, const FollowerState& state, RE::TESRace* race) {
            actor->SwitchRace(race, false);
            auto* av = actor->AsActorValueOwner();
            if (!av) {
                return;
            }
            const auto lost = state.LostStats([actor](std::uint32_t value) {
                return actor->GetActorValueModifier(
                    RE::ACTOR_VALUE_MODIFIER::kPermanent, static_cast<RE::ActorValue>(value));
            });
            for (const auto& t : lost) {
                av->ModActorValue(
                    RE::ACTOR_VALUE_MODIFIER::kPermanent, static_cast<RE::ActorValue>(t.actorValue), t.delta);
                logger::info("BeastForm: {} lost actor value {} in the race swap, put back {:+.0f}", state.key,
                    t.actorValue, t.delta);
            }
        }

        bool OnCombatCooldown(std::uint32_t formId) {
            std::lock_guard lock(g_mx);
            auto it = g_runtime.find(formId);
            return it != g_runtime.end() && std::chrono::steady_clock::now() < it->second.cooldownUntil;
        }

        void ArmCombatCooldown(std::uint32_t formId) {
            std::lock_guard lock(g_mx);
            g_runtime[formId].cooldownUntil = std::chrono::steady_clock::now() + kCombatCooldown;
        }

        void ClearCombatCooldown(std::uint32_t formId) {
            std::lock_guard lock(g_mx);
            g_runtime.erase(formId);
        }
    }

    bool BeastFormAllowed() {
        const auto& d = Deps();
        // Moonlight-only: don't fight its turn system.
        return !(d.moonlightTales && !d.growl);
    }

    void EnsureRaceOriginal(RE::Actor* actor, FollowerState& state) {
        if (!actor || !state.raceOriginal.empty()) {
            return;
        }
        auto* race = actor->GetRace();
        if (!race || race->GetFormID() == kWerewolfBeastRace) {
            return;
        }
        state.raceOriginal = model::RefOf(race);
    }

    void SyncWereSpeed(RE::Actor* actor, FollowerState& state) {
        if (!actor) {
            return;
        }
        auto* av = actor->AsActorValueOwner();
        if (!av) {
            return;
        }
        const bool want = state.Has(MutId::WereReal) || state.Has(MutId::WereCosmetic);
        if (want && !state.wereSpeedApplied) {
            av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kSpeedMult, kWereSpeed.delta);
            state.wereSpeedApplied = true;
        } else if (!want && state.wereSpeedApplied) {
            av->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, RE::ActorValue::kSpeedMult, -kWereSpeed.delta);
            state.wereSpeedApplied = false;
        }
    }

    bool TryEnterBeastForm(RE::Actor* actor, FollowerState& state, BeastFormKind kind) {
        if (!actor || !BeastFormAllowed()) {
            return false;
        }
        if (!state.Has(MutId::WereReal) && !state.Has(MutId::WereCosmetic)) {
            return false;
        }
        if (state.wereTransformed) {
            return false;
        }
        const auto id = actor->GetFormID();
        if (kind == BeastFormKind::Combat && OnCombatCooldown(id)) {
            return false;
        }
        if (kind == BeastFormKind::Lunar) {
            if (!IsFullMoonNight()) {
                NFFA_DEBUG("BeastForm: lunar skip {} (not night)", state.key);
                return false;
            }
            if (PlayerIsWaitingOrSleeping()) {
                NFFA_DEBUG("BeastForm: lunar skip {} (waiting/sleeping)", state.key);
                return false;
            }
            const int lunarDay = CurrentLunarDay();
            if (state.wereLastLunarDay == lunarDay) {
                NFFA_DEBUG("BeastForm: lunar skip {} (already day {})", state.key, lunarDay);
                return false;
            }
        }

        EnsureRaceOriginal(actor, state);
        if (state.raceOriginal.empty()) {
            logger::warn("BeastForm: no raceOriginal for {}", state.key);
            return false;
        }
        auto* wolf = WerewolfRace();
        if (!wolf) {
            return false;
        }
        game::TraceGear(actor, "before beast form");
        SwapRace(actor, state, wolf);
        SyncWerewolfSkin(actor, true);
        state.wereTransformed = true;
        state.wereBeastCombatLinked = kind == BeastFormKind::Combat;
        state.wereBeastUntilDays = NowGameDays() + kBeastDurationDays;
        if (kind == BeastFormKind::Lunar) {
            state.wereLastLunarDay = CurrentLunarDay();
        }
        logger::info("BeastForm: enter {} ({}, until {:.4f})", state.key,
            kind == BeastFormKind::Lunar ? "lunar" : "combat", state.wereBeastUntilDays);
        return true;
    }

    bool RevertBeastForm(RE::Actor* actor, FollowerState& state) {
        if (!state.wereTransformed) {
            return false;
        }
        if (!actor) {
            state.wereTransformed = false;
            state.wereBeastUntilDays = 0.0f;
            state.wereBeastCombatLinked = false;
            return false;
        }
        auto* form = model::Resolve(state.raceOriginal);
        auto* race = form ? form->As<RE::TESRace>() : nullptr;
        if (!race) {
            logger::warn("BeastForm: cannot resolve raceOriginal for {}", state.key);
            state.wereTransformed = false;
            state.wereBeastUntilDays = 0.0f;
            state.wereBeastCombatLinked = false;
            return false;
        }
        const bool wasCombat = state.wereBeastCombatLinked;
        SyncWerewolfSkin(actor, false);
        SwapRace(actor, state, race);
        game::TraceGear(actor, "beast form ended");
        state.wereTransformed = false;
        state.wereBeastUntilDays = 0.0f;
        state.wereBeastCombatLinked = false;
        if (wasCombat) {
            ArmCombatCooldown(actor->GetFormID());
        }
        SyncWereSpeed(actor, state);
        state.needsApply = true;
        if (AppearanceWritesAllowed() && actor->Is3DLoaded()) {
            NoteAppearanceDeferred(actor->GetFormID());
        }
        logger::info("BeastForm: revert {}", state.key);
        return true;
    }

    void TickBeastForms(Ledger& ledger, const ResolveActorFn& resolve) {
        if (!resolve) {
            return;
        }
        const float nowDays = NowGameDays();
        const bool lunarWindow = BeastFormAllowed() && IsFullMoonNight();

        for (auto& [key, state] : ledger.followers) {
            auto* actor = resolve(key);
            const bool were = state.Has(MutId::WereReal) || state.Has(MutId::WereCosmetic);

            if (!were) {
                if (state.wereTransformed && actor) {
                    RevertBeastForm(actor, state);
                } else if (state.wereTransformed) {
                    state.wereTransformed = false;
                    state.wereBeastUntilDays = 0.0f;
                    state.wereBeastCombatLinked = false;
                }
                continue;
            }

            if (state.wereTransformed) {
                if (!actor) {
                    continue;
                }
                const bool timedOut =
                    state.wereBeastUntilDays > 0.0f && nowDays >= state.wereBeastUntilDays;
                const bool combatDone = state.wereBeastCombatLinked && !actor->IsInCombat();
                if (timedOut || combatDone) {
                    RevertBeastForm(actor, state);
                }
                continue;
            }

            // Full-moon night: transform when colocated (party or visiting their home), not on a mission.
            // Never enter while Waiting/Sleep menu is open — game-time ticks would consume the night.
            if (!lunarWindow || PlayerIsWaitingOrSleeping() || !actor || !actor->Is3DLoaded()) {
                continue;
            }
            if (FollowerOnActiveMission(actor->GetFormID())) {
                NFFA_DEBUG("BeastForm: lunar skip {} (on mission)", key);
                continue;
            }
            if (!SameLocationAsPlayer(actor)) {
                NFFA_DEBUG("BeastForm: lunar skip {} (not colocated)", key);
                continue;
            }
            if (TryEnterBeastForm(actor, state, BeastFormKind::Lunar)) {
                mission::Engine::Get().CountStat(key, "beastFormLunar");
            }
        }
    }

    void RevertAllBeastForms(Ledger& ledger, const ResolveActorFn& resolve) {
        for (auto& [key, state] : ledger.followers) {
            if (!state.wereTransformed) {
                continue;
            }
            if (resolve) {
                if (auto* actor = resolve(key)) {
                    RevertBeastForm(actor, state);
                    continue;
                }
            }
            state.wereTransformed = false;
            state.wereBeastUntilDays = 0.0f;
            state.wereBeastCombatLinked = false;
        }
    }

    namespace {
        class CombatSink final : public RE::BSTEventSink<RE::TESCombatEvent> {
        public:
            static CombatSink& Get() {
                static CombatSink s;
                return s;
            }

            RE::BSEventNotifyControl ProcessEvent(const RE::TESCombatEvent* ev,
                RE::BSTEventSource<RE::TESCombatEvent>*) override {
                if (!ev || !ev->actor) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (ev->newState != RE::ACTOR_COMBAT_STATE::kCombat) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                if (!BeastFormAllowed() || !IsNightHour()) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* actor = ev->actor->As<RE::Actor>();
                if (!actor || !game::IsInPlayerParty(actor) || FollowerOnActiveMission(actor->GetFormID())) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const auto formId = actor->GetFormID();
                game::RunOnGame([formId] { mission::Engine::Get().TryWereBeastForm(formId); });
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void RegisterBeastFormSink() {
        if (auto* src = RE::ScriptEventSourceHolder::GetSingleton()) {
            src->AddEventSink<RE::TESCombatEvent>(&CombatSink::Get());
            logger::info("BeastForm combat sink registered");
        }
    }

    bool ForceBeastForm(RE::Actor* actor, FollowerState& state) {
        if (actor) {
            ClearCombatCooldown(actor->GetFormID());
        }
        // Debug uses lunar-style timed form (2 game hours, no combat-end).
        state.wereLastLunarDay = -1;
        return TryEnterBeastForm(actor, state, BeastFormKind::Lunar);
    }

    bool ForceRevertBeastForm(RE::Actor* actor, FollowerState& state) { return RevertBeastForm(actor, state); }
}
