#include "mutation/Catalog.h"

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
        if (lower == "daedra") return Tag::Daedra;
        if (lower == "divine") return Tag::Divine;
        return Tag::None;
    }

    bool Conflicts(MutId a, MutId b) {
        if (a == b) {
            return true;
        }
        auto body = [](MutId m) {
            return m == MutId::BodyHeavy || m == MutId::BodyGaunt || m == MutId::BodyMuscle;
        };
        if (body(a) && body(b)) {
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
        if ((a == MutId::VampireReal && b == MutId::VampireCosmetic) ||
            (b == MutId::VampireReal && a == MutId::VampireCosmetic)) {
            return true;
        }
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
        (void)phobia;
        return false;
    }

    bool ConflictsWithState(const FollowerState& s, MutId id) {
        for (auto m : s.muts) {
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
        std::vector<WeightEntry> w;

        auto add = [&](MutId id, float weight, int minTier, bool okS, bool okF, Tag tag = Tag::None, float bias = 2.f) {
            w.push_back({ id, weight, minTier, okS, okF, tag, bias });
        };

        // Common light marks — most of what you actually see.
        add(MutId::ScarFace, 4.0f, 1, true, true);
        add(MutId::ScarBurn, 2.5f, 1, false, true, Tag::Fire, 3.f);
        add(MutId::ScarClaw, 2.5f, 1, false, true, Tag::Wilderness, 2.5f);
        add(MutId::HairShift, 3.0f, 1, true, true);
        add(MutId::BodyHeavy, 1.0f, 1, true, true);
        add(MutId::BodyGaunt, 1.0f, 1, false, true);
        add(MutId::BodyMuscle, 1.2f, 2, true, false);
        add(MutId::TattooBrand, 0.6f, 2, true, true);
        add(MutId::TattooRitual, 0.25f, 3, true, true, Tag::Daedra, 3.f);
        add(MutId::MissingEye, 0.3f, 3, false, true);
        add(MutId::Limp, 0.9f, 2, false, true);

        // Vices — lasting habits; keep uncommon.
        add(MutId::SkoomaHabit, 0.35f, 2, true, true, Tag::Nightlife, 2.5f);
        add(MutId::AlcoholHabit, 0.55f, 1, true, true);
        add(MutId::GamblingItch, 0.45f, 2, true, true);
        add(MutId::Insomnia, 0.5f, 2, false, true);
        add(MutId::BloodThirst, 0.25f, 3, true, true, Tag::Undead, 3.f);
        add(MutId::PhobiaCaves, 0.9f, 1, false, true, Tag::Cave, 3.f);
        add(MutId::PhobiaFire, 0.8f, 1, false, true, Tag::Fire, 3.f);
        add(MutId::PhobiaFalmer, 0.7f, 2, false, true, Tag::Falmer, 4.f);
        add(MutId::PhobiaUndead, 0.7f, 2, false, true, Tag::Undead, 4.f);
        add(MutId::ZealDivine, 0.3f, 2, true, false, Tag::Divine, 3.f);
        add(MutId::ZealDaedra, 0.3f, 3, true, true, Tag::Daedra, 3.f);

        // Gear / skills — success favors trophies.
        add(MutId::TrophyWeapon, 2.5f, 1, true, false);
        add(MutId::DamagedKit, 2.0f, 1, false, true);
        add(MutId::CursedTrophy, 0.35f, 3, true, true, Tag::Daedra, 2.5f);
        add(SkillQuirkFor(ctx.family), 2.0f, 1, true, false);

        // Rare themes — once-in-a-campaign territory.
        add(MutId::PaleEyes, 0.2f, 3, true, true, Tag::Undead, 2.f);
        add(MutId::WereCosmetic, 0.12f, 3, true, true, Tag::Wilderness, 3.f);
        add(MutId::VampireCosmetic, 0.12f, 4, true, true, Tag::Undead, 3.f);
        add(MutId::VampireReal, 0.04f, 5, true, true, Tag::Undead, 4.f);
        add(MutId::WereReal, 0.03f, 5, true, true, Tag::Wilderness, 4.f);
        add(MutId::DraugrTouched, 0.18f, 3, true, true, Tag::Undead, 3.f);
        add(MutId::FalmerScarred, 0.22f, 3, false, true, Tag::Falmer, 4.f);
        add(MutId::DwemerScrap, 0.4f, 3, true, false, Tag::Dwemer, 4.f);
        add(MutId::HagravenBargain, 0.1f, 4, true, true, Tag::Daedra, 2.f);
        add(MutId::Frostbitten, 0.55f, 2, false, true, Tag::Wilderness, 2.f);
        add(MutId::SprigganMark, 0.15f, 3, true, true, Tag::Wilderness, 3.f);

        // Success-leaning boons — uncommon; family/tag bias.
        add(MutId::DivineFavor, 0.5f, 2, true, false, Tag::Divine, 3.f);
        add(MutId::ArcaneAttuned, 0.45f, 2, true, false);
        add(MutId::BattleHardened, 1.0f, 2, true, false);
        add(MutId::ShadowSoft, 0.45f, 2, true, false, Tag::Nightlife, 2.5f);
        add(MutId::LuckyCharm, 0.9f, 2, true, false);
        add(MutId::Woodswalker, 0.4f, 2, true, false, Tag::Wilderness, 3.f);

        // Filter by success/fail + tier; apply tag bias.
        std::vector<std::string> tags = ctx.offerTags;
        std::vector<WeightEntry> out;
        for (auto e : w) {
            if (ctx.tier < e.minTier) {
                continue;
            }
            if (ctx.success && !e.onSuccess) {
                continue;
            }
            if (!ctx.success && !e.onFail) {
                continue;
            }
            if (e.biasTag != Tag::None) {
                for (const auto& t : tags) {
                    if (TagFromString(t) == e.biasTag) {
                        e.weight *= e.biasMult;
                        break;
                    }
                }
            }
            // Failures: bump injury-like weights slightly.
            if (!ctx.success &&
                (e.id == MutId::ScarFace || e.id == MutId::ScarBurn || e.id == MutId::ScarClaw || e.id == MutId::Limp ||
                    e.id == MutId::DamagedKit)) {
                e.weight *= 1.4f;
            }
            // Family bias for boons.
            if (e.id == MutId::BattleHardened && ctx.family == mission::Family::Combat) {
                e.weight *= 2.5f;
            } else if (e.id == MutId::ArcaneAttuned && ctx.family == mission::Family::Arcane) {
                e.weight *= 2.5f;
            } else if (e.id == MutId::LuckyCharm && ctx.family == mission::Family::Dig) {
                e.weight *= 2.5f;
            } else if (e.id == MutId::ShadowSoft && ctx.family == mission::Family::Stealth) {
                e.weight *= 2.0f;
            }
            out.push_back(e);
        }
        return out;
    }

    std::string CrypticHint(MutId id) {
        switch (id) {
        case MutId::HairShift: return "Their hair isn't quite how you remember it.";
        case MutId::ScarFace: return "A new line crosses their face.";
        case MutId::ScarBurn: return "The skin still smells faintly of smoke.";
        case MutId::ScarClaw: return "Something clawed them - and left a mark.";
        case MutId::BodyHeavy: return "They've put on weight since you last looked.";
        case MutId::BodyGaunt: return "Their cheeks are thinner. The road was hard.";
        case MutId::BodyMuscle: return "There's new muscle under the armor.";
        case MutId::PaleEyes: return "Their eyes catch the light strangely.";
        case MutId::WereCosmetic: return "There's a wildness in how they hold themselves.";
        case MutId::TattooBrand: return "Fresh ink - or a brand - peeks from the collar.";
        case MutId::TattooRitual: return "Ritual marks crawl along their skin.";
        case MutId::MissingEye: return "They keep turning their good side toward you.";
        case MutId::Limp: return "They favor one leg now.";
        case MutId::SkoomaHabit: return "Their hands tremble until they find a bottle.";
        case MutId::AlcoholHabit: return "You catch the sour sweet of mead on their breath.";
        case MutId::GamblingItch: return "They're already talking about the next wager.";
        case MutId::Insomnia: return "Dark circles. They say the night won't let them rest.";
        case MutId::BloodThirst: return "They glance too long at a cut on your hand.";
        case MutId::PhobiaCaves: return "They stiffen at the mention of closed stone.";
        case MutId::PhobiaFire: return "They flinch when the hearth pops.";
        case MutId::PhobiaFalmer: return "Say \"Falmer\" and watch their jaw lock.";
        case MutId::PhobiaUndead: return "Barrows make them quieter than usual.";
        case MutId::ZealDivine: return "They mutter a prayer under their breath.";
        case MutId::ZealDaedra: return "A Daedric name slips out like a habit.";
        case MutId::TrophyWeapon: return "They're carrying something that wasn't theirs before.";
        case MutId::DamagedKit: return "Their kit looks worse for wear.";
        case MutId::CursedTrophy: return "The new blade hums wrong in the quiet.";
        case MutId::SkillQuirkCombat: return "They move like the fight taught them something.";
        case MutId::SkillQuirkStealth: return "You almost don't hear them approach.";
        case MutId::SkillQuirkArcane: return "Sparks linger at their fingertips.";
        case MutId::SkillQuirkDig: return "Dust of old ruins still sits in the seams of their gear.";
        case MutId::SkillQuirkSocial: return "Their tongue's sharper - or kinder - than before.";
        case MutId::VampireReal: return "The sun doesn't sit well on them anymore.";
        case MutId::VampireCosmetic: return "Pale. Hungrier somehow.";
        case MutId::WereReal: return "On bad nights, they ask to be left alone.";
        case MutId::DraugrTouched: return "Their voice sounds like it came from a barrow.";
        case MutId::FalmerScarred: return "One eye doesn't track the light the same.";
        case MutId::DwemerScrap: return "Brass and oil - a scavenged weapon from the deep.";
        case MutId::HagravenBargain: return "Power, yes. But something was traded away.";
        case MutId::Frostbitten: return "Fingers still bluish at the tips.";
        case MutId::SprigganMark: return "Bark-like mottling along the forearm.";
        case MutId::DivineFavor: return "There's a quiet light about them - like a blessing that stuck.";
        case MutId::ArcaneAttuned: return "Sparks answer them a little too eagerly now.";
        case MutId::BattleHardened: return "They stand like the fight never quite left them.";
        case MutId::ShadowSoft: return "Edges go soft around them when they want them to.";
        case MutId::LuckyCharm: return "They keep touching something in their pocket - a finder's habit.";
        case MutId::Woodswalker: return "Leaves and trail-dust seem to cling to them kindly.";
        default: return "Something's different.";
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
