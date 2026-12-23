#pragma once

// How one follower gains, loses and keeps mutations, and what each should put on the actor.

#include "mutation/CatalogData.h"
#include "mutation/State.h"

#include <functional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace nffa::mutation {
    struct GainContext {
        const FollowerFacts* facts = nullptr;  // null = the actor isn't there to ask
        float nowGameDays = 0.0f;
        int tier = 1;
        std::uint32_t seed = 1;  // for the trophy
        bool talk = true;        // false: no reveal, whatever the mutation says
    };

    struct GainResult {
        enum class Kind {
            Refused,
            Gained,
            Stacked,  // had it: one more design, or more of the body change
            Renewed,  // had it: only its clock started over
            Became,   // had it: moved on to id
        };
        Kind kind = Kind::Refused;
        MutId id = MutId::None;
        bool changed() const { return kind != Kind::Refused && kind != Kind::Renewed; }
    };

    // Gives a mutation, with its trophy, talk and clock, and drops what it replaces.
    GainResult Gain(FollowerState& state, MutId id, std::mt19937& rng, const GainContext& ctx);
    // Why Gain would refuse, in words. Empty = it wouldn't.
    std::string WhyNot(const FollowerState& state, MutId id, const FollowerFacts* facts);
    // Takes it away with whatever was still pending for it. False if they don't have it.
    bool RemoveMut(FollowerState& state, MutId id);

    struct LifecycleContext {
        const FollowerFacts* facts = nullptr;
        float nowGameDays = 0.0f;
        std::function<bool(const model::FormRef&)> effectActive;  // unset = can't tell right now
    };
    // Whether TickLifecycle has anything to look at.
    bool HasLifecycle(const FollowerState& state);
    // Wears mutations off and moves them on. At most one step each. True if any changed. Not for followers on a
    // mission: their time catches up when they are back.
    bool TickLifecycle(FollowerState& state, std::mt19937& rng, const LifecycleContext& ctx);

    // --- What they should have on them now, from the mutations they hold ---
    std::vector<std::pair<std::string, float>> WantedStats(const FollowerState& state);
    // What to add to get from statsApplied to WantedStats.
    std::vector<std::pair<std::string, float>> StatChanges(const FollowerState& state);
    std::vector<model::FormRef> WantedSpells(const FollowerState& state);
    std::vector<std::pair<std::string, float>> WantedMorphs(const FollowerState& state);
    float WantedOpacity(const FollowerState& state);  // negative = leave alone

    // Saves from before the applied records: their followers already have the built-in effects, once.
    void SeedLegacyApplied(Ledger& ledger);
}
