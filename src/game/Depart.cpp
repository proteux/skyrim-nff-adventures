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
        constexpr float kMovedUnits = 96.0f;
        constexpr float kDoorMarkerInset = 96.0f;
        constexpr auto kWalkTimeout = std::chrono::seconds(18);
        constexpr auto kDoorTimeout = std::chrono::seconds(30);
        constexpr auto kMinWalkBeforeArrive = std::chrono::seconds(3);
        constexpr auto kReassertEvery = std::chrono::seconds(2);

        // Skyrim.esm XMarkerHeading
        constexpr RE::FormID kXMarkerHeading = 0x34;

        RE::TESPackage* g_departTravel = nullptr;

        struct DepartJob {
            std::uint32_t actorId = 0;
            RE::ObjectRefHandle dest;
            RE::ObjectRefHandle savedLinked;  // prior null-keyword linked ref (may be empty)
            bool ownsDest = false;
            bool skipWalk = false;
            bool pathStarted = false;
            bool doorWalk = false;
            bool linkedApplied = false;
            float startX = 0.0f;
            float startY = 0.0f;
            float startDist = 0.0f;
            std::chrono::steady_clock::time_point deadline{};
            std::chrono::steady_clock::time_point earliestArrive{};
            std::chrono::steady_clock::time_point nextAssertAt{};
        };

        std::mutex g_mx;
        std::vector<DepartJob> g_jobs;

        bool GameReadyForPath() {
            auto* ui = RE::UI::GetSingleton();
            return !ui || !ui->GameIsPaused();
        }

        float Dist2D(float ax, float ay, float bx, float by) {
            return mission::Distance2D(ax, ay, bx, by);
        }

        void ApplyLinkedRef(RE::Actor* actor, RE::TESObjectREFR* target) {
            if (!actor) {
                return;
            }
            // null keyword = CK default linked ref (package LocationKeyword with null link).
            actor->extraList.SetLinkedRef(target, nullptr);
        }

        void SaveAndSetLinkedRef(DepartJob& job, RE::Actor* actor, RE::TESObjectREFR* marker) {
            if (!actor || !marker) {
                return;
            }
            if (auto* prior = actor->GetLinkedRef(nullptr)) {
                job.savedLinked = prior->CreateRefHandle();
            } else {
                job.savedLinked.reset();
            }
            ApplyLinkedRef(actor, marker);
            job.linkedApplied = true;
        }

        void RestoreLinkedRef(DepartJob& job, RE::Actor* actor) {
            if (!actor || !job.linkedApplied) {
                return;
            }
            auto prior = job.savedLinked.get();
            ApplyLinkedRef(actor, prior ? prior.get() : nullptr);
            job.savedLinked.reset();
            job.linkedApplied = false;
        }

        bool ApplyDepartPackage(RE::Actor* actor) {
            if (!actor || !g_departTravel) {
                return false;
            }
            auto* process = actor->GetActorRuntimeData().currentProcess;
            if (!process) {
                return false;
            }
            actor->EnableAI(true);
            process->SetRunOncePackage(g_departTravel, actor);
            // immediate=true, resetAI=false — resetAI=true froze actors in the portrait booth.
            actor->EvaluatePackage(true, false);
            return true;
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
                RestoreLinkedRef(job, actor);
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
            return Dist2D(a.x, a.y, m.x, m.y) <= kArriveUnits;
        }

        bool HasMoved(const DepartJob& job, RE::Actor* actor) {
            if (!actor) {
                return false;
            }
            const auto p = actor->GetPosition();
            return Dist2D(job.startX, job.startY, p.x, p.y) >= kMovedUnits;
        }

        bool DepartJobDone(const DepartJob& job, std::chrono::steady_clock::time_point now) {
            if (job.skipWalk) {
                return true;
            }
            if (!job.pathStarted) {
                return false;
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
            if (now < job.earliestArrive || !NearDest(actor, dest.get())) {
                return false;
            }
            if (job.startDist <= kArriveUnits + 32.0f) {
                return true;
            }
            return HasMoved(job, actor);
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
                const float dist = Dist2D(origin.x, origin.y, p.x, p.y);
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

        DepartJob MakeJob(std::uint32_t id, RE::TESObjectREFR* dest, bool ownsDest, bool skipWalk, bool doorWalk,
            RE::Actor* actor) {
            DepartJob job;
            job.actorId = id;
            if (dest) {
                job.dest = dest->CreateRefHandle();
            }
            job.ownsDest = ownsDest;
            job.skipWalk = skipWalk;
            job.doorWalk = doorWalk;
            if (actor) {
                const auto p = actor->GetPosition();
                job.startX = p.x;
                job.startY = p.y;
                if (dest) {
                    const auto d = dest->GetPosition();
                    job.startDist = Dist2D(p.x, p.y, d.x, d.y);
                }
            }
            const auto now = std::chrono::steady_clock::now();
            job.deadline = now + (doorWalk ? kDoorTimeout : kWalkTimeout);
            job.earliestArrive = now + kMinWalkBeforeArrive;
            job.nextAssertAt = now;
            return job;
        }

        void StartOrReassert(DepartJob& job, std::chrono::steady_clock::time_point now) {
            if (job.skipWalk || now < job.nextAssertAt) {
                return;
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId);
            auto dest = job.dest.get();
            if (!actor || !actor->Is3DLoaded() || !dest || !CanDepartWalk(actor)) {
                return;
            }
            if (!g_departTravel) {
                return;
            }

            if (!job.linkedApplied) {
                SaveAndSetLinkedRef(job, actor, dest.get());
            } else {
                // Marker handle can go stale; keep the link pointed at the live dest.
                ApplyLinkedRef(actor, dest.get());
            }

            if (!ApplyDepartPackage(actor)) {
                logger::warn("Depart: package apply failed for {:08X}", job.actorId);
                return;
            }

            if (!job.pathStarted) {
                job.pathStarted = true;
                const auto p = actor->GetPosition();
                job.startX = p.x;
                job.startY = p.y;
                const auto d = dest->GetPosition();
                job.startDist = Dist2D(p.x, p.y, d.x, d.y);
                job.earliestArrive = now + kMinWalkBeforeArrive;
                job.deadline = now + (job.doorWalk ? kDoorTimeout : kWalkTimeout);
                logger::info("Depart package {:08X} -> {:08X} (dist={:.0f})", job.actorId, dest->GetFormID(),
                    job.startDist);
            }
            job.nextAssertAt = now + kReassertEvery;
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

    void SetDepartTravelPackage(RE::TESPackage* pack) {
        g_departTravel = pack;
        if (pack) {
            logger::info("Depart travel package {:08X}", pack->GetFormID());
        }
    }

    RE::TESPackage* DepartTravelPackage() { return g_departTravel; }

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
        const bool havePack = g_departTravel != nullptr;
        if (!havePack) {
            logger::warn("Depart travel package missing — walkers will park after UI");
        }

        std::vector<DepartJob> started;
        for (auto id : memberIds) {
            auto* actor = ActorByFormId(id);
            if (!actor) {
                logger::warn("Depart: missing actor {:08X}", id);
                continue;
            }
            actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);

            if (!havePack || !CanDepartWalk(actor)) {
                logger::info("Depart {:08X}: {} — park after UI", id,
                    havePack ? "not near player" : "no travel package");
                started.push_back(MakeJob(id, nullptr, false, true, false, actor));
                continue;
            }

            auto* cell = actor->GetParentCell();
            if (cell && cell->IsInteriorCell()) {
                if (auto* door = FindExitDoor(actor)) {
                    if (auto* marker = PlaceDoorApproachMarker(actor, door)) {
                        logger::info("Depart {:08X}: queue walk to exit door {:08X}", id, door->GetFormID());
                        started.push_back(MakeJob(id, marker, true, false, true, actor));
                        continue;
                    }
                }
                logger::info("Depart {:08X}: no usable exit door — park after UI", id);
                started.push_back(MakeJob(id, nullptr, false, true, false, actor));
                continue;
            }

            auto* marker = PlaceWalkMarker(actor, dest.x, dest.y);
            if (!marker) {
                logger::info("Depart {:08X}: no zone marker — park after UI", id);
                started.push_back(MakeJob(id, nullptr, false, true, false, actor));
                continue;
            }
            logger::info("Depart {:08X}: queue walk toward zone", id);
            started.push_back(MakeJob(id, marker, true, false, false, actor));
        }
        if (!started.empty()) {
            std::lock_guard lock(g_mx);
            g_jobs.insert(g_jobs.end(), started.begin(), started.end());
            logger::info("Depart queued {} walker(s)", started.size());
        }
    }

    void TickDepart() {
        if (!GameReadyForPath()) {
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        std::vector<DepartJob> done;
        {
            std::lock_guard lock(g_mx);
            for (auto& job : g_jobs) {
                if (!job.skipWalk) {
                    StartOrReassert(job, now);
                }
            }

            for (auto it = g_jobs.begin(); it != g_jobs.end();) {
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
            if (auto* actor = RE::TESForm::LookupByID<RE::Actor>(actorId)) {
                RestoreLinkedRef(removed, actor);
            }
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
