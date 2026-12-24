#include "portrait/CopyLedger.h"

#include <algorithm>

namespace nffa::portrait {
    void CopyLedger::Add(std::uint32_t ref, std::uint32_t base) {
        if (ref == 0 || base == 0) {
            return;
        }
        Drop(ref);
        if (records_.size() >= kMax) {
            records_.erase(records_.begin());
        }
        records_.push_back({ ref, base });
    }

    void CopyLedger::Drop(std::uint32_t ref) {
        std::erase_if(records_, [ref](const CopyRecord& r) { return r.ref == ref; });
    }

    bool CopyLedger::Has(std::uint32_t ref, std::uint32_t base) const {
        return std::ranges::find(records_, CopyRecord{ ref, base }) != records_.end();
    }

    std::vector<std::uint32_t> CopyLedger::ToWords() const {
        std::vector<std::uint32_t> words;
        words.reserve(records_.size() * 2);
        for (const auto& r : records_) {
            words.push_back(r.ref);
            words.push_back(r.base);
        }
        return words;
    }

    void CopyLedger::FromWords(std::span<const std::uint32_t> words) {
        records_.clear();
        for (std::size_t i = 0; i + 1 < words.size(); i += 2) {
            Add(words[i], words[i + 1]);
        }
    }

    namespace {
        bool MayRemove(const CopyFacts& f) {
            return f.runtimeMade && !f.deleted && !f.inBooth && !f.teammate && !f.onRoster;
        }
    }

    bool IsRecordedLeftover(const CopyFacts& f) { return MayRemove(f) && f.recorded; }

    bool IsLikelyLeftover(const CopyFacts& f) {
        return IsRecordedLeftover(f) ||
               (MayRemove(f) && f.sharesFollower && !f.disabled && !f.commanded && !f.inQuest);
    }
}
