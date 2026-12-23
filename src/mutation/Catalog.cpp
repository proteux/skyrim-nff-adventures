#include "mutation/Catalog.h"

#include "mutation/Beastblood.h"
#include "mutation/CatalogData.h"
#include "mutation/Hemomancy.h"
#include "mutation/Ids.h"

#include <algorithm>
#include <cctype>

namespace nffa::mutation {
    Tag TagFromString(std::string_view s) {
        std::string lower;
        lower.reserve(s.size());
        for (unsigned char c : s) {
            lower.push_back(static_cast<char>(std::tolower(c)));
        }
        if (lower == "undead") return Tag::Undead;
        if (lower == "falmer") return Tag::Falmer;
        if (lower == "dwemer") return Tag::Dwemer;
        if (lower == "nightlife") return Tag::Nightlife;
        if (lower == "wilderness") return Tag::Wilderness;
        if (lower == "cave") return Tag::Cave;
        if (lower == "fire") return Tag::Fire;
        if (lower == "frost") return Tag::Frost;
        if (lower == "daedra") return Tag::Daedra;
        if (lower == "divine") return Tag::Divine;
        return Tag::None;
    }

    bool Conflicts(MutId a, MutId b) {
        if (a == b) {
            return true;
        }
        const auto* x = FindMutDef(CanonicalMut(a));
        const auto* y = FindMutDef(CanonicalMut(b));
        if (!x || !y) {
            return false;  // dormant: its pack isn't here to say
        }
        return std::ranges::any_of(x->exclusive, [&](const auto& g) { return std::ranges::contains(y->exclusive, g); }) ||
               std::ranges::contains(x->conflicts, y->id) || std::ranges::contains(y->conflicts, x->id);
    }

    MutId BlockedBy(const FollowerState& s, MutId id) {
        const auto* def = FindMutDef(id);
        for (auto m : s.muts) {
            if (m == id) {
                const bool again = (def && (def->lastsDays > 0.0f || (def->becomes && def->becomes->onRepeat))) ||
                                   // Overlay muts may re-trigger to stack another unused texture.
                                   IsOverlayMut(id) ||
                                   // Body morphs may re-trigger until intensity hits the 1.0 cap.
                                   (IsBodyMorphMut(id) && s.bodyIntensity < 0.999f);
                if (!again) {
                    return m;
                }
            } else if (!(def && std::ranges::contains(def->replaces, m)) && Conflicts(m, id)) {
                return m;
            }
        }
        return MutId::None;
    }

    bool ConflictsWithState(const FollowerState& s, MutId id) { return BlockedBy(s, id) != MutId::None; }

    float OddsMultiplier(const MutDef& def, const RollContext& ctx) {
        float mult = 1.0f;
        if (def.biasTag != Tag::None && std::ranges::contains(ctx.offerTags, def.biasTag, &TagFromString)) {
            mult *= def.biasMult;
        }
        if (!ctx.success && def.failWeightMult > 1.0f) {
            mult *= def.failWeightMult;
        }
        if (auto it = def.familyBias.find(ctx.family); it != def.familyBias.end()) {
            mult *= it->second;
        }
        return mult;
    }

    bool CanLand(const MutDef& def, const RollContext& ctx) {
        return def.rollable && !(def.hasSkillFamily && def.skillFamily != ctx.family) && ctx.tier >= def.minTier &&
               (ctx.success ? def.onSuccess : def.onFail);
    }

    MutId SkillQuirkFor(mission::Family f) {
        switch (f) {
        case mission::Family::Stealth: return MutId::SkillQuirkStealth;
        case mission::Family::Arcane: return MutId::SkillQuirkArcane;
        case mission::Family::Dig: return MutId::SkillQuirkDig;
        case mission::Family::Social: return MutId::SkillQuirkSocial;
        default: return MutId::SkillQuirkCombat;
        }
    }

    std::vector<WeightEntry> BuildWeights(const RollContext& ctx) {
        std::vector<WeightEntry> out;
        for (const auto& def : MutationCatalog()) {
            if (def.ownRoll || !CanLand(def, ctx)) {
                continue;
            }
            // Multiplied in the same order as OddsMultiplier, one at a time.
            WeightEntry e{ def.id, def.weight, def.minTier, def.onSuccess, def.onFail, def.biasTag, def.biasMult };
            e.weight *= OddsMultiplier(def, ctx);
            out.push_back(e);
        }
        return out;
    }

    std::vector<WeightEntry> CatalogBaseWeights() {
        std::vector<WeightEntry> w;
        for (const auto& def : MutationCatalog()) {
            if (!def.showInConfig) {
                continue;
            }
            w.push_back({ def.id, def.weight, def.minTier, def.onSuccess, def.onFail, def.biasTag, def.biasMult });
        }
        return w;
    }

