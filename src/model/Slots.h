#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nffa::model {
    struct SlotInfo {
        std::uint32_t ckIndex = 0;  // 30–61
        std::uint32_t bit = 0;      // 1u << (ckIndex - 30)
        const char* name = "";
    };

    const std::vector<SlotInfo>& AllSlots();

    // Display label for every slot in the mask, e.g. "Body, Forearms". Empty for 0.
    std::string SlotNames(std::uint32_t mask);

    // Where a piece goes in a list sorted by slot, lowest first: weapons (mask 0), shield, head, body, hands,
    // feet, amulet, ring, then the rest by slot number. A piece on several slots goes by its main one, so a
    // hooded robe is body.
    int SlotOrder(std::uint32_t mask);
}
