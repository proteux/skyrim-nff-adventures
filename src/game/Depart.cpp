#include "game/Depart.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Park.h"
#include "game/Travel.h"
#include "mission/TravelMath.h"

#include <chrono>
#include <cmath>
#include <numbers>

namespace nffa::game {
    namespace {
        constexpr float kWalkUnits = 2500.0f;
        constexpr float kArriveUnits = 200.0f;
        constexpr auto kWalkTimeout = std::chrono::seconds(18);

        // Skyrim.esm XMarkerHeading
        constexpr RE::FormID kXMarkerHeading = 0x34;

        struct DepartJob {
            std::uint32_t actorId = 0;
            RE::ObjectRefHandle marker;
            std::chrono::steady_clock::time_point deadline{};
        };

        struct ReturnJob {
            std::uint32_t actorId = 0;
            RE::ObjectRefHandle marker;
            std::chrono::steady_clock::time_point deadline{};
        };

        struct PendingDepart {
            std::vector<std::uint32_t> memberIds;
            std::string zone;
        };

        std::mutex g_mx;
        std::vector<DepartJob> g_jobs;
        std::vector<ReturnJob> g_returnJobs;
        std::vector<PendingDepart> g_pending;

        void CallPathTo(RE::Actor* actor, RE::TESObjectREFR* dest, float walkRunPercent) {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !actor || !dest) {
                return;
            }
            auto* policy = vm->GetObjectHandlePolicy();
            if (!policy) {
                return;
            }
            const auto handle = policy->GetHandleForObject(actor->GetFormType(), actor);
            if (!handle || handle == static_cast<RE::VMHandle>(0)) {
                logger::warn("Depart: no VM handle for {:08X}", actor->GetFormID());
                return;
            }
            // Literals/rvalues required — MakeFunctionArguments rejects float lvalues.
            auto* args =
                RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(dest), float{ walkRunPercent });
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            if (!vm->DispatchMethodCall(handle, "Actor", "PathToReference", args, callback)) {
                logger::warn("Depart: PathToReference failed for {:08X}", actor->GetFormID());
            }
        }

        void FinishDepartJob(DepartJob& job) {
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId)) {
                ParkActor(actor);
            }
            if (auto marker = job.marker.get()) {
                marker->Disable();
                marker->SetDelete(true);
            }
            job.marker.reset();
        }

        void FinishReturnJob(ReturnJob& job) {
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId)) {
                actor->EnableAI(true);
                actor->EvaluatePackage(false, false);
            }
            if (auto marker = job.marker.get()) {
                marker->Disable();
                marker->SetDelete(true);
            }
            job.marker.reset();
        }

        bool DepartJobDone(const DepartJob& job) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId);
            if (!actor || !actor->Is3DLoaded() || !CanDepartWalk(actor)) {
                return true;
            }
            if (std::chrono::steady_clock::now() >= job.deadline) {
                return true;
            }
            auto marker = job.marker.get();
            if (!marker) {
                return true;
            }
            const auto a = actor->GetPosition();
            const auto m = marker->GetPosition();
            return mission::Distance2D(a.x, a.y, m.x, m.y) <= kArriveUnits;
        }

        bool ReturnJobDone(const ReturnJob& job) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId);
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!actor || !player || !actor->Is3DLoaded()) {
                return true;
            }
            if (std::chrono::steady_clock::now() >= job.deadline) {
                return true;
            }
            // Prefer marker if still valid; else walk toward the player.
            if (auto marker = job.marker.get()) {
                const auto a = actor->GetPosition();
                const auto m = marker->GetPosition();
                if (mission::Distance2D(a.x, a.y, m.x, m.y) <= kArriveUnits) {
                    return true;
                }
            }
            const auto a = actor->GetPosition();
            const auto p = player->GetPosition();
            return mission::Distance2D(a.x, a.y, p.x, p.y) <= kArriveUnits;
        }

        RE::TESObjectREFR* PlaceWalkMarker(RE::Actor* actor, float destX, float destY) {
            auto* base = RE::TESForm::LookupByID<RE::TESBoundObject>(kXMarkerHeading);
            if (!actor || !base) {
                return nullptr;
            }
            const auto placed = actor->PlaceObjectAtMe(base, false);
            if (!placed) {
                return nullptr;
            }
            auto* marker = placed.get();
            const auto pos = actor->GetPosition();
            float dx = destX - pos.x;
            float dy = destY - pos.y;
            const float len = std::hypot(dx, dy);
            if (len > 1.0f) {
                dx /= len;
                dy /= len;
            } else {
                dx = 1.0f;
                dy = 0.0f;
            }
            marker->SetPosition(RE::NiPoint3{ pos.x + dx * kWalkUnits, pos.y + dy * kWalkUnits, pos.z });
            return marker;
        }

        RE::TESObjectREFR* PlaceMarkerAt(RE::Actor* nearActor, const RE::NiPoint3& pos) {
            auto* base = RE::TESForm::LookupByID<RE::TESBoundObject>(kXMarkerHeading);
            if (!nearActor || !base) {
                return nullptr;
            }
            const auto placed = nearActor->PlaceObjectAtMe(base, false);
            if (!placed) {
                return nullptr;
            }
            auto* marker = placed.get();
            marker->SetPosition(pos);
            return marker;
        }

        void AppearAtHomeInterior(RE::Actor* actor, RE::TESObjectREFR* home) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (actor->IsDisabled()) {
                actor->Enable(false);
            }
            actor->EnableAI(true);
            UnmarkParked(actor);
            // Prefer beside the player so they are findable; fall back to home.
            if (player) {
                actor->MoveTo(player);
                const auto p = player->GetPosition();
                const float ang =
                    static_cast<float>(actor->GetFormID() % 8) * (std::numbers::pi_v<float> / 4.0f);
                constexpr float kBeside = 80.0f;
                actor->SetPosition(
                    RE::NiPoint3{ p.x + std::cos(ang) * kBeside, p.y + std::sin(ang) * kBeside, p.z }, true);
            } else if (home) {
                actor->MoveTo(home);
            }
            actor->EvaluatePackage(false, false);
            NFFA_DEBUG("Return appear interior {:08X}", actor->GetFormID());
        }

        bool StartReturnWalkExterior(RE::Actor* actor, RE::TESObjectREFR* home) {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!actor || !player || !home) {
                return false;
            }
            if (actor->IsDisabled()) {
                actor->Enable(false);
            }
            actor->EnableAI(true);
            UnmarkParked(actor);

            // Enter the home worldspace, then stand off so PathTo can walk them in.
            actor->MoveTo(home);
            const auto dest = player->GetPosition();
            const float ang =
                static_cast<float>(actor->GetFormID() % 12) * (std::numbers::pi_v<float> / 6.0f);
            const RE::NiPoint3 spawn{ dest.x + std::cos(ang) * kWalkUnits, dest.y + std::sin(ang) * kWalkUnits,
                dest.z };
            actor->SetPosition(spawn, true);

            auto* marker = PlaceMarkerAt(actor, dest);
            if (!marker) {
                // Still nearby — settle without a path.
                actor->EvaluatePackage(false, false);
                return true;
            }
            // Tired: walk, don't run.
            CallPathTo(actor, marker, 0.0f);

            ReturnJob job;
            job.actorId = actor->GetFormID();
            job.marker = marker->CreateRefHandle();
            job.deadline = std::chrono::steady_clock::now() + kWalkTimeout;
            {
                std::lock_guard lock(g_mx);
                g_returnJobs.push_back(std::move(job));
            }
            NFFA_DEBUG("Return walk {:08X} toward home", actor->GetFormID());
            return true;
        }

        void ReturnOne(RE::Actor* actor) {
            if (!actor) {
                return;
            }
            actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
            if (!PlayerNearNffHome(actor)) {
                ReturnActorToNffHome(actor);
                return;
            }
            auto* home = NffHomeAnchor(actor);
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!home || !player) {
                ReturnActorToNffHome(actor);
                return;
            }

            const bool homeInterior = home->GetParentCell() && !home->GetWorldspace();
            if (homeInterior) {
                AppearAtHomeInterior(actor, home);
                return;
            }

            // Exterior home + player in same worldspace (PlayerNearNffHome already gated).
            if (!StartReturnWalkExterior(actor, home)) {
                ReturnActorToNffHome(actor);
            }
        }
    }

    bool CanDepartWalk(RE::Actor* actor) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!actor || !player || actor == player || !actor->Is3DLoaded()) {
            return false;
        }
        const auto* pWs = player->GetWorldspace();
        const auto* aWs = actor->GetWorldspace();
        return pWs && aWs && pWs == aWs;
    }

    void BeginMissionDepart(const std::vector<std::uint32_t>& memberIds, std::string_view zone) {
        const auto dest = mission::ZoneXy(zone);
        std::vector<DepartJob> started;
        for (auto id : memberIds) {
            auto* actor = ActorByFormId(id);
            if (!actor) {
                continue;
            }
            actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
            if (!CanDepartWalk(actor)) {
                ParkActor(actor);
                continue;
            }
            auto* marker = PlaceWalkMarker(actor, dest.x, dest.y);
            if (!marker) {
                ParkActor(actor);
                continue;
            }
            CallPathTo(actor, marker, 1.0f);
            DepartJob job;
            job.actorId = id;
            job.marker = marker->CreateRefHandle();
            job.deadline = std::chrono::steady_clock::now() + kWalkTimeout;
            started.push_back(std::move(job));
            NFFA_DEBUG("Depart walk {:08X} toward zone", id);
        }
        if (!started.empty()) {
            std::lock_guard lock(g_mx);
            g_jobs.insert(g_jobs.end(), started.begin(), started.end());
        }
    }

    void QueueMissionDepart(const std::vector<std::uint32_t>& memberIds, std::string_view zone) {
        if (memberIds.empty()) {
            return;
        }
        PendingDepart pending;
        pending.memberIds = memberIds;
        pending.zone = std::string(zone);
        {
            std::lock_guard lock(g_mx);
            g_pending.push_back(std::move(pending));
        }
        NFFA_DEBUG("Depart queued ({} members) until board close", memberIds.size());
    }

    void FlushPendingDeparts() {
        std::vector<PendingDepart> pending;
        {
            std::lock_guard lock(g_mx);
            pending.swap(g_pending);
        }
        for (auto& p : pending) {
            BeginMissionDepart(p.memberIds, p.zone);
        }
    }

    void TickDepart() {
        std::vector<DepartJob> done;
        {
            std::lock_guard lock(g_mx);
            for (auto it = g_jobs.begin(); it != g_jobs.end();) {
                if (DepartJobDone(*it)) {
                    done.push_back(std::move(*it));
                    it = g_jobs.erase(it);
                } else {
                    ++it;
                }
            }
        }
        for (auto& job : done) {
            FinishDepartJob(job);
        }
    }

    void CancelDepart(std::uint32_t actorId) {
        DepartJob removed;
        bool found = false;
        {
            std::lock_guard lock(g_mx);
            for (auto& p : g_pending) {
                std::erase(p.memberIds, actorId);
            }
            std::erase_if(g_pending, [](const PendingDepart& p) { return p.memberIds.empty(); });
            for (auto it = g_jobs.begin(); it != g_jobs.end(); ++it) {
                if (it->actorId == actorId) {
                    removed = std::move(*it);
                    g_jobs.erase(it);
                    found = true;
                    break;
                }
            }
        }
        if (found) {
            if (auto marker = removed.marker.get()) {
                marker->Disable();
                marker->SetDelete(true);
            }
        }
    }

    void BeginMissionReturn(const std::vector<std::uint32_t>& memberIds) {
        for (auto id : memberIds) {
            CancelDepart(id);
            ReturnOne(ActorByFormId(id));
        }
    }

    void TickReturn() {
        std::vector<ReturnJob> done;
        {
            std::lock_guard lock(g_mx);
            for (auto it = g_returnJobs.begin(); it != g_returnJobs.end();) {
                if (ReturnJobDone(*it)) {
                    done.push_back(std::move(*it));
                    it = g_returnJobs.erase(it);
                } else {
                    ++it;
                }
            }
        }
        for (auto& job : done) {
            FinishReturnJob(job);
        }
    }
}
