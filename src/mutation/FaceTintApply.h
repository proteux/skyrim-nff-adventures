#pragma once

#include "mutation/State.h"

#include <functional>
#include <string>

namespace nffa::mutation {
    // A head the game rebuilds gets its tint painted again from the NPC's makeup layers and the masks installed
    // now, not the ones its author used: a contour made with a makeup mod comes out as the war paint in that slot.
    // Puts the face's own FaceGen tint texture back. Does nothing when it's already there or doesn't exist.
    void RestoreBakedFaceTint(RE::Actor* actor);

    // Every tick, because the game repaints the face each time it loads. Only heads we had rebuilt.
    void TickFaceTints(const Ledger& ledger, const std::function<RE::Actor*(const std::string&)>& actorOf);
}
