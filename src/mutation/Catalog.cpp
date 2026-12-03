#include "mutation/Catalog.h"

#include "mutation/CatalogData.h"
#include "mutation/Hemomancy.h"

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
        if (IsBodyMorphMut(a) && IsBodyMorphMut(b)) {
            return true;
        }
        auto vamp = [](MutId m) {
            return m == MutId::VampireReal || m == MutId::VampireCosmetic || m == MutId::PaleEyes ||
                   m == MutId::BloodThirst;
        };
        auto were = [](MutId m) { return m == MutId::WereReal || m == MutId::WereCosmetic; };
        if ((vamp(a) && were(b)) || (vamp(b) && were(a))) {
            return true;
        }
        // VampireReal/VampireCosmetic: same theme — coalesce on apply, do not conflict-block.
        if ((a == MutId::WereReal && b == MutId::WereCosmetic) || (b == MutId::WereReal && a == MutId::WereCosmetic)) {
            return true;
        }
        auto phobia = [](MutId m) {
            return m == MutId::PhobiaCaves || m == MutId::PhobiaFire || m == MutId::PhobiaFalmer ||
                   m == MutId::PhobiaUndead;
        };
        // Allow multiple phobias; zeal exclusive.
        if ((a == MutId::ZealDivine && b == MutId::ZealDaedra) || (b == MutId::ZealDivine && a == MutId::ZealDaedra)) {
            return true;
        }
        if ((a == MutId::DivineFavor && b == MutId::ZealDaedra) || (b == MutId::DivineFavor && a == MutId::ZealDaedra)) {
            return true;
        }
        // Wash-resist complexion muts are exclusive (one skin wash). Include VampireCosmetic
        // so legacy cosaves still block other washes before coalesce upgrades them to Real.
        auto washResist = [](MutId m) {
            return m == MutId::FelTouched || m == MutId::Frostbitten || m == MutId::DaedraTouched ||
                   m == MutId::VampireReal || m == MutId::VampireCosmetic;
        };
        if (washResist(a) && washResist(b)) {
            return true;
        }
        (void)phobia;
        return false;
    }

    bool ConflictsWithState(const FollowerState& s, MutId id) {
        for (auto m : s.muts) {
            if (m == id) {
                // Overlay muts may re-trigger to stack another unused texture.
                if (IsOverlayMut(id)) {
                    continue;
                }
                // Body morphs may re-trigger until intensity hits the 1.0 cap.
                if (IsBodyMorphMut(id) && s.bodyIntensity < 0.999f) {
                    continue;
                }
                return true;
            }
            if (Conflicts(m, id)) {
                return true;
            }
        }
        return false;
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
        const auto& tags = ctx.offerTags;
        for (const auto& def : MutationCatalog()) {
            if (def.hasSkillFamily && def.skillFamily != ctx.family) {
                continue;
            }
            if (ctx.tier < def.minTier) {
                continue;
            }
            if (ctx.success && !def.onSuccess) {
                continue;
            }
            if (!ctx.success && !def.onFail) {
                continue;
            }
            WeightEntry e{ def.id, def.weight, def.minTier, def.onSuccess, def.onFail, def.biasTag, def.biasMult };
            if (e.biasTag != Tag::None) {
                for (const auto& t : tags) {
                    if (TagFromString(t) == e.biasTag) {
                        e.weight *= e.biasMult;
                        break;
                    }
                }
            }
            if (!ctx.success && def.failWeightMult > 1.0f) {
                e.weight *= def.failWeightMult;
            }
            if (auto it = def.familyBias.find(ctx.family); it != def.familyBias.end()) {
                e.weight *= it->second;
            }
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
            return def->reveal[(variant & 1) != 0 ? 1 : 0];
        }
        return (variant & 1)
            ? "I came back different. Hard to name. Sit with it a moment - you'll see."
            : "Something changed on the road. I'm still sorting it. Thanks for asking instead of staring.";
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
