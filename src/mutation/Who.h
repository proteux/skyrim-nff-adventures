#pragma once

#include "model/FormRef.h"
#include "mutation/Ids.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace nffa::mutation {
    struct FollowerState;

    enum class WhoSex : std::uint8_t { Any, Male, Female };

    struct WhoFields {
        std::vector<std::string> race;     // editor ids
        std::vector<std::string> keyword;  // editor ids
        WhoSex sex = WhoSex::Any;
        std::vector<model::FormRef> faction;
        std::vector<model::FormRef> spell;
        std::vector<model::FormRef> follower;  // the placed actor or its base
        std::vector<MutId> mutation;

        bool empty() const {
            return race.empty() && keyword.empty() && sex == WhoSex::Any && faction.empty() && spell.empty() &&
                   follower.empty() && mutation.empty();
        }
    };

    // Which followers a mutation, reveal line or overlay design is for. Lists mean "any of these".
    struct Who {
        WhoFields is;     // every field given must match
        WhoFields isNot;  // any field that matches rules them out
        bool empty() const { return is.empty() && isNot.empty(); }
    };

    // What the game knows about a follower. A question left unset is answered no.
    struct FollowerFacts {
        std::string race;
        bool female = false;
        std::function<bool(const std::string&)> hasKeyword;
        std::function<bool(const model::FormRef&)> inFaction;
        std::function<bool(const model::FormRef&)> hasSpell;
        std::function<bool(const model::FormRef&)> isFollower;
    };

    // Without facts (the actor isn't there to ask) only the mutation field can match.
    bool WhoMatches(const Who& who, const FollowerFacts* facts, const FollowerState& state);
}
