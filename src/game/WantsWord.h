#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <vector>

namespace nffa::game {
    // Grant/remove nffa_WantsWordFac from actors based on pendingTalks. Never touches Sera.
    void SyncWantsWordFaction(const mutation::Ledger& ledger, std::uint32_t seraId);

    void SetWantsWord(RE::Actor* actor, bool on);
}
