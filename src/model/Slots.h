#pragma once

#include <cstdint>
#include <vector>

namespace nffa::model {
    // Creation Kit biped indices 30–61. Managed flags match Outfit Cannon.
    inline constexpr std::uint32_t kRingSlot = 36;
    inline constexpr std::uint32_t kRingBit = 1u << (kRingSlot - 30);

    struct SlotInfo {
        std::uint32_t ckIndex = 0;  // 30–61
        std::uint32_t bit = 0;      // 1u << (ckIndex - 30)
        const char* name = "";
        bool managed = false;
    };

    const std::vector<SlotInfo>& AllSlots();
    const std::vector<SlotInfo>& ManagedSlots();
    std::uint32_t ManagedMask();
    bool MaskTouchesManaged(std::uint32_t mask);
}
