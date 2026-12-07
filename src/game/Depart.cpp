#include "game/Depart.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/Park.h"
#include "game/Travel.h"
#include "mission/TravelMath.h"

#include <chrono>
#include <cmath>
#include <limits>

namespace nffa::game {
    namespace {
        constexpr float kWalkUnits = 2500.0f;
        constexpr float kArriveUnits = 200.0f;
        constexpr float kDoorMarkerInset = 96.0f;
        constexpr auto kWalkTimeout = std::chrono::seconds(18);
        constexpr auto kDoorTimeout = std::chrono::seconds(45);
        constexpr auto kMinWalkBeforeArrive = std::chrono::milliseconds(1500);
        constexpr auto kRepathEvery = std::chrono::seconds(3);

        // Skyrim.esm XMarkerHeading
        constexpr RE::FormID kXMarkerHeading = 0x34;

        struct DepartJob {
            std::uint32_t actorId = 0;
            RE::ObjectRefHandle dest;
            bool ownsDest = false;  // temp XMarker only — never delete real doors
            bool skipWalk = false;  // park on first unpaused tick
            bool pathStarted = false;
            bool doorWalk = false;
            std::chrono::steady_clock::time_point deadline{};
            std::chrono::steady_clock::time_point earliestArrive{};
            std::chrono::steady_clock::time_point nextPathAt{};
        };

        std::mutex g_mx;
        std::vector<DepartJob> g_jobs;

