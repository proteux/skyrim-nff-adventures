#pragma once

#include "model/Slots.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

namespace nffa::model {
    struct ArmorPiece {
        std::uint32_t mask = 0;  // full biped slot mask
        float value = 0.0f;
        bool pinned = false;
    };

    // Best wearable set, as indices into pieces: pinned pieces, then highest value first, no
    // shared slots.
    inline std::vector<std::size_t> PickWearableSet(const std::vector<ArmorPiece>& pieces) {
        std::vector<std::size_t> order(pieces.size());
        std::iota(order.begin(), order.end(), std::size_t{ 0 });
        std::stable_sort(order.begin(), order.end(),
            [&](std::size_t a, std::size_t b) {
                return pieces[a].pinned != pieces[b].pinned ? pieces[a].pinned : pieces[a].value > pieces[b].value;
            });

        std::vector<std::size_t> keep;
        std::uint32_t taken = 0;
        for (const auto i : order) {
            const auto mask = pieces[i].mask;
            if (mask == 0 || (taken & mask) != 0) {
                continue;
            }
            keep.push_back(i);
            taken |= mask;
        }
        return keep;
    }
}
