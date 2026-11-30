#pragma once

#include <cstdint>

namespace nffa::game {
    // Keep nffa_BoardTalkFac on the current guild master only (open-board / haul dialog).
    void SyncBoardTalkToGuildMaster(std::uint32_t guildMasterId, std::uint32_t starterNpcId = 0);
}
