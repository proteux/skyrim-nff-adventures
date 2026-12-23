#pragma once

#include <array>

namespace nffa::portrait {
    // Debug builds, log only: is the clone's animation graph driving the body on screen? A clone stuck in
    // T-pose still accepts every event, so the pose log alone can't tell. doc/TESTING.md says how to read it.
    class AnimProbe {
    public:
        void Mark(RE::Actor* actor);                      // remember the current bone angles
        void Report(RE::Actor* actor, const char* when);  // log the graph, and how far bones turned since Mark

    private:
        static constexpr std::size_t kBones = 8;
        std::array<RE::NiMatrix3, kBones> marked_{};
        std::array<const void*, kBones> nodes_{};
    };
}
