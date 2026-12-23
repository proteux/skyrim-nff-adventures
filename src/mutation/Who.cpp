#include "mutation/Who.h"

#include "mutation/State.h"

#include <algorithm>
#include <cctype>

namespace nffa::mutation {
    namespace {
        bool SameText(std::string_view a, std::string_view b) {
            return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
        }

        template <class T>
        bool AnyOf(const std::vector<T>& list, const std::function<bool(const T&)>& ask) {
            return ask && std::ranges::any_of(list, ask);
        }

        struct Asker {
            const FollowerFacts* facts;
            const FollowerState& state;

            bool Race(const WhoFields& w) const {
                return facts && !facts->race.empty() &&
                       std::ranges::any_of(w.race, [&](const auto& r) { return SameText(r, facts->race); });
            }
            bool Keyword(const WhoFields& w) const { return facts && AnyOf(w.keyword, facts->hasKeyword); }
            bool Sex(const WhoFields& w) const { return facts && facts->female == (w.sex == WhoSex::Female); }
            bool Faction(const WhoFields& w) const { return facts && AnyOf(w.faction, facts->inFaction); }
            bool Spell(const WhoFields& w) const { return facts && AnyOf(w.spell, facts->hasSpell); }
            bool Follower(const WhoFields& w) const { return facts && AnyOf(w.follower, facts->isFollower); }
            bool Mutation(const WhoFields& w) const {
                return std::ranges::any_of(w.mutation, [&](MutId id) {
                    return std::ranges::any_of(state.muts, [&](MutId m) { return CanonicalMut(m) == CanonicalMut(id); });
                });
            }
        };
    }

    bool WhoMatches(const Who& who, const FollowerFacts* facts, const FollowerState& state) {
        const Asker ask{ facts, state };
        const auto& is = who.is;
        const auto& no = who.isNot;
        const bool all = (is.race.empty() || ask.Race(is)) && (is.keyword.empty() || ask.Keyword(is)) &&
                         (is.sex == WhoSex::Any || ask.Sex(is)) && (is.faction.empty() || ask.Faction(is)) &&
                         (is.spell.empty() || ask.Spell(is)) && (is.follower.empty() || ask.Follower(is)) &&
                         (is.mutation.empty() || ask.Mutation(is));
        if (!all) {
            return false;
        }
        return !(ask.Race(no) || ask.Keyword(no) || (no.sex != WhoSex::Any && ask.Sex(no)) || ask.Faction(no) ||
                 ask.Spell(no) || ask.Follower(no) || ask.Mutation(no));
    }
}
