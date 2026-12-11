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
        constexpr float kProgressEps = 48.0f;
        constexpr auto kWalkTimeout = std::chrono::seconds(18);
        constexpr auto kDoorTimeout = std::chrono::seconds(30);
        constexpr auto kMinWalkBeforeArrive = std::chrono::seconds(3);
        constexpr auto kStuckCheckEvery = std::chrono::seconds(3);

        // Skyrim.esm XMarkerHeading
        constexpr RE::FormID kXMarkerHeading = 0x34;

        RE::TESPackage* g_departTravel = nullptr;

        struct DepartJob {
            std::uint32_t actorId = 0;
            RE::ObjectRefHandle dest;
            bool ownsDest = false;
            bool skipWalk = false;
            bool pathStarted = false;
            bool doorWalk = false;
            bool usedPathTo = false;
            float startX = 0.0f;
            float startY = 0.0f;
            float startDist = 0.0f;
            float lastDist = 0.0f;
            std::chrono::steady_clock::time_point deadline{};
            std::chrono::steady_clock::time_point earliestArrive{};
            std::chrono::steady_clock::time_point nextStuckCheck{};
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

        float DistToDest(RE::Actor* actor, RE::TESObjectREFR* dest) {
            if (!actor || !dest) {
                return 0.0f;
            }
            const auto a = actor->GetPosition();
            const auto m = dest->GetPosition();
            return Dist2D(a.x, a.y, m.x, m.y);
        }

        void CallPathTo(RE::Actor* actor, RE::TESObjectREFR* dest) {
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
            actor->EnableAI(true);
            auto* args = RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(dest), float{ 1.0f });
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback;
            if (!vm->DispatchMethodCall(handle, "Actor", "PathToReference", args, callback)) {
                logger::warn("Depart: PathToReference failed for {:08X}", actor->GetFormID());
            }
        }

        // Per-actor created Travel package aimed at the marker (NearReference). Avoids sharing one
        // ESP pack / linked-ref, and avoids Papyrus PathTo VM congestion for the first attempt.
        bool ApplyCreatedTravel(RE::Actor* actor, RE::TESObjectREFR* dest) {
            if (!actor || !dest) {
                return false;
            }
            auto* pack = RE::TESPackage::CreatePackage(RE::PACKAGE_TYPE::kTravel);
            if (!pack) {
                return false;
            }
            pack->SetPackType(RE::PACKAGE_TYPE::kTravel);

            using GF = RE::PACKAGE_DATA::GeneralFlag;
            pack->packData.packFlags.set(GF::kMustComplete);
            pack->packData.packFlags.set(GF::kPreferredSpeed);
            pack->packData.packFlags.set(GF::kContinueIfPCNear);
            pack->packData.packType = RE::PACKAGE_TYPE::kTravel;
            pack->packData.maxSpeed = RE::PACKAGE_DATA::PreferredSpeed::kWalk;

            if (pack->packLoc) {
                pack->packLoc->locType = RE::PackageLocation::Type::kNearReference;
                pack->packLoc->rad = 160;
                pack->packLoc->data.object = dest;
            } else {
                logger::warn("Depart: CreatePackage missing packLoc for {:08X}", actor->GetFormID());
            }

            actor->EnableAI(true);
            // temp + created — same shape PathTo uses under the hood.
            actor->PutCreatedPackage(pack, true, true, false);
            actor->EvaluatePackage(true, false);
            return true;
        }

        // ESP Travel pack via linked ref (plan path). Kept as secondary try.
        bool ApplyEspTravel(RE::Actor* actor, RE::TESObjectREFR* dest) {
            if (!actor || !dest || !g_departTravel) {
                return false;
            }
            auto* process = actor->GetActorRuntimeData().currentProcess;
            if (!process) {
                return false;
            }
            actor->extraList.SetLinkedRef(dest, nullptr);
            actor->EnableAI(true);
            process->SetRunOncePackage(g_departTravel, actor);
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
                // Clear any linked ref we may have set for the ESP pack path.
                actor->extraList.SetLinkedRef(nullptr, nullptr);
                logger::info("Depart park {:08X}", job.actorId);
                ParkActor(actor);
            }
            CleanupDest(job);
        }

        bool NearDest(RE::Actor* actor, RE::TESObjectREFR* dest) {
            return DistToDest(actor, dest) <= kArriveUnits;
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
                    job.lastDist = job.startDist;
                }
            }
            const auto now = std::chrono::steady_clock::now();
            job.deadline = now + (doorWalk ? kDoorTimeout : kWalkTimeout);
            job.earliestArrive = now + kMinWalkBeforeArrive;
            job.nextStuckCheck = now;
            return job;
        }

        void StartOrNudge(DepartJob& job, std::chrono::steady_clock::time_point now) {
            if (job.skipWalk || now < job.nextStuckCheck) {
                return;
            }
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(job.actorId);
            auto dest = job.dest.get();
            if (!actor || !actor->Is3DLoaded() || !dest || !CanDepartWalk(actor)) {
                return;
            }

            const float dist = DistToDest(actor, dest.get());

            if (!job.pathStarted) {
                // Prefer a per-actor created Travel package (NearReference to marker).
                bool ok = ApplyCreatedTravel(actor, dest.get());
                if (!ok && g_departTravel) {
                    ok = ApplyEspTravel(actor, dest.get());
                }
                if (!ok) {
                    CallPathTo(actor, dest.get());
                    job.usedPathTo = true;
                    ok = true;
                }
                if (!ok) {
                    return;
                }
                job.pathStarted = true;
                const auto p = actor->GetPosition();
                job.startX = p.x;
                job.startY = p.y;
                job.startDist = dist;
                job.lastDist = dist;
                job.earliestArrive = now + kMinWalkBeforeArrive;
                job.deadline = now + (job.doorWalk ? kDoorTimeout : kWalkTimeout);
                logger::info("Depart start {:08X} -> {:08X} dist={:.0f} pathTo={}", job.actorId,
                    dest->GetFormID(), dist, job.usedPathTo);
                job.nextStuckCheck = now + kStuckCheckEvery;
                return;
            }

            // Already walking: only intervene if stuck (no progress toward dest).
            const bool progressing = dist + kProgressEps < job.lastDist;
            job.lastDist = dist;
            if (progressing) {
                job.nextStuckCheck = now + kStuckCheckEvery;
                return;
            }

            logger::info("Depart stuck {:08X} dist={:.0f} — nudge", job.actorId, dist);
            if (!job.usedPathTo) {
                // Created/ESP package failed to move them — PathTo is the known working nudge.
                CallPathTo(actor, dest.get());
                job.usedPathTo = true;
            } else {
                CallPathTo(actor, dest.get());
            }
            job.nextStuckCheck = now + kStuckCheckEvery;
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
        std::vector<DepartJob> started;
        for (auto id : memberIds) {
            auto* actor = ActorByFormId(id);
            if (!actor) {
                logger::warn("Depart: missing actor {:08X}", id);
                continue;
            }
            actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);

            if (!CanDepartWalk(actor)) {
                logger::info("Depart {:08X}: not near player — park after UI", id);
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
                    StartOrNudge(job, now);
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
                actor->extraList.SetLinkedRef(nullptr, nullptr);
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