    std::string CrypticHint(MutId id) {
        if (const auto* def = FindMutDef(id)) {
            return def->cryptic;
        }
        return "Something's different.";
    }

    std::string RevealDialogue(MutId id, std::uint8_t variant) {
        if (const auto* def = FindMutDef(id)) {
            if (!def->reveal.empty()) {
                return def->reveal[variant % def->reveal.size()].text;
            }
        }
        return GenericRevealDialogue(variant);
    }

    const char* MarriageCrypticHint() { return "They keep glancing at a new ring."; }

    MutId MutIdFromCrypticHint(std::string_view hint) {
        if (hint.empty()) {
            return MutId::None;
        }
        for (const auto& def : MutationCatalog()) {
            if (def.cryptic == hint) {
                return def.id;
            }
        }
        return MutId::None;
    }

    PendingTalk PendingTalkFromLegacyHint(std::string_view hint) {
        if (hint == MarriageCrypticHint()) {
            return PendingTalk{ TalkKind::Marriage, MutId::None, 0 };
        }
        const auto id = MutIdFromCrypticHint(hint);
        if (id != MutId::None) {
            return PendingTalk{ TalkKind::Mutation, id, 0 };
        }
        return PendingTalk{ TalkKind::Generic, MutId::None, 0 };
    }

    std::string MarriageRevealDialogue(std::uint8_t variant) {
        return (variant & 1)
            ? "We said the words on the road - quiet, no temple. The ring's real. So are we. Wanted you to hear it from me."
            : "I keep glancing at this ring for a reason. We bound ourselves out there. Happy. Terrified. Mostly happy.";
    }

    std::string GenericRevealDialogue(std::uint8_t variant) {
        return (variant & 1)
            ? "I came back different. Hard to name. Sit with it a moment - you'll see."
            : "Something changed on the road. I'm still sorting it. Thanks for asking instead of staring.";
    }

    std::string RevealTextFor(const PendingTalk& talk) {
        if (talk.kind == TalkKind::Marriage) {
            return MarriageRevealDialogue(talk.variant);
        }
        if (talk.kind == TalkKind::Generic) {
            return GenericRevealDialogue(talk.variant);
        }
        if (talk.kind == TalkKind::Hemomancy) {
            return HemomancyRevealDialogue(talk.variant);
        }
        if (talk.kind == TalkKind::Beastblood) {
            return BeastbloodRevealDialogue(talk.variant);
        }
        return RevealDialogue(talk.mutId, talk.variant);
    }

    void SanitizePendingTalks(Ledger& ledger) {
        auto isMarried = [&](const std::string& key) {
            for (const auto& [_, e] : ledger.bonds) {
                if ((e.a == key || e.b == key) && e.kind == RelKind::Married && e.locked) {
                    return true;
                }
            }
            return false;
        };
        for (auto& [key, st] : ledger.followers) {
            std::vector<PendingTalk> fixed;
            fixed.reserve(st.pendingTalks.size());
            for (auto& t : st.pendingTalks) {
                if (t.kind == TalkKind::Marriage && !isMarried(key)) {
                    // Bad migration used to turn cryptic scar/weapon hints into wedding vows.
                    // Rebuild from known muts so talk matches what actually landed.
                    if (!st.muts.empty()) {
                        for (auto id : st.muts) {
                            fixed.push_back(PendingTalk{ TalkKind::Mutation, id, t.variant });
                        }
                    } else {
                        fixed.push_back(PendingTalk{ TalkKind::Generic, MutId::None, t.variant });
                    }
                    continue;
                }
                if (t.kind == TalkKind::Mutation && t.mutId == MutId::None) {
                    fixed.push_back(PendingTalk{ TalkKind::Generic, MutId::None, t.variant });
                    continue;
                }
                if (t.kind == TalkKind::Generic && !st.muts.empty()) {
                    // Legacy hint placeholder — prefer concrete mut reveals.
                    for (auto id : st.muts) {
                        fixed.push_back(PendingTalk{ TalkKind::Mutation, id, t.variant });
                    }
                    continue;
                }
                fixed.push_back(t);
            }
            // De-dupe mut ids while preserving order.
            std::vector<PendingTalk> deduped;
            for (const auto& t : fixed) {
                if (t.kind == TalkKind::Mutation) {
                    bool seen = false;
                    for (const auto& d : deduped) {
                        if (d.kind == TalkKind::Mutation && d.mutId == t.mutId) {
                            seen = true;
                            break;
                        }
                    }
                    if (seen) {
                        continue;
                    }
                }
                deduped.push_back(t);
            }
            st.pendingTalks = std::move(deduped);
        }
    }

    std::string CrypticReportFragment(const std::vector<MutId>& applied) {
        if (applied.empty()) {
            return {};
        }
        // One vague line — never list ids.
        if (applied.size() == 1) {
            return "Someone came back changed.";
        }
        return "The party came back different.";
    }
}