        bool GameReadyForPath() {
            auto* ui = RE::UI::GetSingleton();
            return !ui || !ui->GameIsPaused();
        }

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
            // NFF sandbox OnUpdate reasserts packages and cancels a single PathTo; Tick re-issues.
            actor->EnableAI(true);
            auto* args =
                RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(dest), float{ walkRunPercent });
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            if (!vm->DispatchMethodCall(handle, "Actor", "PathToReference", args, callback)) {
                logger::warn("Depart: PathToReference failed for {:08X}", actor->GetFormID());
            }
        }

        void CleanupDest(DepartJob& job) {
            if (!job.ownsDest) {
                job.dest.reset();
                return;
            }
            if (auto marker = job.dest.get()) {
                marker->Disable();
                marker->SetDelete(true);
            }
            job.dest.reset();
        }

        void FinishDepartJob(DepartJob& job) {
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId)) {
                logger::info("Depart park {:08X}", job.actorId);
                ParkActor(actor);
            }
            CleanupDest(job);
        }

        bool NearDest(RE::Actor* actor, RE::TESObjectREFR* dest) {
            if (!actor || !dest) {
                return false;
            }
            const auto a = actor->GetPosition();
            const auto m = dest->GetPosition();
            return mission::Distance2D(a.x, a.y, m.x, m.y) <= kArriveUnits;
        }

        bool DepartJobDone(const DepartJob& job, std::chrono::steady_clock::time_point now) {
            if (job.skipWalk) {
                return true;
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId);
            if (!actor || !actor->Is3DLoaded()) {
                return true;
            }
            if (!CanDepartWalk(actor)) {
                return true;
            }
            if (now >= job.deadline) {
                return true;
            }
            auto dest = job.dest.get();
            if (!dest) {
                return true;
            }
            // Ignore "already near door" until they've had time to start the send-off.
            return job.pathStarted && now >= job.earliestArrive && NearDest(actor, dest.get());
        }

        RE::TESBoundObject* MarkerBase() {
            return RE::TESForm::LookupByID<RE::TESBoundObject>(kXMarkerHeading);
        }

        RE::TESObjectREFR* PlaceMarkerAt(RE::Actor* actor, const RE::NiPoint3& pos) {
            auto* base = MarkerBase();
            if (!actor || !base) {
                return nullptr;
            }
            const auto placed = actor->PlaceObjectAtMe(base, false);
            if (!placed) {
                return nullptr;
            }
            auto* marker = placed.get();
            marker->SetPosition(pos);
            return marker;
        }

        RE::TESObjectREFR* PlaceWalkMarker(RE::Actor* actor, float destX, float destY) {
            if (!actor) {
                return nullptr;
            }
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
            return PlaceMarkerAt(actor, RE::NiPoint3{ pos.x + dx * kWalkUnits, pos.y + dy * kWalkUnits, pos.z });
        }

        // Marker just inside the door so PathTo stays on interior navmesh (doors path poorly).
        RE::TESObjectREFR* PlaceDoorApproachMarker(RE::Actor* actor, RE::TESObjectREFR* door) {
            if (!actor || !door) {
                return nullptr;
            }
            const auto doorPos = door->GetPosition();
            const auto actorPos = actor->GetPosition();
            float dx = actorPos.x - doorPos.x;
            float dy = actorPos.y - doorPos.y;
            const float len = std::hypot(dx, dy);
            RE::NiPoint3 pos = doorPos;
            if (len > 1.0f) {
                dx /= len;
                dy /= len;
                pos.x += dx * kDoorMarkerInset;
                pos.y += dy * kDoorMarkerInset;
            }
            pos.z = actorPos.z;
            return PlaceMarkerAt(actor, pos);
        }

        bool DoorLeadsOutside(RE::TESObjectREFR* door) {
            if (!door) {
                return false;
            }
            auto* teleport = door->extraList.GetByType<RE::ExtraTeleport>();
            if (!teleport || !teleport->teleportData) {
                return false;
            }
            auto linked = teleport->teleportData->linkedDoor.get();
            if (!linked) {
                return true;
            }
            if (linked->GetWorldspace()) {
                return true;
            }
            auto* destCell = linked->GetParentCell();
            return destCell && !destCell->IsInteriorCell();
        }

        bool IsLoadDoor(RE::TESObjectREFR* ref) {
            if (!ref || ref->IsDisabled()) {
                return false;
            }
            auto* base = ref->GetBaseObject();
            if (!base || base->GetFormType() != RE::FormType::Door) {
                return false;
            }
            return ref->extraList.HasType<RE::ExtraTeleport>();
        }

        RE::TESObjectREFR* FindExitDoor(RE::Actor* actor) {
            auto* cell = actor ? actor->GetParentCell() : nullptr;
            if (!cell || !cell->IsInteriorCell()) {
                return nullptr;
            }
            const auto origin = actor->GetPosition();
            RE::TESObjectREFR* bestOutside = nullptr;
            RE::TESObjectREFR* bestAny = nullptr;
            float bestOutsideDist = std::numeric_limits<float>::max();
            float bestAnyDist = std::numeric_limits<float>::max();

            cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                if (!IsLoadDoor(ref)) {
                    return RE::BSContainer::ForEachResult::kContinue;
                }
                const auto p = ref->GetPosition();
                const float dist = mission::Distance2D(origin.x, origin.y, p.x, p.y);
                if (dist < bestAnyDist) {
                    bestAnyDist = dist;
                    bestAny = ref;
                }
                if (DoorLeadsOutside(ref) && dist < bestOutsideDist) {
                    bestOutsideDist = dist;
                    bestOutside = ref;
                }
                return RE::BSContainer::ForEachResult::kContinue;
            });
            return bestOutside ? bestOutside : bestAny;
        }

        DepartJob MakeJob(std::uint32_t id, RE::TESObjectREFR* dest, bool ownsDest, bool skipWalk, bool doorWalk) {
            DepartJob job;
            job.actorId = id;
            if (dest) {
                job.dest = dest->CreateRefHandle();
            }
            job.ownsDest = ownsDest;
            job.skipWalk = skipWalk;
            job.doorWalk = doorWalk;
            const auto now = std::chrono::steady_clock::now();
            // Deadline starts when PathTo first runs (or immediately for skipWalk).
            job.deadline = now + (doorWalk ? kDoorTimeout : kWalkTimeout);
            job.earliestArrive = now + kMinWalkBeforeArrive;
            job.nextPathAt = now;
            return job;
        }

        void PumpPath(DepartJob& job, std::chrono::steady_clock::time_point now) {
            if (job.skipWalk || now < job.nextPathAt) {
                return;
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId);
            auto dest = job.dest.get();
            if (!actor || !actor->Is3DLoaded() || !dest || !CanDepartWalk(actor)) {
                return;
            }
            CallPathTo(actor, dest.get(), 1.0f);
            if (!job.pathStarted) {
                job.pathStarted = true;
                job.earliestArrive = now + kMinWalkBeforeArrive;
                job.deadline = now + (job.doorWalk ? kDoorTimeout : kWalkTimeout);
                logger::info("Depart PathTo {:08X} -> {:08X}", job.actorId, dest->GetFormID());
            }
            job.nextPathAt = now + kRepathEvery;
        }

        void ReturnOne(RE::Actor* actor) {
            if (!actor) {
                return;
            }
            actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
            if (NffHomeAnchor(actor)) {
                ReturnActorToNffHome(actor);
                return;
            }
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (player) {
                RelocateActor(actor, player, true);
                NFFA_DEBUG("Return near player (no home marker) {:08X}", actor->GetFormID());
            } else {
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
        if (pWs && aWs && pWs == aWs) {
            return true;
        }
        auto* pCell = player->GetParentCell();
        auto* aCell = actor->GetParentCell();
        return pCell && aCell && pCell == aCell && aCell->IsInteriorCell();
    }

    void BeginMissionDepart(const std::vector<std::uint32_t>& memberIds, std::string_view zone) {
        const auto dest = mission::ZoneXy(zone);
        std::vector<DepartJob> started;
        for (auto id : memberIds) {
            auto* actor = ActorByFormId(id);
            if (!actor) {
                logger::warn("Depart: missing actor {:08X}", id);
                continue;
            }
            actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);

            // Never ParkActor while Magelight still has the game paused — MoveTo fails and AI-off
            // freezes them in place. Queue a job; TickDepart parks once the UI is gone.
            if (!CanDepartWalk(actor)) {
                logger::info("Depart {:08X}: not near player — park after UI", id);
                started.push_back(MakeJob(id, nullptr, false, true, false));
                continue;
            }

            auto* cell = actor->GetParentCell();
            if (cell && cell->IsInteriorCell()) {
                if (auto* door = FindExitDoor(actor)) {
                    if (auto* marker = PlaceDoorApproachMarker(actor, door)) {
                        logger::info("Depart {:08X}: queue walk to exit door {:08X}", id, door->GetFormID());
                        started.push_back(MakeJob(id, marker, true, false, true));
                        continue;
                    }
                }
                logger::info("Depart {:08X}: no usable exit door — park after UI", id);
                started.push_back(MakeJob(id, nullptr, false, true, false));
                continue;
            }

            auto* marker = PlaceWalkMarker(actor, dest.x, dest.y);
            if (!marker) {
                logger::info("Depart {:08X}: no zone marker — park after UI", id);
                started.push_back(MakeJob(id, nullptr, false, true, false));
                continue;
            }
            logger::info("Depart {:08X}: queue walk toward zone", id);
            started.push_back(MakeJob(id, marker, true, false, false));
        }
        if (!started.empty()) {
            std::lock_guard lock(g_mx);
            g_jobs.insert(g_jobs.end(), started.begin(), started.end());
        }
    }

    void TickDepart() {
        // Magelight UI pauses the game; PathTo and MoveTo only stick after it closes.
        if (!GameReadyForPath()) {
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        std::vector<DepartJob> done;
        {
            std::lock_guard lock(g_mx);
            for (auto it = g_jobs.begin(); it != g_jobs.end();) {
                PumpPath(*it, now);
                if (DepartJobDone(*it, now)) {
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
            CleanupDest(removed);
        }
    }

    void BeginMissionReturn(const std::vector<std::uint32_t>& memberIds) {
        for (auto id : memberIds) {
            CancelDepart(id);
            ReturnOne(ActorByFormId(id));
        }
    }

    void TickReturn() {
        // Return finishes on the SKSE task queue (RelocateActor → FinishRelocate).
    }
}
