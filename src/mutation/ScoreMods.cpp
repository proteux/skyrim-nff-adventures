#include "mutation/ScoreMods.h"

#include "mutation/Catalog.h"
#include "mutation/CatalogData.h"

#include <algorithm>

namespace nffa::mutation {
    namespace {
        constexpr float kPhobiaFactor = 0.55f;  // a hard hit, not a block

        bool Applies(const PowerRule& rule, mission::Family family, const std::vector<std::string>& offerTags) {
            return (!rule.family || *rule.family == family) &&
                   (rule.tags.empty() || std::ranges::any_of(offerTags, [&](const auto& t) {
                       const auto tag = TagFromString(t);
                       return tag != Tag::None && std::ranges::contains(rule.tags, tag);
                   }));
        }
    }

    MemberMod MemberScoreMod(const FollowerState* state, mission::Family family, const std::vector<std::string>& offerTags,
        float nowGameDays) {
        MemberMod m;
        if (!state) {
            return m;
        }
        if (state->withdrawalUntilDays > nowGameDays) {
            m.powerMult *= 0.75f;
            m.reasons.push_back({ MutId::None, 0.75f });
        }

        MutId phobia = MutId::None;
        for (auto id : state->muts) {
            const float before = m.powerMult;
            const auto* def = FindMutDef(CanonicalMut(id));
            if (!def) {
                continue;
            }
            for (const auto& rule : def->power) {
                const bool applies = Applies(rule, family, offerTags);
                if (!rule.fear) {
                    m.powerMult *= applies ? rule.mult : rule.otherwise;
                } else if (applies && !m.refuse) {
                    m.refuse = true;
                    phobia = id;
                }
            }
            if (m.powerMult != before) {
                m.reasons.push_back({ id, m.powerMult / before });
            }
        }
        if (m.powerMult < 0.5f) {
            m.powerMult = 0.5f;
            m.capped = true;
        }
        if (m.powerMult > 1.5f) {
            m.powerMult = 1.5f;
            m.capped = true;
        }
        if (m.refuse) {
            // The phobia replaces every other factor: MemberPowerFactor.
            m.reasons = { { phobia, kPhobiaFactor } };
            m.capped = false;
        }
        return m;
    }

    float MemberPowerFactor(const MemberMod& mod) {
        return mod.refuse ? kPhobiaFactor : mod.powerMult;
    }
}
