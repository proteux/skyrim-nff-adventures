#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace nffa::game {
    // Papyrus rebuilds the follower list one NFF actor at a time, which can take seconds. Each rebuild
    // (a pass) fills its own list, and readers get it only once it is complete. Passes can overlap:
    // opening the board starts one while the regular one may still be running.
    class RosterPasses {
    public:
        // Pass ids must not repeat across game sessions: a save can hold a script halfway through a pass.
        explicit RosterPasses(std::int32_t firstPass) : next_(firstPass) {}

        std::int32_t Begin() {
            // Passes cut off by a load never finish.
            if (open_.size() >= kMaxOpen) {
                open_.erase(open_.begin());
            }
            open_.push_back({ next_, {} });
            return next_++;
        }

        void Add(std::int32_t pass, std::uint32_t id) {
            const auto it = Find(pass);
            if (it != open_.end() && std::ranges::find(it->ids, id) == it->ids.end()) {
                it->ids.push_back(id);
            }
        }

        // The finished list, or nothing if the pass is unknown. Older passes still open are dropped,
        // so they can't put back an older list.
        std::optional<std::vector<std::uint32_t>> Commit(std::int32_t pass) {
            const auto it = Find(pass);
            if (it == open_.end()) {
                return std::nullopt;
            }
            auto ids = std::move(it->ids);
            open_.erase(open_.begin(), it + 1);
            return ids;
        }

    private:
        struct Pass {
            std::int32_t id;
            std::vector<std::uint32_t> ids;
        };
        static constexpr std::size_t kMaxOpen = 4;

        std::vector<Pass>::iterator Find(std::int32_t pass) {
            return std::ranges::find(open_, pass, &Pass::id);
        }

        std::vector<Pass> open_;  // oldest first
        std::int32_t next_;
    };
}
