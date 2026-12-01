#pragma once

namespace nffa::portrait {
    // Soft-dep on Faster HDT-SMP. Full physics rebuild for one actor (DynamicHDT
    // ResetPhysics full=true), falling back to console "smp reset". Used while
    // freezeTime suspends normal SMP stepping so hair/cloth rebind to the posed
    // skeleton. No-op when hdtSMP64 is absent.
    void RebindPhysics(RE::Actor* actor);
}
