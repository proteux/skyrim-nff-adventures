#include "model/Slots.h"

namespace nffa::model {
    namespace {
        const std::vector<SlotInfo> kAllSlots = {
            { 30, 1u << 0, "Head" },
            { 31, 1u << 1, "Hair" },
            { 32, 1u << 2, "Body" },
            { 33, 1u << 3, "Hands" },
            { 34, 1u << 4, "Forearms" },
            { 35, 1u << 5, "Amulet" },
            { 36, 1u << 6, "Ring" },
            { 37, 1u << 7, "Feet" },
            { 38, 1u << 8, "Calves" },
            { 39, 1u << 9, "Shield" },
            { 40, 1u << 10, "Tail" },
            { 41, 1u << 11, "Long hair" },
            { 42, 1u << 12, "Circlet" },
            { 43, 1u << 13, "Ears" },
            { 44, 1u << 14, "Mouth" },
            { 45, 1u << 15, "Neck" },
            { 46, 1u << 16, "Chest" },
            { 47, 1u << 17, "Back" },
            { 48, 1u << 18, "Misc 1" },
            { 49, 1u << 19, "Pelvis" },
            { 50, 1u << 20, "Decapitated head" },
            { 51, 1u << 21, "Decapitate" },
            { 52, 1u << 22, "Pelvis 2" },
            { 53, 1u << 23, "Right leg" },
            { 54, 1u << 24, "Left leg" },
            { 55, 1u << 25, "Face jewelry" },
            { 56, 1u << 26, "Chest 2" },
            { 57, 1u << 27, "Shoulder" },
            { 58, 1u << 28, "Left arm" },
            { 59, 1u << 29, "Right arm" },
            { 60, 1u << 30, "Misc 2" },
            { 61, 1u << 31, "FX" },
        };
    }

    const std::vector<SlotInfo>& AllSlots() { return kAllSlots; }

    std::string SlotNames(std::uint32_t mask) {
        std::string out;
        for (const auto& s : kAllSlots) {
            if ((mask & s.bit) == 0) {
                continue;
            }
            if (!out.empty()) {
                out += ", ";
            }
            out += s.name;
        }
        return out;
    }

    int SlotOrder(std::uint32_t mask) {
        const auto has = [mask](std::uint32_t ckIndex) { return (mask & (1u << (ckIndex - 30))) != 0; };
        if (mask == 0) {
            return 0;
        }
        if (has(39)) {
            return 1;
        }
        if (has(32)) {
            return 3;  // before head: robes can cover both
        }
        if (has(30) || has(31) || has(41) || has(42)) {
            return 2;
        }
        if (has(33) || has(34)) {
            return 4;
        }
        if (has(37) || has(38)) {
            return 5;
        }
        if (has(35)) {
            return 6;
        }
        if (has(36)) {
            return 7;
        }
        for (const auto& s : kAllSlots) {
            if ((mask & s.bit) != 0) {
                return static_cast<int>(s.ckIndex);
            }
        }
        return 0;
    }
}
