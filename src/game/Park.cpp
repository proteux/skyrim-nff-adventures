#include "game/Park.h"

#include "Debug.h"
#include "game/Nff.h"
#include "game/TutorialNotify.h"
#include "mission/TravelMath.h"

#include <cmath>
#include <memory>
#include <numbers>

namespace nffa::game {
    namespace {
        RE::TESObjectREFR* g_holdMarker = nullptr;
        std::mutex g_parkMx;
        std::unordered_set<std::uint32_t> g_parked;

        // Small nudge so a party doesn't stack; navmesh snap fixes walls/terrain.
        constexpr float kReturnPlopInterior = 128.0f;
        constexpr float kReturnPlopExterior = 256.0f;

        void ForceFadeVisible(RE::Actor* actor) {
            if (!actor) {
                return;
            }
            actor->SetAlpha(1.0f);
            if (auto* process = actor->GetActorRuntimeData().currentProcess; process && process->high) {
                process->high->fadeState = RE::HighProcessData::FADE_STATE::kNormal;
                process->high->fadeAlpha = 1.0f;
            }
        }

        // Disable→MoveTo→Enable often leaves high-process fade/3D stale (marker present, body gone).
        // Same Load3D + fade reset the portrait booth uses after cloning.
        bool EnsureVisible3D(RE::Actor* actor) {
            if (!actor) {
                return false;
            }
            auto* cell = actor->GetParentCell();
            if (!cell || !cell->IsAttached()) {
                return false;
            }
            actor->MoveToHigh();
            if (!actor->Is3DLoaded() || !actor->Get3D(false)) {
                actor->Load3D(false);
            }
            ForceFadeVisible(actor);
            if (actor->Is3DLoaded()) {
                actor->Update3DModel();
                ForceFadeVisible(actor);
                actor->Update3DPosition(true);
            }
            return actor->Is3DLoaded() && actor->Get3D(false) != nullptr;
        }

        void ApplyPlopNearPlayer(RE::Actor* actor, RE::Actor* player) {
            if (!actor || !player) {
                return;
            }
            const auto p = player->GetPosition();
            const float dist = player->GetWorldspace() ? kReturnPlopExterior : kReturnPlopInterior;
            const float ang = static_cast<float>(actor->GetFormID() % 12) * (std::numbers::pi_v<float> / 6.0f);
            actor->SetPosition(
                RE::NiPoint3{ p.x + std::cos(ang) * dist, p.y + std::sin(ang) * dist, p.z }, true);
            actor->MoveToNearestNavmesh(0.0f);
            EnsureVisible3D(actor);
        }

        bool StillStranded(RE::Actor* actor) {
            return actor && (actor->IsDisabled() || IsInHoldingCell(actor));
        }

        void FinishRelocate(std::uint32_t id, bool plopNearPlayer) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor) {
                return;
            }
            actor->Enable(false);
            actor->EnableAI(true);
            EnsureVisible3D(actor);

            auto* player = RE::PlayerCharacter::GetSingleton();
            if (plopNearPlayer && player) {
                ApplyPlopNearPlayer(actor, player);
            }

            // MoveTo from the hold can fail silently when there was no usable dest — pull to player.
            if (StillStranded(actor) && player) {
                logger::warn("Return {:08X} still in hold/disabled — falling back to player", id);
                if (!actor->IsDisabled()) {
                    actor->Disable();
                }
                actor->EnableAI(true);
                actor->MoveTo(player);
                actor->Enable(false);
                EnsureVisible3D(actor);
                ApplyPlopNearPlayer(actor, player);
            }

            if (StillStranded(actor)) {
                logger::warn("Return {:08X} still stranded after player fallback", id);
            }
            UnmarkParked(actor);
            actor->EvaluatePackage(false, false);

            // One more frame: Enable can leave fade/3D unfinished until the next process tick.
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([id] {
                    if (auto* a = RE::TESForm::LookupByID<RE::Actor>(id)) {
                        if (!EnsureVisible3D(a)) {
                            logger::warn("Return {:08X} still has no 3D after retry", id);
                            a->DoReset3D(false);
                            EnsureVisible3D(a);
                        }
                    }
                });
            }
            NFFA_DEBUG("Return settled {:08X} plop={} visible3d={}", id, plopNearPlayer,
                actor->Is3DLoaded() && actor->Get3D(false) != nullptr);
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
        actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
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
        }
        NFFA_DEBUG("Parked {:08X}", actor->GetFormID());
        return true;
    }

    RE::TESObjectREFR* NffHomeAnchor(RE::Actor* actor) {
        if (!actor) {
            return nullptr;
        }
        if (auto* home = HomeChest(actor)) {
            return home;
        }
        return NormalOutfitChest(actor);
    }

    bool PlayerNearNffHome(RE::Actor* actor) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* home = NffHomeAnchor(actor);
        if (!player || !home) {
            return false;
        }

        auto* homeWs = home->GetWorldspace();
        auto* playerWs = player->GetWorldspace();
        auto* homeCell = home->GetParentCell();
        auto* playerCell = player->GetParentCell();

        // Interior home: player must share that cell.
        if (homeCell && !homeWs) {
            return playerCell && playerCell->GetFormID() == homeCell->GetFormID();
        }

        // Exterior home: same worldspace within a short city-block radius.
        constexpr float kNearHomeUnits = 4096.0f;
        if (homeWs && playerWs && homeWs == playerWs) {
            const auto h = home->GetPosition();
            const auto p = player->GetPosition();
            return mission::Distance2D(h.x, h.y, p.x, p.y) <= kNearHomeUnits;
        }
        return false;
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
        // Same frame: detach + MoveTo. Enable/promote/plop next task — same-frame
        // Disable/Enable is the Papyrus anti-pattern and often leaves 3D stale.
        if (!actor->IsDisabled()) {
            actor->Disable();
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
            logger::warn("No NFF home/outfit chest for {:08X} — returning near player", actor->GetFormID());
            RelocateActor(actor, player, true);
        } else {
            if (actor->IsDisabled()) {
                actor->Enable(false);
            }
            actor->EnableAI(true);
            UnmarkParked(actor);
            actor->EvaluatePackage(false, false);
            logger::warn("No NFF home and no player for {:08X} — package eval only", actor->GetFormID());
        }
        // UnmarkParked / EvaluatePackage run in FinishRelocate when RelocateActor ran.
        return true;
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
                const bool stranded = actor->IsDisabled() || IsInHoldingCell(actor) || IsParked(id);
                if (stranded) {
                    logger::info("Unstick: relocate {:08X} near player", id);
                    RelocateActor(actor, player, true);
                } else {
                    // Light path for invisible-in-place — avoid Disable/MoveTo storms.
                    logger::info("Unstick: force 3D on {:08X}", id);
                    actor->EnableAI(true);
                    if (!EnsureVisible3D(actor)) {
                        actor->DoReset3D(false);
                        if (!EnsureVisible3D(actor)) {
                            logger::info("Unstick: light path failed for {:08X} — relocate", id);
                            RelocateActor(actor, player, true);
                        }
                    }
                }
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
        // Don't Disable/MoveTo everyone in one Magelight tick — that hung the game.
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([job] { PumpUnstick(job); });
        } else {
            PumpUnstick(job);
        }
        return job->ids.size();
    }
}
