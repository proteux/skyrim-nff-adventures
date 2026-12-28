#pragma once

#include <cstdint>
#include <vector>

namespace nffa::game {
    // Engine::Tick, with everyone who should look happy now. Puts the smile back when a load or a rebuilt head
    // dropped it, and gives everyone else their own face back.
    void SyncHappyFaces(const std::vector<std::uint32_t>& actorIds);
}
