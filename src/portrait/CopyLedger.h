#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace nffa::portrait {
    // A booth copy that was made: its reference (FF......) and the NPC it was made from.
    struct CopyRecord {
        std::uint32_t ref = 0;
        std::uint32_t base = 0;
        bool operator==(const CopyRecord&) const = default;
    };

    // Every booth copy made in this playthrough, kept in the save. A deleted copy can still be written to the
    // save and come back, and then this is the only way to know it. Nothing says when one is gone for good
    // (one in a cell that isn't loaded can't be looked up either), so old records only fall off the end.
    class CopyLedger {
    public:
        static constexpr std::size_t kMax = 1024;

        void Add(std::uint32_t ref, std::uint32_t base);  // the newest owner of a reused ref wins
        void Drop(std::uint32_t ref);
        void Clear() { records_.clear(); }
        [[nodiscard]] bool Has(std::uint32_t ref, std::uint32_t base) const;
        [[nodiscard]] const std::vector<CopyRecord>& Records() const { return records_; }

        // Cosave form: ref, base, ref, base...
        [[nodiscard]] std::vector<std::uint32_t> ToWords() const;
        void FromWords(std::span<const std::uint32_t> words);

    private:
        std::vector<CopyRecord> records_;  // oldest first
    };

    struct CopyFacts {
        bool runtimeMade = false;    // FF......
        bool deleted = false;
        bool disabled = false;
        bool inBooth = false;        // the copy being photographed now
        bool teammate = false;
        bool onRoster = false;       // this very reference is a follower
        bool recorded = false;       // in the ledger, made from the same NPC
        bool sharesFollower = false; // same NPC as a placed follower on the roster
        bool commanded = false;      // summoned or raised
        bool inQuest = false;        // held by a quest alias
    };

    // Recorded copies: safe to remove without asking.
    [[nodiscard]] bool IsRecordedLeftover(const CopyFacts& facts);
    // Also the ones from before copies were recorded, judged by what they look like. Other mods can place
    // a second one of a follower too, so the player is asked first.
    [[nodiscard]] bool IsLikelyLeftover(const CopyFacts& facts);
}
