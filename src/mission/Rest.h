#pragma once

#include "mission/Types.h"
#include "mutation/Cures.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// R&R trips: rare, costly outings that restore a team's energy and can cure one trait each.
namespace nffa::mission {
    struct RestTrip {
        const char* id;     // saved, and names the picture (assets/rest-<id>.jpg): never rename
        const char* title;  // ASCII: the HUD font has nothing else
        const char* zone;   // one of the contract zones: which way they walk off, and the stand-in picture
        const char* place;  // where the board says it is
        const char* joke;
        int rarity;  // 3 Rare, 4 Epic, 5 Legendary
    };
    std::span<const RestTrip> RestTrips();
    const RestTrip* FindRestTrip(std::string_view id);

    inline constexpr float kRestOfferChance = 1.0f / 6.0f;  // per board refresh
    inline constexpr float kRestOfferDays = 0.5f;           // how long the card stays up
    std::int32_t RestCost(int rarity);
    float RestHours(int rarity);  // everything included

    // Trip for this board refresh, or nullptr (most of the time). Never one in `running`. Uses its own random
    // numbers, so the contracts are the same with or without it.
    const RestTrip* RollRestTrip(std::uint32_t poolSeed, const std::vector<std::string>& running);
    MissionOffer RestOffer(const RestTrip& trip);

    // The next recipe an alchemy contract teaches: one that isn't known yet, first of all for a trait somebody
    // has told the player about. -1 when they know them all.
    int PickRecipe(const std::vector<mutation::CureDef>& cures, const std::vector<int>& known,
        const std::vector<mutation::MutId>& told, std::uint32_t seed);
}
