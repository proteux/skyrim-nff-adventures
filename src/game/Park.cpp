#include "game/Park.h"

#include "Debug.h"

namespace nffa::game {
    namespace {
        RE::TESObjectCELL* g_hold = nullptr;
        std::mutex g_parkMx;
        std::unordered_set<std::uint32_t> g_parked;
    }

    void SetHoldingCellForm(RE::TESObjectCELL* cell) { g_hold = cell; }

    RE::TESObjectCELL* HoldingCell() { return g_hold; }

    bool ParkActor(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        actor->GetActorRuntimeData().boolBits.reset(RE::Actor::BOOL_BITS::kPlayerTeammate);
        // Holding cell MoveTo needs a marker ref; Disable is the reliable MVP park.
        actor->Disable();
        {
            std::lock_guard lock(g_parkMx);
            g_parked.insert(actor->GetFormID());
        }
        NFFA_DEBUG("Parked {:08X}", actor->GetFormID());
        return true;
    }

    bool ReturnActorToNffHome(RE::Actor* actor) {
        if (!actor) {
            return false;
        }
        if (actor->IsDisabled()) {
            actor->Enable(false);
        }
        {
            std::lock_guard lock(g_parkMx);
            g_parked.erase(actor->GetFormID());
        }
        // Soft: re-enable and let NFF home / sandbox packages reclaim them.
        actor->EvaluatePackage(false, false);
        NFFA_DEBUG("Returned {:08X} toward NFF home packages", actor->GetFormID());
        return true;
    }

    bool IsParked(std::uint32_t formId) {
        std::lock_guard lock(g_parkMx);
        return g_parked.contains(formId);
    }
}
