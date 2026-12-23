#pragma once

#include "mutation/Who.h"

namespace RE {
    class Actor;
}

namespace nffa::mutation {
    // What "who" may ask about this actor. Reads the actor when asked, so use it at once and don't keep it.
    FollowerFacts FactsOf(RE::Actor* actor, const FollowerState& state);
    bool HasActiveEffect(RE::Actor* actor, const model::FormRef& effect);
}
