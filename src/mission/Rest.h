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
        // How it went, for the report. {name} is one of them. They fit a team of any size, so no "all three".
        std::array<const char*, 4> stories;
    };
    std::span<const RestTrip> RestTrips();
    const RestTrip* FindRestTrip(std::string_view id);

    inline constexpr float kRestOfferChance = 1.0f / 6.0f;  // per board refresh
    inline constexpr float kRestOfferDays = 0.5f;           // how long the card stays up
    inline constexpr float kRefreshDays = 4.0f / 24.0f;     // the board's own refresh
    inline constexpr int kRestDrySpell = 12;                // refreshes without a card until one is certain
    inline constexpr float kRestBond = 10.0f;               // affinity per pair; a won mission gives 6
    inline constexpr const char* kSparkTrip = "pubcrawl";   // the one where two of them may fall in love
    inline constexpr float kSparkChance = 0.15f;
    std::int32_t RestCost(int rarity);
    float RestHours(int rarity);  // everything included

    // Board refreshes since the last one, at least 1: sleeping a day counts as much as playing it.
    int RefreshesDue(float now, float nextRefreshDays);
    // Trip for this board refresh, or nullptr (most of the time). Never one in `running`. Uses its own random
    // numbers, so the contracts are the same with or without it. refreshes: how many this one stands for.
    // misses: how many went by without a card before that.
    const RestTrip* RollRestTrip(std::uint32_t poolSeed, const std::vector<std::string>& running, int refreshes = 1,
        int misses = 0);
    // One of its stories, with a member's name filled in.
    std::string RestStory(const RestTrip& trip, const std::vector<std::string>& names, std::uint32_t seed);
    MissionOffer RestOffer(const RestTrip& trip);

    // The next recipe an alchemy contract teaches: one that isn't known yet. First for an unwelcome trait somebody
    // has told the player about, then for any unwelcome one, and last the rest. -1 when they know them all.
    int PickRecipe(const std::vector<mutation::CureDef>& cures, const std::vector<int>& known,
        const std::vector<mutation::MutId>& told, std::uint32_t seed);
}
