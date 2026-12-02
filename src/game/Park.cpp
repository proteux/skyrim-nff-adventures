#include "game/Park.h"

#include "Debug.h"
#include "game/Nff.h"
#include "mission/TravelMath.h"

namespace nffa::game {
    namespace {
        RE::TESObjectREFR* g_holdMarker = nullptr;
        std::mutex g_parkMx;
        std::unordered_set<std::uint32_t> g_parked;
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

    bool ReturnActorToNffHome(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        if (actor->IsDisabled()) {
            actor->Enable(false);
        }
        actor->EnableAI(true);
        RE::TESObjectREFR* home = NffHomeAnchor(actor);
        if (home) {
            actor->MoveTo(home);
        } else {
            logger::warn("No NFF home/outfit chest for {:08X} — package eval only", actor->GetFormID());
        }
        UnmarkParked(actor);
        actor->EvaluatePackage(false, false);
        NFFA_DEBUG("Returned {:08X} to NFF home", actor->GetFormID());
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
}
