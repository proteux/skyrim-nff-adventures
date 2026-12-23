#include "mutation/Lifecycle.h"

#include "mutation/Catalog.h"
#include "mutation/Roll.h"

#include <algorithm>
#include <format>

namespace nffa::mutation {
    namespace {
        constexpr float kBlockedRetryDays = 1.0f;

        bool Chance(std::mt19937& rng, float chance) {
            return chance >= 1.0f || std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) < chance;
        }

        MutClock* FindClock(FollowerState& state, MutId id) {
            const auto it = std::ranges::find(state.clocks, id, &MutClock::id);
            return it == state.clocks.end() ? nullptr : &*it;
        }

        bool BecomesByTime(const MutDef& def) { return def.becomes && def.becomes->afterDays > 0.0f; }

        void StartClock(FollowerState& state, const MutDef& def, float now) {
            std::erase_if(state.clocks, [&](const auto& c) { return c.id == def.id; });
            if (def.lastsDays > 0.0f || BecomesByTime(def)) {
                state.clocks.push_back({ def.id, def.lastsDays > 0.0f ? now + def.lastsDays : 0.0f,
                    BecomesByTime(def) ? now + def.becomes->afterDays : 0.0f });
            }
        }

        // Lines written for this follower win over the general ones. Always takes one number from rng.
        std::uint8_t PickReveal(const MutDef& def, const FollowerState& state, const FollowerFacts* facts,
            std::mt19937& rng) {
            std::vector<std::uint8_t> theirs, general;
            for (std::size_t i = 0; i < def.reveal.size(); ++i) {
                const auto& who = def.reveal[i].who;
                if (who.empty()) {
                    general.push_back(static_cast<std::uint8_t>(i));
                } else if (WhoMatches(who, facts, state)) {
                    theirs.push_back(static_cast<std::uint8_t>(i));
                }
            }
            const auto roll = rng();
            const auto& lines = theirs.empty() ? general : theirs;
            return lines.empty() ? std::uint8_t{ 0 } : lines[roll % lines.size()];
        }

        // Swaps one held mutation for the one it becomes; leaves everything alone if that can't land.
        bool Become(FollowerState& state, const MutDef& from, std::mt19937& rng, const GainContext& ctx) {
            FollowerState next = state;
            RemoveMut(next, from.id);
            if (!Gain(next, from.becomes->id, rng, ctx).changed()) {
                return false;
            }
            state = std::move(next);
            return true;
        }

        template <class Fn>
        void ForEachHeld(const FollowerState& state, Fn&& fn) {
            for (const auto id : state.muts) {
                if (const auto* def = FindMutDef(CanonicalMut(id))) {
                    fn(*def);
                }
            }
        }

