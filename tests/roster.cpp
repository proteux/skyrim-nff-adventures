// Rebuilding the follower list without readers seeing it half done. Run from main.cpp.
#include "game/RosterPasses.h"

#include <cstdio>

using nffa::game::RosterPasses;

namespace {
    int failures = 0;

#define CHECK(...) \
    do { \
        if (!(__VA_ARGS__)) { \
            ++failures; \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
        } \
    } while (0)

    using Ids = std::vector<std::uint32_t>;
}

int RunRosterTests() {
    {
        // In order, each follower once, and a pass finishes once.
        RosterPasses passes(100);
        const auto a = passes.Begin();
        passes.Add(a, 1);
        passes.Add(a, 2);
        passes.Add(a, 1);
        CHECK(passes.Commit(a) == Ids{ 1, 2 });
        CHECK(!passes.Commit(a));
        // Everyone left: an empty list is a real answer.
        CHECK(passes.Commit(passes.Begin()) == Ids{});
    }
    {
        // Overlapping passes don't mix, and both give a full list.
        RosterPasses passes(100);
        const auto a = passes.Begin();
        passes.Add(a, 1);
        const auto b = passes.Begin();
        passes.Add(b, 1);
        passes.Add(a, 2);
        CHECK(passes.Commit(a) == Ids{ 1, 2 });
        passes.Add(b, 2);
        passes.Add(b, 3);
        CHECK(passes.Commit(b) == Ids{ 1, 2, 3 });
    }
    {
        // An older pass can't replace a newer list.
        RosterPasses passes(100);
        const auto a = passes.Begin();
        const auto b = passes.Begin();
        CHECK(passes.Commit(b).has_value());
        passes.Add(a, 9);
        CHECK(!passes.Commit(a));
    }
    {
        // A script saved halfway in another session has an id we never gave out.
        RosterPasses passes(100);
        passes.Add(7, 1);
        CHECK(!passes.Commit(7));
        // Passes that never finish don't block new ones.
        for (int i = 0; i < 20; ++i) {
            passes.Begin();
        }
        const auto last = passes.Begin();
        passes.Add(last, 5);
        CHECK(passes.Commit(last) == Ids{ 5 });
    }
    return failures;
}
