#pragma once

#include <cstdint>

namespace nffa::game {
    // Keep nffa_BoardTalkFac on Sera only (open-board / haul dialog).
    void SyncBoardTalkToSera(std::uint32_t seraId);
}
