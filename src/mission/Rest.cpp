#include "mission/Rest.h"

#include "mutation/State.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace nffa::mission {
    namespace {
        constexpr std::array kTrips{
            RestTrip{ "ski", "Skiing with the Greybeards", "Ivarstead", "High Hrothgar",
                "7,000 steps up, one very fast way down. No shouting on the slopes.", 5,
                { "{name} made it down in four minutes. The first three were on purpose.",
                    "Paarthurnax gave the landings a six. He is known to be generous.",
                    "Somebody sneezed. The Greybeards have asked for the avalanche back.",
                    "{name} said nothing the whole way down, and was offered a robe." } },
            RestTrip{ "mudspa", "Spa Day at the Mud Pits of Delight", "Eastmarch", "Eastmarch hot springs",
                "Mud, steam and cucumber slices. Giants bathe first.", 4,
                { "The mud was warm, the giants were polite, and {name} still smells of eggs.",
                    "{name} fell asleep in the good pit and had to be dug out.",
                    "A mammoth got in. Nobody was going to be the one to tell it.",
                    "The cucumber slices were eaten. {name} blames the horker." } },
            RestTrip{ "cheese", "Wine and Cheese with Sheogorath", "Solitude", "The Pelagius Wing, Solitude",
                "Cheese for everyone! Attendance was never optional.", 5,
                { "{name} was made Duke of Brie, briefly, then exiled.",
                    "The wine was excellent. The cheese kept asking questions.",
                    "Sheogorath sends regards, a sock, and the promise of a next time.",
                    "{name} won the argument with the Gouda. It was close." } },
            RestTrip{ "dibella", "Pampering at the Temple of Dibella", "Markarth", "Temple of Dibella, Markarth",
                "Oils, flowers and compliments. Please stop asking about the statue.", 4,
                { "{name} has been told they have wonderful elbows, and now believes it.",
                    "The oils were lovely. The statue was mentioned only twice.",
                    "{name} came home with flowers in their hair and won't take them out.",
                    "The sisters taught {name} the Dibellan Arts, chapter one: posture." } },
            RestTrip{ "pubcrawl", "Pub Crawl with Sam Guevenne", "Whiterun Hold", "Whiterun, to begin with",
                "Goat, wedding ring and memory not covered.", 5,
                { "There is a goat. {name} insists it was always there.",
                    "It began in Whiterun and ended in a temple in Markarth, being asked to clean up.",
                    "{name} owes a hagraven an apology. Sam says it was the best night in years.",
                    "Nobody remembers the second inn. The second inn remembers {name}." } },
            RestTrip{ "mammoth", "Mammoth Rides at Secunda's Kiss", "Whiterun Hold", "Southwest of Whiterun",
                "Return flight included. Giants handle all launches.", 3,
                { "{name} went twice. The second launch was not requested.",
                    "Return flight as promised, by way of a lake.",
                    "The giant let {name} hold the club. This was a great honor and very heavy.",
                    "The view was superb, both on the way up and on the way down." } },
            RestTrip{ "cliffdive", "Cliff Diving at Bard's Leap", "The Reach", "Lost Valley Redoubt",
                "A dead bard keeps score.", 3,
                { "The dead bard gave {name} a nine, and took a point off for screaming.",
                    "The Forsworn stopped to watch. There was applause.",
                    "{name} did a somersault. It was not planned, but it counted.",
                    "The boots are still down there. {name} says they were too tight anyway." } },
            RestTrip{ "nap", "Nap Retreat at the Windpeak Inn", "Dawnstar", "Windpeak Inn, Dawnstar",
                "The nightmares have mostly stopped.", 3,
                { "{name} slept for thirty hours and woke up asking who won the war.",
                    "One nightmare, about paperwork. Otherwise perfect.",
                    "Thoring had to check twice that {name} was breathing.",
                    "The bed was soft, the fire was warm, and nobody was asked to clear a cave." } },
            RestTrip{ "ghostinn", "Sleepover at Old Hroldan Inn", "The Reach", "Old Hroldan Inn, the Reach",
                "Sleep in Tiber Septim's bed. It may be occupied.", 3,
                { "The ghost wanted his sword back. {name} gave him a ladle and he left happy.",
                    "{name} slept in Tiber Septim's bed. Tiber Septim's bed has fleas.",
                    "Something sat on the end of the bed all night. It was very good company.",
                    "Eldra gave {name} extra breakfast for not screaming." } },
            RestTrip{ "tasting", "Tasting Menu at Reachcliff Cave", "Markarth", "Reachcliff Cave, the Reach",
                "Eola is hosting. Don't ask about the main course.", 3,
                { "{name} had the bread. Only the bread. It was very good bread.",
                    "Seven courses, and Eola named every one of them.",
                    "{name} asked for the recipe and was told it depends who comes to dinner.",
                    "The wine was from Markarth. The rest was too, on its mother's side." } },
            RestTrip{ "meadtour", "Black-Briar Mead Tasting", "Riften", "Black-Briar Meadery, Riften",
                "Maven welcomes all feedback, once.", 4,
                { "{name} called the reserve a little sweet. Maven is looking into it.",
                    "Tasting notes: honey, oak, and a man watching from the doorway.",
                    "{name} bought a bottle, then was sold another nine.",
                    "Everyone agreed that it was the best mead in Skyrim, in writing." } },
            RestTrip{ "fishing", "Fishing with M'aiq the Liar", "Haafingar", "The Haafingar coast",
                "M'aiq once caught a fish this big. M'aiq is tired now.", 3,
                { "{name} caught a boot. M'aiq says it is a fine boot, and that he has the other.",
                    "M'aiq told one true story. He will not say which.",
                    "The fish were this big. The arms in question were {name}'s.",
                    "Nothing was caught. M'aiq explained at length why this is best." } },
        };
    }

    std::span<const RestTrip> RestTrips() { return kTrips; }

    const RestTrip* FindRestTrip(std::string_view id) {
        const auto it = std::ranges::find_if(kTrips, [id](const RestTrip& t) { return id == t.id; });
        return it == kTrips.end() ? nullptr : &*it;
    }

    std::int32_t RestCost(int rarity) { return rarity >= 5 ? 4000 : rarity == 4 ? 2500 : 1500; }
    float RestHours(int rarity) { return rarity >= 5 ? 24.0f : rarity == 4 ? 30.0f : 36.0f; }

    int RefreshesDue(float now, float nextRefreshDays) {
        if (nextRefreshDays <= 0.0f || now <= nextRefreshDays) {
            return 1;
        }
        return 1 + static_cast<int>(std::min((now - nextRefreshDays) / kRefreshDays, 1000.0f));
    }

    std::string RestStory(const RestTrip& trip, const std::vector<std::string>& names, std::uint32_t seed) {
        std::mt19937 rng(seed ^ 0x53746F72u);
        std::string story = trip.stories[rng() % trip.stories.size()];
        constexpr std::string_view kName = "{name}";
        if (const auto at = story.find(kName); at != std::string::npos) {
            story.replace(at, kName.size(), names.empty() ? std::string("Somebody") : names[rng() % names.size()]);
        }
        return story;
    }

    const RestTrip* RollRestTrip(std::uint32_t poolSeed, const std::vector<std::string>& running, int refreshes,
        int misses) {
        std::mt19937 rng(poolSeed ^ 0x52655374u);
        const float none = std::pow(1.0f - kRestOfferChance, static_cast<float>(std::max(refreshes, 1)));
        const bool due = misses + refreshes > kRestDrySpell;
        if (std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) >= 1.0f - none && !due) {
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
        std::vector<int> useful;
        std::vector<int> wanted;
        for (const auto& c : cures) {
            if (c.recipeSlot < 0 || std::ranges::find(known, c.recipeSlot) != known.end()) {
                continue;
            }
            open.push_back(c.recipeSlot);
            if (std::ranges::any_of(c.removes, mutation::IsUnwelcomeMut)) {
                useful.push_back(c.recipeSlot);
            }
            if (std::ranges::any_of(c.removes, [&](auto id) {
                    return mutation::IsUnwelcomeMut(id) && std::ranges::find(told, id) != told.end();
                })) {
                wanted.push_back(c.recipeSlot);
            }
        }
        const auto& from = !wanted.empty() ? wanted : !useful.empty() ? useful : open;
        if (from.empty()) {
            return -1;
        }
        std::mt19937 rng(seed ^ 0x52636970u);
        return from[std::uniform_int_distribution<std::size_t>(0, from.size() - 1)(rng)];
    }
}
