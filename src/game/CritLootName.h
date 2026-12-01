#pragma once

#include <random>
#include <string>
#include <string_view>

namespace nffa::game {
    // High-variation procedural name for Critical Success gear, e.g. "The Princling's Greatsword of Fireball".
    std::string MakeCritLootName(std::string_view baseItemName, std::string_view enchName, std::mt19937& rng);
}
