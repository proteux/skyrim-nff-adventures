#pragma once

#include "mission/Types.h"

namespace nffa::mission {
    std::vector<MissionOffer> BuildPool(int orderRank, std::uint32_t seed);
    const char* FamilyName(Family f);
}
