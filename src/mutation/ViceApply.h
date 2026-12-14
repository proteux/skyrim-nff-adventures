#pragma once

#include "mutation/State.h"

#include <cstdint>
#include <functional>
#include <string>

namespace RE {
    class Actor;
}

namespace nffa::mutation {
    // Engine::Tick (1s): drunk walk, withdrawal/high abilities, sweat (WetFunction) and the bedtime
    // package. Works from what the actor currently has, so it also undoes itself after a strip or load.
    void TickVices(Ledger& ledger, const std::function<RE::Actor*(const std::string& key)>& resolve,
        const std::function<bool(std::uint32_t formId)>& onMission);

    // Forget per-session timers (form ids may mean someone else in the loaded save).
    void ResetViceRuntime();
}
