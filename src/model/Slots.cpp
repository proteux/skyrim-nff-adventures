#include "model/Slots.h"

namespace nffa::model {
    namespace {
        // Names / managed flags match Outfit Cannon (EquipMap / StripManaged scope).
        const std::vector<SlotInfo> kAllSlots = {
            { 30, 1u << 0, "Head", true },
            { 31, 1u << 1, "Hair", true },
            { 32, 1u << 2, "Body", true },
            { 33, 1u << 3, "Hands", true },
            { 34, 1u << 4, "Forearms", true },
            { 35, 1u << 5, "Amulet", true },
            { 36, 1u << 6, "Ring", true },
            { 37, 1u << 7, "Feet", true },
            { 38, 1u << 8, "Calves", true },
            { 39, 1u << 9, "Shield", true },
            { 40, 1u << 10, "Tail", true },
            { 41, 1u << 11, "LongHair", true },
            { 42, 1u << 12, "Circlet", true },
            { 43, 1u << 13, "Ears", true },
            { 44, 1u << 14, "Mouth", false },
            { 45, 1u << 15, "Neck", false },
            { 46, 1u << 16, "Chest", false },
            { 47, 1u << 17, "Back", false },
            { 48, 1u << 18, "Misc1", true },
            { 49, 1u << 19, "Pelvis", true },
            { 50, 1u << 20, "DecapHead", false },
            { 51, 1u << 21, "Decapitate", false },
            { 52, 1u << 22, "Pelvis2", true },
            { 53, 1u << 23, "LegRight", false },
            { 54, 1u << 24, "LegLeft", false },
            { 55, 1u << 25, "FaceJewelry", false },
            { 56, 1u << 26, "Chest2", true },
            { 57, 1u << 27, "Shoulder", false },
            { 58, 1u << 28, "ArmLeft", false },
            { 59, 1u << 29, "ArmRight", true },
            { 60, 1u << 30, "Misc2", false },
            { 61, 1u << 31, "FX01", false },
        };

        std::vector<SlotInfo> kManaged;
        bool kManagedInit = false;
        std::uint32_t kManagedMask = 0;
        bool kMaskInit = false;

        const std::vector<SlotInfo>& ManagedCached() {
            if (!kManagedInit) {
                for (const auto& s : kAllSlots) {
                    if (s.managed) {
                        kManaged.push_back(s);
                    }
                }
                kManagedInit = true;
            }
            return kManaged;
        }
    }

    const std::vector<SlotInfo>& AllSlots() { return kAllSlots; }

    const std::vector<SlotInfo>& ManagedSlots() { return ManagedCached(); }

    std::uint32_t ManagedMask() {
        if (!kMaskInit) {
            for (const auto& s : ManagedCached()) {
                kManagedMask |= s.bit;
            }
            kMaskInit = true;
        }
        return kManagedMask;
    }

    bool MaskTouchesManaged(std::uint32_t mask) {
        return (mask & ManagedMask()) != 0;
    }
}
