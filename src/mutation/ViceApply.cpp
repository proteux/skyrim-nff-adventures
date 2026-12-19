#include "mutation/ViceApply.h"

#include "game/Nff.h"
#include "mutation/SoftDeps.h"
#include "mutation/Vice.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <optional>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nffa::mutation {
    namespace {
        using Clock = std::chrono::steady_clock;

        constexpr const char* kEsp = "NFFAdventures.esp";
        constexpr RE::FormID kWithdrawalAb = 0x891;
        constexpr RE::FormID kHighAb = 0x893;
        constexpr RE::FormID kBedQuest = 0x895;
        constexpr int kBedSlots = 8;
        constexpr RE::FormID kIdleNervous = 0x10ACB1;  // Skyrim.esm

        constexpr auto kDrunkRetry = std::chrono::seconds(5);
        constexpr auto kSweatRefresh = std::chrono::seconds(30);
        constexpr auto kBedScan = std::chrono::seconds(10);
        constexpr auto kFidgetLength = std::chrono::seconds(6);
        constexpr float kBedRadius = 4000.0f;  // a little inside the package's search radius (4096)

        struct Runtime {
            Clock::time_point nextDrunk{};
            Clock::time_point nextSweat{};
            Clock::time_point nextBedScan{};
            Clock::time_point nextFidget{};
            Clock::time_point fidgetEnd{};
        };
        std::unordered_map<std::uint32_t, Runtime> g_runtime;

        template <class... Args>
        bool CallStatic(const char* script, const char* function, Args... args) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm) {
                return false;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            return vm->DispatchStaticCall(script, function, RE::MakeFunctionArguments(std::move(args)...), callback);
        }

        void SyncAbility(RE::Actor* actor, bool want, RE::FormID localId) {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* spell = data ? data->LookupForm<RE::SpellItem>(localId, kEsp) : nullptr;
            if (!spell || actor->HasSpell(spell) == want) {
                return;
            }
            if (want) {
                actor->AddSpell(spell);
            } else {
                actor->RemoveSpell(spell);
            }
        }

        // nullopt when this actor's graph has no drunk state (or is not ready).
        std::optional<bool> GraphIsDrunk(RE::Actor* actor) {
            std::int32_t current = 0;
            std::int32_t drunk = 0;
            if (!actor->GetGraphVariableInt("iState", current) ||
                !actor->GetGraphVariableInt("iState_NPCDrunk", drunk)) {
                return std::nullopt;
            }
            return current == drunk;
        }

        // Free on their feet: nothing the stagger or a fidget would break.
        bool IsIdleOnFoot(RE::Actor* actor, const FollowerState& state) {
            const auto* as = actor->AsActorState();
            return as && !state.wereTransformed && !actor->IsDead() && !actor->IsInCombat() && !actor->IsOnMount() &&
                   !actor->IsInRagdollState() && !as->IsWeaponDrawn() && !as->IsSwimming() && !as->IsSneaking() &&
                   !as->IsBleedingOut() && as->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal;
        }

        // The graph drops the state on 3D reload, furniture and combat, so compare and re-send.
        void SyncDrunk(RE::Actor* actor, FollowerState& state, bool want, Runtime& rt, Clock::time_point now) {
            const auto graph = GraphIsDrunk(actor);
            if (want) {
                if (!graph || *graph || now < rt.nextDrunk) {
                    return;
                }
                rt.nextDrunk = now + kDrunkRetry;
                const bool sent = actor->NotifyAnimationGraph("DrunkStart");
                if (!state.drunkApplied) {
                    logger::info("Vice: {} drunk ({})", state.key, sent ? "ok" : "event refused");
                }
                state.drunkApplied = state.drunkApplied || sent;
                return;
            }
            // Only undo our own: NFF has a drunk toggle too.
            if (!state.drunkApplied) {
                return;
            }
            if (graph && *graph) {
                actor->NotifyAnimationGraph("DrunkStop");
                return;  // confirm on the next tick
            }
            state.drunkApplied = false;
        }

        void SyncSweat(RE::Actor* actor, FollowerState& state, bool want, Runtime& rt, Clock::time_point now) {
            if (!Deps().wetFunction) {
                state.sweatApplied = false;
                return;
            }
            if (!want && !state.sweatApplied) {
                return;
            }
            if (want && state.sweatApplied && now < rt.nextSweat) {
                return;
            }
            rt.nextSweat = now + kSweatRefresh;
            if (CallStatic("nffa_SweatUtil", "SetSweaty", static_cast<RE::TESObjectREFR*>(actor), bool{ want })) {
                if (want != state.sweatApplied) {
                    logger::info("Vice: {} sweat {}", state.key, want ? "on" : "off");
                }
                state.sweatApplied = want;
            }
        }

        void TickFidget(RE::Actor* actor, bool want, Runtime& rt, Clock::time_point now) {
            if (rt.fidgetEnd != Clock::time_point{} && now >= rt.fidgetEnd) {
                rt.fidgetEnd = {};
                actor->NotifyAnimationGraph("IdleStop");
            }
            if (!want || now < rt.nextFidget) {
                return;
            }
            static std::mt19937 rng{ std::random_device{}() };
            const bool first = rt.nextFidget == Clock::time_point{};
            rt.nextFidget = now + std::chrono::seconds(std::uniform_int_distribution<int>(first ? 5 : 40, 90)(rng));
            auto* ui = RE::UI::GetSingleton();
            if (first || actor->IsMoving() || (ui && ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME))) {
                return;
            }
            auto* idle = RE::TESForm::LookupByID<RE::TESIdleForm>(kIdleNervous);
            auto* process = actor->GetActorRuntimeData().currentProcess;
            if (idle && process && process->PlayIdle(actor, idle, nullptr)) {
                rt.fidgetEnd = now + kFidgetLength;
            }
        }

        bool BedNearby(RE::Actor* actor) {
            auto* tes = RE::TES::GetSingleton();
            if (!tes) {
                return false;
            }
            bool found = false;
            tes->ForEachReferenceInRange(actor, kBedRadius, [&](RE::TESObjectREFR* ref) {
                auto* base = ref && !ref->IsDisabled() && !ref->IsDeleted() ? ref->GetBaseObject() : nullptr;
                auto* furniture = base ? base->As<RE::TESFurniture>() : nullptr;
                if (furniture && furniture->furnFlags.any(RE::TESFurniture::ActiveMarker::kCanSleep)) {
                    found = true;
                    return RE::BSContainer::ForEachResult::kStop;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return found;
        }

        // wantsBed: everyone who may stay in bed. candidates: the loaded ones who could start now.
        // The alias fill is the only record of who sleeps, so it survives save/load by itself.
        void SyncBeds(const std::unordered_set<std::uint32_t>& wantsBed, const std::vector<RE::Actor*>& candidates,
            Clock::time_point now) {
            static RE::TESQuest* quest = [] {
                auto* data = RE::TESDataHandler::GetSingleton();
                auto* q = data ? data->LookupForm<RE::TESQuest>(kBedQuest, kEsp) : nullptr;
                if (!q) {
                    logger::warn("Vice: bed quest {:06X} not found in {}", kBedQuest, kEsp);
                }
                return q;
            }();
            if (!quest) {
                return;
            }
            if (!quest->IsRunning()) {
                if (candidates.empty()) {
                    return;
                }
                quest->Start();
            }

            std::array<bool, kBedSlots> used{};
            std::unordered_set<std::uint32_t> inBed;
            for (int i = 0; i < kBedSlots; ++i) {
                const auto sleeper = quest->GetAliasedRef(static_cast<std::uint32_t>(i)).get();
                if (!sleeper) {
                    continue;
                }
                used[i] = true;
                const auto id = sleeper->GetFormID();
                // A second slot for the same actor can only be a leftover.
                if (!wantsBed.contains(id) || !inBed.insert(id).second) {
                    // Async: clears the alias and re-evaluates, which wakes them.
                    CallStatic("nffa_DepartUtil", "ClearSlot", static_cast<RE::TESForm*>(quest), std::int32_t{ i },
                        static_cast<RE::TESObjectREFR*>(sleeper.get()));
                }
            }
            for (auto* actor : candidates) {
                const auto id = actor->GetFormID();
                auto& rt = g_runtime[id];
                if (inBed.contains(id) || now < rt.nextBedScan) {
                    continue;
                }
                const auto slot = std::ranges::find(used, false);
                if (slot == used.end()) {
                    break;
                }
                rt.nextBedScan = now + kBedScan;
                if (!BedNearby(actor)) {
                    continue;
                }
                *slot = true;
                quest->ForceRefIntoAlias(static_cast<std::uint32_t>(slot - used.begin()), actor);
                actor->EvaluatePackage(false, false);
                logger::info("Vice: {:08X} off to bed", id);
            }
        }
    }

    void TickVices(Ledger& ledger, const std::function<RE::Actor*(const std::string& key)>& resolve,
        const std::function<bool(std::uint32_t formId)>& onMission) {
        auto* calendar = RE::Calendar::GetSingleton();
        auto* ui = RE::UI::GetSingleton();
        if (!calendar || !resolve || !onMission || (ui && ui->GameIsPaused())) {
            return;
        }
        const float hour = calendar->GetHour();
        const float nowDays = calendar->GetCurrentGameTime();
        const auto now = Clock::now();

        std::unordered_set<std::uint32_t> wantsBed;
        std::vector<RE::Actor*> candidates;
        for (auto& [key, state] : ledger.followers) {
            auto* actor = resolve(key);
            if (!actor) {
                continue;
            }
            const auto id = actor->GetFormID();
            const auto plan = PlanVice(state, hour, nowDays);
            const bool away = onMission(id);
            const bool loaded = actor->Is3DLoaded() && !actor->IsDisabled();

            if (plan.bedtime && !away && !game::IsInPlayerParty(actor) && !actor->IsDead()) {
                wantsBed.insert(id);
                if (loaded && !actor->IsInCombat()) {
                    candidates.push_back(actor);
                }
            }
            // Parked or unloaded: nobody is watching, catch up when they are back.
            if (!loaded || away) {
                continue;
            }
            auto& rt = g_runtime[id];
            const bool onFoot = IsIdleOnFoot(actor, state);
            SyncAbility(actor, plan.withdrawal, kWithdrawalAb);
            SyncAbility(actor, plan.high, kHighAb);
            SyncDrunk(actor, state, plan.drunk && onFoot, rt, now);
            SyncSweat(actor, state, plan.sweaty, rt, now);
            TickFidget(actor, plan.withdrawal && onFoot, rt, now);
        }
        SyncBeds(wantsBed, candidates, now);
    }

    void ResetViceRuntime() { g_runtime.clear(); }
}
