#pragma once

namespace nffa::game {
    void SetHoldingCellForm(RE::TESObjectCELL* cell);
    RE::TESObjectCELL* HoldingCell();
    bool ParkActor(RE::Actor* actor);
    bool ReturnActorToNffHome(RE::Actor* actor);
    bool IsParked(std::uint32_t formId);
}
