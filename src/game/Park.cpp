#include "game/Park.h"

#include "Debug.h"
#include "game/GearTrace.h"
#include "game/Nff.h"
#include "game/TutorialNotify.h"
#include "mission/TravelMath.h"

#include <chrono>
#include <cmath>
#include <memory>
#include <numbers>

namespace nffa::game {
    namespace {
        RE::TESObjectREFR* g_holdMarker = nullptr;
        std::mutex g_parkMx;
        std::unordered_set<std::uint32_t> g_parked;

        // NFF warp-style offset so a party doesn't stack on the player.
        constexpr float kReturnPlopInterior = 128.0f;
        constexpr float kReturnPlopExterior = 256.0f;

        // Returned followers whose package gets logged once their AI has had time to pick one.
        constexpr auto kReturnCheckDelay = std::chrono::seconds(5);
        std::unordered_map<std::uint32_t, std::chrono::steady_clock::time_point> g_returnChecks;  // g_parkMx

        // Forced full reset. A plain (false, false) only queues a re-check, which leaves the AI state from
        // the mission in place: they stood still at home until the console's resetai.
        void RestartAI(RE::Actor* actor) {
            actor->EvaluatePackage(true, true);
            std::lock_guard lock(g_parkMx);
            g_returnChecks[actor->GetFormID()] = std::chrono::steady_clock::now() + kReturnCheckDelay;
        }

        bool StillStranded(RE::Actor* actor) {
            return actor && (actor->IsDisabled() || IsInHoldingCell(actor));
        }

        void FinishRelocate(std::uint32_t id, bool plopNearPlayer) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor) {
                return;
            }
            // Disable-fallback park only — Enable once, never Disable on return.
            if (actor->IsDisabled()) {
                actor->Enable(false);
            }
            actor->EnableAI(true);

            auto* player = RE::PlayerCharacter::GetSingleton();
            if (plopNearPlayer && player) {
                const auto p = player->GetPosition();
                const float dist = player->GetWorldspace() ? kReturnPlopExterior : kReturnPlopInterior;
                const float ang = static_cast<float>(id % 12) * (std::numbers::pi_v<float> / 6.0f);
                // Plain MoveTo with offset — same pattern as NFF sandbox warp.
                actor->MoveTo(player);
                actor->SetPosition(
                    RE::NiPoint3{ p.x + std::cos(ang) * dist, p.y + std::sin(ang) * dist, p.z }, true);
                actor->MoveToNearestNavmesh(0.0f);
            }

            // MoveTo from the hold can fail silently when there was no usable dest — pull to player.
            if (StillStranded(actor) && player) {
                logger::warn("Return {:08X} still in hold/disabled — falling back to player", id);
                if (actor->IsDisabled()) {
                    actor->Enable(false);
                }
                actor->EnableAI(true);
                actor->MoveTo(player);
            }

