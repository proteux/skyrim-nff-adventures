#include "mutation/ScoreMods.h"

#include "mutation/Catalog.h"

namespace nffa::mutation {
    namespace {
        constexpr float kPhobiaFactor = 0.55f;  // a hard hit, not a block

        bool HasTag(const std::vector<std::string>& tags, const char* name) {
            for (const auto& t : tags) {
                if (TagFromString(t) == TagFromString(name)) {
                    return true;
                }
            }
            return false;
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

        auto bumpFam = [&](mission::Family f, float up, float downOther) {
            if (family == f) {
                m.powerMult *= up;
            } else {
                m.powerMult *= downOther;
            }
        };

        MutId phobia = MutId::None;
        for (auto id : state->muts) {
            const float before = m.powerMult;
            const bool refusedBefore = m.refuse;
            switch (id) {
            case MutId::ScarFace:
            case MutId::ScarBurn:
            case MutId::ScarClaw:
                m.powerMult *= 0.98f;
                break;
            case MutId::BodyMuscle:
                bumpFam(mission::Family::Combat, 1.08f, 1.0f);
                break;
            case MutId::BodyGaunt:
                m.powerMult *= 0.95f;
                break;
            case MutId::BodyHeavy:
                bumpFam(mission::Family::Stealth, 0.9f, 1.0f);
                break;
            case MutId::Limp:
                m.powerMult *= 0.92f;
                break;
            case MutId::MissingEye:
            case MutId::FalmerScarred:
                bumpFam(mission::Family::Stealth, 1.06f, 0.94f);
                break;
            case MutId::Insomnia:
                if (HasTag(offerTags, "nightlife")) {
                    m.powerMult *= 0.85f;
                }
                break;
            case MutId::BloodThirst:
                bumpFam(mission::Family::Combat, 1.06f, 1.0f);
                bumpFam(mission::Family::Social, 0.9f, 1.0f);
                break;
            case MutId::PhobiaCaves:
                if (HasTag(offerTags, "cave")) {
                    m.refuse = true;
                }
                break;
            case MutId::PhobiaFire:
                if (HasTag(offerTags, "fire")) {
                    m.refuse = true;
                }
                break;
            case MutId::PhobiaFalmer:
                if (HasTag(offerTags, "falmer")) {
                    m.refuse = true;
                }
                break;
            case MutId::PhobiaUndead:
                if (HasTag(offerTags, "undead")) {
                    m.refuse = true;
                }
                break;
            case MutId::ZealDivine:
                bumpFam(mission::Family::Social, 1.08f, 1.0f);
                break;
            case MutId::ZealDaedra:
                bumpFam(mission::Family::Arcane, 1.08f, 1.0f);
                bumpFam(mission::Family::Dig, 0.92f, 1.0f);
                break;
            case MutId::CursedTrophy:
                bumpFam(mission::Family::Combat, 1.12f, 0.92f);
                break;
            case MutId::SkillQuirkCombat:
                bumpFam(mission::Family::Combat, 1.1f, 1.0f);
                break;
            case MutId::SkillQuirkStealth:
                bumpFam(mission::Family::Stealth, 1.1f, 1.0f);
                break;
            case MutId::SkillQuirkArcane:
                bumpFam(mission::Family::Arcane, 1.1f, 1.0f);
                break;
            case MutId::SkillQuirkDig:
                bumpFam(mission::Family::Dig, 1.1f, 1.0f);
                break;
            case MutId::SkillQuirkSocial:
                bumpFam(mission::Family::Social, 1.1f, 1.0f);
                break;
            case MutId::VampireReal:
            case MutId::VampireCosmetic:
                if (HasTag(offerTags, "nightlife") || HasTag(offerTags, "undead")) {
                    m.powerMult *= 1.08f;
                }
                break;
            case MutId::WereCosmetic:
            case MutId::WereReal:
                bumpFam(mission::Family::Combat, 1.1f, 1.0f);
                if (HasTag(offerTags, "wilderness")) {
                    m.powerMult *= 1.08f;
                }
                break;
            case MutId::DraugrTouched:
                if (HasTag(offerTags, "undead")) {
                    m.powerMult *= 1.1f;
                }
                break;
            case MutId::Haunted:
                if (HasTag(offerTags, "undead")) {
                    m.powerMult *= 1.08f;
                }
                break;
            case MutId::DwemerScrap:
                bumpFam(mission::Family::Combat, 1.08f, 1.0f);
                if (HasTag(offerTags, "dwemer")) {
                    m.powerMult *= 1.05f;
                }
                break;
            case MutId::HagravenBargain:
                bumpFam(mission::Family::Arcane, 1.15f, 0.9f);
                bumpFam(mission::Family::Social, 0.85f, 1.0f);
                break;
            case MutId::Frostbitten:
                if (HasTag(offerTags, "frost")) {
                    m.powerMult *= 1.08f;
                }
                break;
            case MutId::FelTouched:
                if (HasTag(offerTags, "fire")) {
                    m.powerMult *= 1.08f;
                }
                break;
            case MutId::DaedraTouched:
                if (HasTag(offerTags, "daedra")) {
                    m.powerMult *= 1.08f;
                }
                break;
            case MutId::SprigganMark:
                if (HasTag(offerTags, "wilderness")) {
                    m.powerMult *= 1.08f;
                }
                break;
            case MutId::DivineFavor:
                bumpFam(mission::Family::Social, 1.10f, 1.0f);
                break;
            case MutId::ArcaneAttuned:
                bumpFam(mission::Family::Arcane, 1.10f, 1.0f);
                break;
            case MutId::BattleHardened:
                bumpFam(mission::Family::Combat, 1.10f, 1.0f);
                break;
            case MutId::ShadowSoft:
                bumpFam(mission::Family::Stealth, 1.10f, 1.0f);
                break;
            case MutId::LuckyCharm:
                bumpFam(mission::Family::Dig, 1.08f, 1.0f);
                break;
            case MutId::Woodswalker:
                if (HasTag(offerTags, "wilderness")) {
                    m.powerMult *= 1.10f;
                }
                break;
            default:
                break;
            }
            if (m.refuse && !refusedBefore) {
                phobia = id;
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
