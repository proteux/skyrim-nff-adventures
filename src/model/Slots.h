#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nffa::model {
    // Creation Kit biped indices 30–61.
    inline constexpr std::uint32_t kRingSlot = 36;
    inline constexpr std::uint32_t kRingBit = 1u << (kRingSlot - 30);

    struct SlotInfo {
        std::uint32_t ckIndex = 0;  // 30–61
        std::uint32_t bit = 0;      // 1u << (ckIndex - 30)
        const char* name = "";
    };

    const std::vector<SlotInfo>& AllSlots();

    // Display label for every slot in the mask, e.g. "Body, Forearms". Empty for 0.
    std::string SlotNames(std::uint32_t mask);
}