            if (StillStranded(actor)) {
                logger::warn("Return {:08X} still stranded after player fallback", id);
            }
            UnmarkParked(actor);
            RestartAI(actor);
            TraceGear(actor, "back from mission");
            NFFA_DEBUG("Return settled {:08X} plop={} cell={:08X}", id, plopNearPlayer,
                actor->GetParentCell() ? actor->GetParentCell()->GetFormID() : 0);
        }
    }

    void SetHoldMarker(RE::TESObjectREFR* marker) {
        g_holdMarker = marker;
        if (marker) {
            logger::info("Holding marker {:08X} cell {:08X}", marker->GetFormID(),
                marker->GetParentCell() ? marker->GetParentCell()->GetFormID() : 0);
        }
    }

    RE::TESObjectREFR* HoldMarker() { return g_holdMarker; }

    RE::TESObjectCELL* HoldingCell() { return g_holdMarker ? g_holdMarker->GetParentCell() : nullptr; }

    bool IsInHoldingCell(RE::Actor* actor) {
        auto* hold = HoldingCell();
        auto* cell = actor ? actor->GetParentCell() : nullptr;
        return hold && cell && cell->GetFormID() == hold->GetFormID();
    }

    bool IsSecurelyParked(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        // Disable()-fallback park has no hold cell; treat as secure.
        if (actor->IsDisabled()) {
            return true;
        }
        return IsInHoldingCell(actor);
    }

    bool ParkActor(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        TraceGear(actor, "before parking");
        actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
        // Parking usually interrupts the depart walk; drop its forced package or it is still there on return.
        if (auto* process = actor->GetActorRuntimeData().currentProcess) {
            process->SetRunOncePackage(nullptr, actor);
        }
        // NFF home packages will otherwise walk them out of the hold and trip false recalls.
        actor->EnableAI(false);
        if (g_holdMarker) {
            actor->MoveTo(g_holdMarker);
        } else {
            logger::warn("No holding marker — falling back to Disable for {:08X}", actor->GetFormID());
            actor->Disable();
        }
        {
            std::lock_guard lock(g_parkMx);
            g_parked.insert(actor->GetFormID());
            g_returnChecks.erase(actor->GetFormID());
        }
        TraceGear(actor, "parked");
        NFFA_DEBUG("Parked {:08X}", actor->GetFormID());
        return true;
    }

    RE::TESObjectREFR* NffHomeAnchor(RE::Actor* actor) {
        // Real NFF home-base marker only — outfit chests are for gear score, not return.
        return HomeMarker(actor);
    }

    void UnmarkParked(RE::Actor* actor) {
        if (!actor) {
            return;
        }
        std::lock_guard lock(g_parkMx);
        g_parked.erase(actor->GetFormID());
    }

    void RelocateActor(RE::Actor* actor, RE::TESObjectREFR* dest, bool plopNearPlayer) {
        if (!actor || !dest) {
            return;
        }
        TraceGear(actor, "leaving hold");
        // NFF warp style: never Disable on leave. Enable only if Disable-fallback park left them off.
        if (actor->IsDisabled()) {
            actor->Enable(false);
        }
        actor->EnableAI(true);
        actor->MoveTo(dest);

        const auto id = actor->GetFormID();
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([id, plopNearPlayer] { FinishRelocate(id, plopNearPlayer); });
        } else {
            FinishRelocate(id, plopNearPlayer);
        }
    }

    bool ReturnActorToNffHome(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        RE::TESObjectREFR* home = NffHomeAnchor(actor);
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (home) {
            RelocateActor(actor, home, false);
        } else if (player) {
            logger::warn("No NFF home marker for {:08X} — returning near player", actor->GetFormID());
            RelocateActor(actor, player, true);
        } else {
            if (actor->IsDisabled()) {
                actor->Enable(false);
            }
            actor->EnableAI(true);
            UnmarkParked(actor);
            RestartAI(actor);
            logger::warn("No NFF home and no player for {:08X} — package eval only", actor->GetFormID());
        }
        return true;
    }

    void LogReturnedPackages() {
        const auto now = std::chrono::steady_clock::now();
        std::vector<std::uint32_t> due;
        {
            std::lock_guard lock(g_parkMx);
            std::erase_if(g_returnChecks, [&](const auto& check) {
                if (now < check.second) {
                    return false;
                }
                due.push_back(check.first);
                return true;
            });
        }
        for (auto id : due) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor) {
                continue;
            }
            const auto* pack = actor->GetCurrentPackage();
            const auto* cell = actor->GetParentCell();
            logger::info("Returned {:08X}: package {:08X} cell {:08X} loaded={}", id, pack ? pack->GetFormID() : 0,
                cell ? cell->GetFormID() : 0, actor->Is3DLoaded());
        }
    }

    bool IsParked(std::uint32_t formId) {
        std::lock_guard lock(g_parkMx);
        return g_parked.contains(formId);
    }

    std::vector<model::FormRef> ParkedRefs() {
        std::vector<std::uint32_t> ids;
        {
            std::lock_guard lock(g_parkMx);
            ids.assign(g_parked.begin(), g_parked.end());
        }
        std::vector<model::FormRef> out;
        out.reserve(ids.size());
        for (auto id : ids) {
            auto ref = model::RefOfRuntimeId(id);
            if (!ref.empty()) {
                out.push_back(std::move(ref));
            }
        }
        return out;
    }

    void RestoreParkedRefs(const std::vector<model::FormRef>& refs) {
        std::lock_guard lock(g_parkMx);
        g_parked.clear();
        for (const auto& ref : refs) {
            if (auto id = model::ResolveRuntimeId(ref)) {
                g_parked.insert(id);
            }
        }
    }

    void ClearParked() {
        std::lock_guard lock(g_parkMx);
        g_parked.clear();
        g_returnChecks.clear();
    }

    void ReconcileParked(const std::vector<std::uint32_t>& stillOnMission) {
        std::unordered_set<std::uint32_t> keep(stillOnMission.begin(), stillOnMission.end());
        std::vector<std::uint32_t> stray;
        {
            std::lock_guard lock(g_parkMx);
            for (auto id : g_parked) {
                if (!keep.contains(id)) {
                    stray.push_back(id);
                }
            }
        }
        for (auto id : stray) {
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(id)) {
                ReturnActorToNffHome(actor);
            } else {
                std::lock_guard lock(g_parkMx);
                g_parked.erase(id);
            }
        }
    }

    namespace {
        bool NearPlayerForUnstick(RE::Actor* actor, RE::Actor* player) {
            if (!actor || !player) {
                return false;
            }
            auto* aCell = actor->GetParentCell();
            auto* pCell = player->GetParentCell();
            if (aCell && pCell && aCell->GetFormID() == pCell->GetFormID()) {
                return true;
            }
            auto* aWs = actor->GetWorldspace();
            auto* pWs = player->GetWorldspace();
            if (!aWs || !pWs || aWs != pWs) {
                return false;
            }
            constexpr float kNearUnits = 4096.0f;
            const auto a = actor->GetPosition();
            const auto p = player->GetPosition();
            return mission::Distance2D(a.x, a.y, p.x, p.y) <= kNearUnits;
        }

        bool NeedsUnstick(RE::Actor* actor, std::uint32_t id, RE::Actor* player) {
            if (!actor || actor->IsDead()) {
                return false;
            }
            if (actor->IsDisabled() || IsInHoldingCell(actor) || IsParked(id)) {
                return true;
            }
            // Invisible-but-present (quest marker, no body) — only if already near the player.
            if (NearPlayerForUnstick(actor, player) && (!actor->Is3DLoaded() || !actor->Get3D(false))) {
                return true;
            }
            return false;
        }

        struct UnstickJob {
            std::vector<std::uint32_t> ids;
            std::size_t i = 0;
        };

        void PumpUnstick(std::shared_ptr<UnstickJob> job) {
            if (!job) {
                return;
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player || job->i >= job->ids.size()) {
                ScheduleForceRefreshTrackers();
                return;
            }

            const auto id = job->ids[job->i++];
            if (auto* actor = ActorByFormId(id)) {
                // Same path as mission return — no Disable, plain MoveTo near player.
                logger::info("Unstick: relocate {:08X} near player", id);
                RelocateActor(actor, player, true);
            }

            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([job] { PumpUnstick(job); });
            } else {
                PumpUnstick(job);
            }
        }
    }

    std::size_t UnstickFollowersNearPlayer(const std::unordered_set<std::uint32_t>& skipIds) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) {
            return 0;
        }

        std::unordered_set<std::uint32_t> candidates;
        for (auto* a : EnumerateStoredFollowers()) {
            if (a) {
                candidates.insert(a->GetFormID());
            }
        }
        for (const auto& ref : ParkedRefs()) {
            if (auto id = model::ResolveRuntimeId(ref)) {
                candidates.insert(id);
            }
        }

        auto job = std::make_shared<UnstickJob>();
        job->ids.reserve(candidates.size());
        for (auto id : candidates) {
            if (skipIds.contains(id)) {
                continue;
            }
            auto* actor = ActorByFormId(id);
            if (!NeedsUnstick(actor, id, player)) {
                continue;
            }
            job->ids.push_back(id);
        }

        if (job->ids.empty()) {
            return 0;
        }

        logger::info("Unstick: queued {} follower(s), one per frame", job->ids.size());
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([job] { PumpUnstick(job); });
        } else {
            PumpUnstick(job);
        }
        return job->ids.size();
    }
}
