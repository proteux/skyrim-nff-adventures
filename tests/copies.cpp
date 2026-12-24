// Leftover photo booth copies: the record kept in the save, and what may be removed. Run from main.cpp.
#include "portrait/CopyLedger.h"

#include <cstdio>

using namespace nffa::portrait;

namespace {
    int failures = 0;

#define CHECK(...) \
    do { \
        if (!(__VA_ARGS__)) { \
            ++failures; \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
        } \
    } while (0)
}

int RunCopyTests() {
    {
        CopyLedger ledger;
        ledger.Add(0, 5);
        ledger.Add(0xFF000001, 0);
        CHECK(ledger.Records().empty());
        ledger.Add(0xFF000001, 5);
        ledger.Add(0xFF000002, 6);
        CHECK(ledger.Has(0xFF000001, 5));
        CHECK(!ledger.Has(0xFF000001, 6));  // the ID went to someone else
        ledger.Add(0xFF000001, 7);
        CHECK(ledger.Records().size() == 2);
        CHECK(ledger.Has(0xFF000001, 7) && !ledger.Has(0xFF000001, 5));

        CopyLedger loaded;
        loaded.Add(0xFF000009, 9);
        loaded.FromWords(ledger.ToWords());
        CHECK(loaded.Records() == ledger.Records());
        const std::uint32_t odd[]{ 0xFF000003, 3, 0xFF000004 };
        loaded.FromWords(odd);
        CHECK(loaded.Records().size() == 1 && loaded.Has(0xFF000003, 3));
        loaded.Drop(0xFF000003);
        CHECK(loaded.Records().empty());

        for (std::uint32_t i = 1; i <= CopyLedger::kMax + 1; ++i) {
            loaded.Add(0xFF000000 + i, 1);
        }
        CHECK(loaded.Records().size() == CopyLedger::kMax);
        CHECK(!loaded.Has(0xFF000001, 1) && loaded.Has(0xFF000002, 1));
    }
    {
        const CopyFacts recorded{ .runtimeMade = true, .recorded = true };
        CHECK(IsRecordedLeftover(recorded) && IsLikelyLeftover(recorded));
        const CopyFacts older{ .runtimeMade = true, .sharesFollower = true };
        CHECK(!IsRecordedLeftover(older) && IsLikelyLeftover(older));
        CHECK(!IsLikelyLeftover({ .runtimeMade = true }));

        // Never, whatever the record says.
        for (const auto field : { &CopyFacts::deleted, &CopyFacts::inBooth, &CopyFacts::teammate, &CopyFacts::onRoster }) {
            auto r = recorded;
            r.*field = true;
            CHECK(!IsRecordedLeftover(r) && !IsLikelyLeftover(r));
            auto o = older;
            o.*field = true;
            CHECK(!IsLikelyLeftover(o));
        }
        CHECK(!IsRecordedLeftover({ .recorded = true }));  // a placed actor
        // Unrecorded: anything that says another mod is using it.
        for (const auto field : { &CopyFacts::disabled, &CopyFacts::commanded, &CopyFacts::inQuest }) {
            auto o = older;
            o.*field = true;
            CHECK(!IsLikelyLeftover(o));
            auto r = recorded;
            r.*field = true;
            CHECK(IsRecordedLeftover(r));
        }
    }
    return failures;
}