        void AddTo(std::vector<std::pair<std::string, float>>& sums, const std::string& name, float amount) {
            const auto it = std::ranges::find(sums, name, &std::pair<std::string, float>::first);
            if (it == sums.end()) {
                sums.emplace_back(name, amount);
            } else {
                it->second += amount;
            }
        }
    }

    std::string WhyNot(const FollowerState& state, MutId id, const FollowerFacts* facts) {
        const auto* def = FindMutDef(id);
        if (!def) {
            return "No such mutation is loaded";
        }
        if (!WhoMatches(def->who, facts, state)) {
            return "\"who\" leaves this follower out";
        }
        if (const auto by = BlockedBy(state, id); by == id) {
            return "They already have it";
        } else if (by != MutId::None) {
            return std::format("They have \"{}\", which rules it out", MutLabel(by));
        }
        return {};
    }

    GainResult Gain(FollowerState& state, MutId id, std::mt19937& rng, const GainContext& ctx) {
        using Kind = GainResult::Kind;
        const auto* def = FindMutDef(id);
        if (!def || !WhyNot(state, id, ctx.facts).empty()) {
            return {};
        }
        const bool held = state.Has(id);
        const bool timed = def->lastsDays > 0.0f;
        const bool movesOn = def->becomes && def->becomes->onRepeat;
        if (held && movesOn && Chance(rng, def->becomes->chance) && Become(state, *def, rng, ctx)) {
            return { Kind::Became, def->becomes->id };
        }
        if (held && (timed || movesOn)) {
            // Only the wearing off starts over; landing again doesn't hold a mutation back from its next stage.
            if (auto* clock = FindClock(state, id); clock && timed) {
                clock->endsAt = ctx.nowGameDays + def->lastsDays;
            }
            return { Kind::Renewed, id };
        }

        for (const auto other : def->replaces) {
            RemoveMut(state, other);
        }
        if (IsBodyMorphMut(id)) {
            // Additive chunk under SKEE key "NFFA" (stacks across returns until intensity cap).
            std::uniform_real_distribution<float> bodyDelta(0.35f, 0.75f);
            state.StackBodyMorph(id, bodyDelta(rng));
        } else if (held) {
            // Same scar/mark again → queue another unused overlay texture.
            state.StackOverlay(id);
        } else {
            state.Add(id);
            AttachGearForMut(state, id, ctx.tier, ctx.seed);
        }
        if (!held) {
            StartClock(state, *def, ctx.nowGameDays);
        }
        const auto line = PickReveal(*def, state, ctx.facts, rng);
        if (ctx.talk && def->talk) {
            state.pendingTalks.push_back(PendingTalk{ TalkKind::Mutation, id, line });
        }
        return { held ? Kind::Stacked : Kind::Gained, id };
    }

    bool RemoveMut(FollowerState& state, MutId id) {
        if (std::erase(state.muts, id) == 0) {
            return false;
        }
        std::erase(state.freshMuts, id);
        std::erase(state.pendingOverlayStacks, id);
        std::erase_if(state.clocks, [&](const auto& c) { return c.id == id; });
        std::erase_if(state.pendingTalks, [&](const auto& t) { return t.kind == TalkKind::Mutation && t.mutId == id; });
        if (IsBodyMorphMut(id) && std::ranges::none_of(state.muts, &IsBodyMorphMut)) {
            state.bodyIntensity = 0.0f;
        }
        if (!state.Has(MutId::SkoomaHabit)) {
            state.highUntilDays = 0.0f;
            if (!state.Has(MutId::AlcoholHabit)) {
                state.withdrawalUntilDays = 0.0f;
            }
        }
        state.needsApply = true;
        return true;
    }

    bool HasLifecycle(const FollowerState& state) {
        return std::ranges::any_of(state.muts, [](MutId id) {
            const auto* def = FindMutDef(id);
            return def && (def->lastsDays > 0.0f || BecomesByTime(*def) || !def->endsOnEffect.empty());
        });
    }

    bool TickLifecycle(FollowerState& state, std::mt19937& rng, const LifecycleContext& ctx) {
        bool changed = false;
        const float now = ctx.nowGameDays;
        const auto held = state.muts;  // what they become starts its own clock and waits for the next check
        for (const auto id : held) {
            const auto* def = FindMutDef(id);
            if (!def || !state.Has(id)) {
                continue;
            }
            if (ctx.effectActive && std::ranges::any_of(def->endsOnEffect, ctx.effectActive)) {
                changed |= RemoveMut(state, id);
                continue;
            }
            const bool timed = def->lastsDays > 0.0f;
            const bool byTime = BecomesByTime(*def);
            if (!timed && !byTime) {
                continue;
            }
            auto* clock = FindClock(state, id);
            if (!clock) {
                // The pack gained a time limit since they got it.
                StartClock(state, *def, now);
                continue;
            }
            // A pack update may also have added, dropped or shortened one of the two.
            const auto fit = [now](float& deadline, bool wanted, float days) {
                deadline = !wanted ? 0.0f : deadline <= 0.0f ? now + days : std::min(deadline, now + days);
            };
            fit(clock->endsAt, timed, def->lastsDays);
            fit(clock->becomesAt, byTime, byTime ? def->becomes->afterDays : 0.0f);

            if (byTime && now >= clock->becomesAt) {
                if (!Chance(rng, def->becomes->chance)) {
                    clock->becomesAt = now + def->becomes->afterDays;
                } else if (Become(state, *def, rng, GainContext{ .facts = ctx.facts, .nowGameDays = now })) {
                    changed = true;
                    continue;
                } else {
                    clock->becomesAt = now + std::min(kBlockedRetryDays, def->becomes->afterDays);
                }
            }
            if (timed && now >= clock->endsAt) {
                changed |= RemoveMut(state, id);
            }
        }
        return changed;
    }

    std::vector<std::pair<std::string, float>> WantedStats(const FollowerState& state) {
        std::vector<std::pair<std::string, float>> out;
        ForEachHeld(state, [&](const MutDef& def) {
            for (const auto& [name, amount] : def.stats) {
                AddTo(out, name, amount);
            }
        });
        return out;
    }

    std::vector<std::pair<std::string, float>> StatChanges(const FollowerState& state) {
        auto out = WantedStats(state);
        for (const auto& [name, amount] : state.statsApplied) {
            AddTo(out, name, -amount);
        }
        std::erase_if(out, [](const auto& c) { return c.second == 0.0f; });
        return out;
    }

    std::vector<model::FormRef> WantedSpells(const FollowerState& state) {
        std::vector<model::FormRef> out;
        ForEachHeld(state, [&](const MutDef& def) {
            for (const auto& ref : def.abilities) {
                if (std::ranges::find(out, ref.key(), &model::FormRef::key) == out.end()) {
                    out.push_back(ref);
                }
            }
        });
        return out;
    }

    std::vector<std::pair<std::string, float>> WantedMorphs(const FollowerState& state) {
        std::vector<std::pair<std::string, float>> out;
        ForEachHeld(state, [&](const MutDef& def) {
            for (const auto& [name, amount] : def.morphs) {
                AddTo(out, name, amount);
            }
        });
        return out;
    }

    float WantedOpacity(const FollowerState& state) {
        float out = -1.0f;
        ForEachHeld(state, [&](const MutDef& def) {
            if (def.opacity >= 0.0f) {
                out = out < 0.0f ? def.opacity : std::min(out, def.opacity);
            }
        });
        return out;
    }

    void SeedLegacyApplied(Ledger& ledger) {
        for (auto& [_, state] : ledger.followers) {
            if (state.legacyApplied) {
                state.legacyApplied = false;
                state.statsApplied = WantedStats(state);
                state.spellsApplied = WantedSpells(state);
                state.opacityApplied = WantedOpacity(state) >= 0.0f;
            }
        }
    }
}
