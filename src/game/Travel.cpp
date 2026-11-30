#include "game/Travel.h"

#include "game/Nff.h"
#include "mission/TravelMath.h"

namespace nffa::game {
    std::pair<float, float> ResolveMapXy(RE::Actor* actor) {
        using mission::kDefaultZoneXy;
        if (!actor) {
            return { kDefaultZoneXy.x, kDefaultZoneXy.y };
        }
        if (actor->GetWorldspace()) {
            const auto p = actor->GetPosition();
            return { p.x, p.y };
        }
        // Interior: prefer the player's exterior map position when available.
        if (auto* player = RE::PlayerCharacter::GetSingleton()) {
            if (player->GetWorldspace()) {
                const auto p = player->GetPosition();
                return { p.x, p.y };
            }
        }
        return { kDefaultZoneXy.x, kDefaultZoneXy.y };
    }

    float OneWayHours(RE::Actor* actor, std::string_view zone) {
        const auto [x, y] = ResolveMapXy(actor);
        return mission::OneWayHoursFromXy(x, y, zone);
    }

    float RoundTripTravelHours(const std::vector<std::uint32_t>& memberIds, std::string_view zone) {
        float maxOne = 0.0f;
        for (auto id : memberIds) {
            if (auto* a = ActorByFormId(id)) {
                maxOne = std::max(maxOne, OneWayHours(a, zone));
            }
        }
        return 2.0f * maxOne;
    }

    float MissionHours(float workHours, const std::vector<std::uint32_t>& memberIds, std::string_view zone) {
        std::vector<float> ones;
        ones.reserve(memberIds.size());
        for (auto id : memberIds) {
            if (auto* a = ActorByFormId(id)) {
                ones.push_back(OneWayHours(a, zone));
            }
        }
        return mission::MissionHoursFromOneWays(workHours, ones);
    }
}
