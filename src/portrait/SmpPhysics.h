#pragma once

namespace nffa::portrait {
    // Soft-dep on Faster HDT-SMP (DynamicHDT). Rebinds physics to the actor's current
    // skeleton so hair/cloth don't stay clipped through the body while freezeTime
    // suspends normal SMP stepping. No-op when hdtSMP64 / DynamicHDT is absent.
    void SoftRebindPhysics(RE::Actor* actor);
}
