#pragma once

namespace nffa::portrait {
    // Soft-dep on Faster HDT-SMP. DynamicHDT ResetPhysics; falls back to console
    // "smp reset". full=true rebuilds meshes (wipes pose); full=false soft-rebinds
    // hair/cloth to the current posed skeleton. No-op when hdtSMP64 is absent.
    void RebindPhysics(RE::Actor* actor, bool full = false);
}
