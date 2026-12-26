#include "mission/Rest.h"

#include <algorithm>
#include <random>

namespace nffa::mission {
    namespace {
        constexpr std::array kTrips{
            RestTrip{ "ski", "Skiing with the Greybeards", "Ivarstead", "High Hrothgar",
                "7,000 steps up, one very fast way down. No shouting on the slopes.", 5 },
            RestTrip{ "mudspa", "Spa Day at the Mud Pits of Delight", "Eastmarch", "Eastmarch hot springs",
                "Mud, steam and cucumber slices. Giants bathe first.", 4 },
            RestTrip{ "cheese", "Wine and Cheese with Sheogorath", "Solitude", "The Pelagius Wing, Solitude",
                "Cheese for everyone! Attendance was never optional.", 5 },
            RestTrip{ "dibella", "Pampering at the Temple of Dibella", "Markarth", "Temple of Dibella, Markarth",
                "Oils, flowers and compliments. Please stop asking about the statue.", 4 },
            RestTrip{ "pubcrawl", "Pub Crawl with Sam Guevenne", "Whiterun Hold", "Whiterun, to begin with",
                "Goat, wedding ring and memory not covered.", 5 },
            RestTrip{ "mammoth", "Mammoth Rides at Secunda's Kiss", "Whiterun Hold", "Southwest of Whiterun",
                "Return flight included. Giants handle all launches.", 3 },
            RestTrip{ "cliffdive", "Cliff Diving at Bard's Leap", "The Reach", "Lost Valley Redoubt",
                "A dead bard keeps score.", 3 },
            RestTrip{ "nap", "Nap Retreat at the Windpeak Inn", "Dawnstar", "Windpeak Inn, Dawnstar",
                "The nightmares have mostly stopped.", 3 },
            RestTrip{ "ghostinn", "Sleepover at Old Hroldan Inn", "The Reach", "Old Hroldan Inn, the Reach",
                "Sleep in Tiber Septim's bed. It may be occupied.", 3 },
            RestTrip{ "tasting", "Tasting Menu at Reachcliff Cave", "Markarth", "Reachcliff Cave, the Reach",
                "Eola is hosting. Don't ask about the main course.", 3 },
            RestTrip{ "meadtour", "Black-Briar Mead Tasting", "Riften", "Black-Briar Meadery, Riften",
                "Maven welcomes all feedback, once.", 4 },
            RestTrip{ "fishing", "Fishing with M'aiq the Liar", "Haafingar", "The Haafingar coast",
                "M'aiq once caught a fish this big. M'aiq is tired now.", 3 },
        };
    }

    std::span<const RestTrip> RestTrips() { return kTrips; }

    const RestTrip* FindRestTrip(std::string_view id) {
        const auto it = std::ranges::find_if(kTrips, [id](const RestTrip& t) { return id == t.id; });
        return it == kTrips.end() ? nullptr : &*it;
    }

    std::int32_t RestCost(int rarity) { return rarity >= 5 ? 4000 : rarity == 4 ? 2500 : 1500; }
    float RestHours(int rarity) { return rarity >= 5 ? 24.0f : rarity == 4 ? 30.0f : 36.0f; }

    const RestTrip* RollRestTrip(std::uint32_t poolSeed, const std::vector<std::string>& running) {
        std::mt19937 rng(poolSeed ^ 0x52655374u);
        if (std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) >= kRestOfferChance) {
            return nullptr;
        }
        std::vector<const RestTrip*> trips;
        std::vector<double> weights;
        for (const auto& t : kTrips) {
            if (std::ranges::find(running, t.id) == running.end()) {
                trips.push_back(&t);
                weights.push_back(t.rarity >= 5 ? 1.0 : t.rarity == 4 ? 2.0 : 3.0);
            }
        }
        if (trips.empty()) {
            return nullptr;
        }
        return trips[std::discrete_distribution<std::size_t>(weights.begin(), weights.end())(rng)];
    }

    MissionOffer RestOffer(const RestTrip& trip) {
        MissionOffer o;
        o.id = std::string("rest-") + trip.id;
        o.restId = trip.id;
        o.title = trip.title;
        o.zone = trip.zone;
        o.family = Family::Social;
        o.durationHours = RestHours(trip.rarity);
        o.requirement = 0.0f;
        o.baseGold = RestCost(trip.rarity);
        o.difficulty = 1;
        o.rarity = trip.rarity;
        return o;
    }

    int PickRecipe(const std::vector<mutation::CureDef>& cures, const std::vector<int>& known,
        const std::vector<mutation::MutId>& told, std::uint32_t seed) {
        std::vector<int> open;
        std::vector<int> wanted;
        for (const auto& c : cures) {
            if (c.recipeSlot < 0 || std::ranges::find(known, c.recipeSlot) != known.end()) {
                continue;
            }
            open.push_back(c.recipeSlot);
            if (std::ranges::any_of(c.removes, [&](auto id) { return std::ranges::find(told, id) != told.end(); })) {
                wanted.push_back(c.recipeSlot);
            }
        }
        const auto& from = wanted.empty() ? open : wanted;
        if (from.empty()) {
            return -1;
        }
        std::mt19937 rng(seed ^ 0x52636970u);
        return from[std::uniform_int_distribution<std::size_t>(0, from.size() - 1)(rng)];
    }
}
