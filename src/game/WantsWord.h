#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <vector>

namespace nffa::game {
    // Grant/remove nffa_WantsWordFac from actors based on pendingTalks. Sera too: she goes on missions like anyone else.
    void SyncWantsWordFaction(const mutation::Ledger& ledger);

    void SetWantsWord(RE::Actor* actor, bool on);
}
