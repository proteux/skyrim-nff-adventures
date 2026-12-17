#pragma once

namespace nffa::game {
    // The engine strips NPCs to their default outfit whenever their body is built (walking in on them,
    // teleporting them) and around sleep. Only player teammates get their inventory armor back, so
    // followers came home from missions undressed. This makes dismissed NFF followers keep what they
    // have on instead, and dresses them from their inventory if that is nothing. Followers with an NFF
    // outfit set are left alone: NFF dresses them through the default outfit. Call once from
    // SKSEPluginLoad, after SKSE::Init with a trampoline.
    void InstallKeepGear();
    inline constexpr std::size_t kKeepGearTrampoline = 256;
}
