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

    std::string RevealDialogue(MutId id, std::uint8_t variant) {
        const bool b = (variant & 1) != 0;
        switch (id) {
        case MutId::HairShift:
            return b ? "I know - the hair. Cut it on the road when it kept catching on my helm. Still getting used to the mirror."
                     : "Don't stare. I changed the cut while we were out. Felt like shedding an old skin.";
        case MutId::ScarFace:
            return b ? "This line on my face? Blade got through. Healed crooked. I'll wear it - proof I walked out."
                     : "Yeah, that's new. Caught a hit I shouldn't have. Hurts less when I stop poking it.";
        case MutId::ScarBurn:
            return b ? "The burn still itches when the hearth kicks. Fire got closer than I like to admit. I'm careful around open flame now."
                     : "Smoke scent clings to the skin. We were in it too long. I flinch at sparks - can't help it.";
        case MutId::ScarClaw:
            return b ? "Something with claws decided I was dinner. I disagreed. The marks stay as a reminder to watch the brush."
                     : "Beast left its signature. Deep enough to remember every time weather turns.";
        case MutId::BodyHeavy:
            return b ? "I've put weight on - good meals when we could get them, and less marching than I pretended. Armor's snugger."
                     : "Don't need to say it. Softened up a bit on the road. Still swing fine. Just... fuller.";
        case MutId::BodyGaunt:
            return b ? "Rations ran thin. Sleep ran thinner. I know I look hollow - I'm eating again. Give it time."
                     : "The road chewed me down. Cheeks, belts, all of it. I'm not proud, but I'm here.";
        case MutId::BodyMuscle:
            return b ? "Hauling, fighting, climbing - it stacked on. Feel stronger in the shoulders. Kit sits different."
                     : "Worked hard out there. Muscle followed. Not showing off - just saying the gear fits tighter across the chest.";
        case MutId::PaleEyes:
            return b ? "Light hits my eyes wrong now. People notice. I notice. Came on after that dark stretch - hasn't left."
                     : "Something in the dark stuck behind my eyes. Pale catch in the lamp. Still see fine. Looks cursed, I know.";
        case MutId::WereCosmetic:
            return b ? "I carry myself different - shoulders higher, scent sharper. No full moon story. Just a wildness that won't shake off."
                     : "There's a restlessness under the skin. Howl's a joke until you feel it in your bones. I'm managing.";
        case MutId::TattooBrand:
            return b ? "Ink - or a brand, hard to tell. Got it when the night ran strange. It's mine now. Means I walked through."
                     : "Fresh mark under the collar. Didn't plan it. Won't scrape it off either.";
        case MutId::TattooRitual:
            return b ? "Ritual lines. Someone's idea of a bargain. They crawl a little when I dream. Daytime I'm myself."
                     : "These marks weren't decorative. Rite on the road. Power hummed once. Now they're just skin that remembers.";
        case MutId::MissingEye:
            return b ? "Lost the eye. Patch helps. Depth's a liar now - keep me on your good side in a scrap."
                     : "One eye's gone. I turn so you don't have to look at it. Still shoot. Still watch the door.";
        case MutId::Limp:
            return b ? "Leg took a bad hit. Healer said walk on it. So I limp. Slow on stairs - not soft in a fight."
                     : "I favor this side now. Won't ask you to wait. Just don't make me sprint for fun.";
        case MutId::SkoomaHabit:
            return b ? "I need skooma more than I want to say. Hands shake without it. If you've got a bottle - I'm not proud."
                     : "The road put sugar-glass in my veins. I can work without it. I don't want to. Ask soft if you can spare any.";
        case MutId::AlcoholHabit:
            return b ? "Mead takes the edge off. Without it the nights get loud. Spare drink keeps me civil."
                     : "I've been leaning on the bottle. Not falling-down drunk - just... needing it. You'll smell it. Sorry.";
        case MutId::GamblingItch:
            return b ? "Every quiet stretch turns into odds in my head. Next wager, next toss. I'll try not to bet the haul."
                     : "Can't sit still without thinking about a stake. Luck felt close out there. Still chasing it.";
        case MutId::Insomnia:
            return b ? "Sleep won't take me. Circles under the eyes aren't fashion. If I'm short, that's why."
                     : "Nights stretch. I hear every board creak. Exhausted and wide awake - charming combination.";
        case MutId::BloodThirst:
            return b ? "Cuts draw my eye too long. Hunger that isn't food. I'm keeping it leashed. Tell me if I stare."
                     : "Something in me wants red. I haven't acted on it. Don't leave me alone with open wounds and no warning.";
        case MutId::PhobiaCaves:
            return b ? "Closed stone makes my chest lock. Caves, crypts - I'll go if I must. Don't expect me cheerful about it."
                     : "Mention a deep tunnel and my jaw sets. We spent too long underground. Air and sky first, always.";
        case MutId::PhobiaFire:
            return b ? "Hearth pops and I jump. Fire did real work on us. I'll hold a torch. Just... don't surprise me with flame."
                     : "Open fire sits wrong now. Useful, necessary, hated. Keep the campfire small when I'm near.";
        case MutId::PhobiaFalmer:
            return b ? "Falmer. Even the word. I freeze. Blind or not, I hear them in quiet halls. Warn me before that country."
                     : "We brushed their dark. I still feel fingers that aren't there. Don't send me ahead into falmer ground.";
        case MutId::PhobiaUndead:
            return b ? "Barrows hush me. Draugr voices stick. I'll fight undead - after a breath, and not alone if I can help it."
                     : "Dead that walk make my tongue dry. Crypts first, courage second. Stay close if we go that way.";
        case MutId::ZealDivine:
            return b ? "I've been praying without meaning to. Divine names on the breath. Comfort, not a sermon - unless you ask."
                     : "A blessing caught and stayed. I mutter thanks at dawn. Laugh if you want. It steadies me.";
        case MutId::ZealDaedra:
            return b ? "A Daedric name slips out when I'm tired. Not a cult story - a habit from dark help we took. Watching myself."
                     : "I bargained tone with something that isn't Aedra. Words stick. Pull me up if I sound like a shrine.";
        case MutId::TrophyWeapon:
            return b ? "This blade wasn't mine when we left. Owner doesn't need it. Balance is good. I'll keep it honest."
                     : "Picked up a weapon off the field. Trophy, maybe. Tool, definitely. Don't ask whose blood first.";
        case MutId::DamagedKit:
            return b ? "Kit's chewed up - straps, plates, the lot. Fought hard, packed light coming home. Need repairs before the next send."
                     : "Look at the gear. Road won a few rounds. Still serviceable. Barely.";
        case MutId::CursedTrophy:
            return b ? "New blade hums wrong in quiet rooms. Sharp, hungry, not entirely mine. I sleep with it sheathed."
                     : "Took a prize that whispers. Power's real. So is the unease. Tell me if it changes how I stand.";
        case MutId::SkillQuirkCombat:
            return b ? "Fight taught me something - timing, footwork. I move like the scrap never ended. Useful. A little loud in taverns."
                     : "I came back sharper in a brawl. Muscle memory got rewritten. Spar me sometime - you'll see.";
        case MutId::SkillQuirkStealth:
            return b ? "I learned to go quiet. Soft boots, softer breath. Catch myself vanishing in doorways. Handy for scouting."
                     : "Noise got expensive out there. I step light now. Wave if you lose me in a crowd.";
        case MutId::SkillQuirkArcane:
            return b ? "Sparks answer quicker. Fingertips tingle near foci. Not a master - just tuned tighter after what we touched."
                     : "Magic left a residue. Cantrips come easier. Don't flinch if a spark jumps when I'm mad.";
        case MutId::SkillQuirkDig:
            return b ? "Ruin dust in every seam. I read stone better - seams, traps, old work. Dig sites feel like home now."
                     : "We lived in rubble. I know Dwemer joints and barrow packing by feel. Useful if you keep sending me down.";
        case MutId::SkillQuirkSocial:
            return b ? "Tongue got sharper - or kinder, depending who you ask. Talk opened doors steel wouldn't. Still calibrating."
                     : "I practiced people like a skill. Smiles, threats, bargains. Comes out automatic. Say if it's too much.";
        case MutId::VampireReal:
            return b ? "Sun sits wrong on me. Thirst is real. I won't dress it up. Keep me shaded and fed, and I stay your ally."
                     : "It's in the blood now - not a story. Daylight burns patience. Night feels honest. Trust me carefully.";
        case MutId::VampireCosmetic:
            return b ? "Pale, hungrier look. Not the full curse - echo of it. Mirrors are unkind. Appetite's... pointed."
                     : "Something vampiric brushed me and left makeup on the soul. I pass for mortal. Barely.";
        case MutId::WereReal:
            return b ? "Bad nights I need space. Moon pulls hard. Chains and distance beat surprises. I'll warn you when it's close."
                     : "The change is real. I come back to myself after. Don't corner me on those nights.";
        case MutId::DraugrTouched:
            return b ? "Voice sounds barrow-deep even to me. Cold in the throat. Words come out older than they should."
                     : "Crypt air stuck in my chest. I speak and hear stone. Still me - just echoing.";
        case MutId::FalmerScarred:
            return b ? "One eye doesn't track light the same - falmer gift. Depth lies. I'll call distances twice."
                     : "Blind ones marked me. Vision's skewed on that side. Keep threats on the good eye.";
        case MutId::DwemerScrap:
            return b ? "Brass and oil - scavenged deep work. Weapon's ugly and precise. Dwemer don't waste edges."
                     : "Pulled scrap from the gears. It cuts. Hums like a machine dreaming. Better in my hand than theirs.";
        case MutId::HagravenBargain:
            return b ? "Power, yes. Something got traded - warmth, maybe a piece of luck. I don't regret walking out. I do notice the hole."
                     : "Hagraven terms. Gift with teeth. Stronger, emptier. Ask before you envy it.";
        case MutId::Frostbitten:
            return b ? "Fingers stay bluish. Cold nested in them. Fine for gripping steel. Bad for delicate work."
                     : "Frostbite that wouldn't leave. Tips numb, then stabbing. Gloves help. Fire helps more.";
        case MutId::SprigganMark:
            return b ? "Bark mottling on the arm. Grove left a signature. Itches before rain. Animals watch me longer."
                     : "Spriggan touch under the skin. Greenish when light's kind. Nature's not done with me.";
        case MutId::DivineFavor:
            return b ? "Quiet light sticks to me - a blessing that didn't fade. Wounds close a hair faster. I try to deserve it."
                     : "Divines left a fingerprint. Calm in the chest when things go loud. Not invincible. Just held.";
        case MutId::ArcaneAttuned:
            return b ? "Sparks answer too eagerly. Magicka feels close to the skin. Good for casting. Bad for wet powder nearby."
                     : "Attuned - that's the word. Arcane currents tug when I focus. Useful. A little showy.";
        case MutId::BattleHardened:
            return b ? "Fight never quite left my stance. Sleep in armor habits. I'll soften in town. Eventually."
                     : "Hardened. Less flinch, more forward. Tavern jokes bounce off. That's the cost.";
        case MutId::ShadowSoft:
            return b ? "Edges go soft when I want them to. Shadows like me better. Don't startle when I vanish mid-hall."
                     : "Night taught me to blur. Stepping into dark feels like a door. I'll use it for us - not on you.";
        case MutId::LuckyCharm:
            return b ? "Keep touching this charm in my pocket. Finder's habit. Luck's followed since. Knock wood anyway."
                     : "Pocket piece from the dig. Dumb superstition until the traps missed. I'm keeping it.";
        case MutId::Woodswalker:
            return b ? "Trail-dust and leaves cling kindly. Woods open for me. Cities feel louder. I'll scout green places first."
                     : "Wild paths like my step now. Less snap underfoot. Call me when the map turns to trees.";
        default:
            return b ? "I came back different. Hard to name. Sit with it a moment - you'll see."
                     : "Something changed on the road. I'm still sorting it. Thanks for asking instead of staring.";
        }
    }

    const char* MarriageCrypticHint() { return "They keep glancing at a new ring."; }

    MutId MutIdFromCrypticHint(std::string_view hint) {
        if (hint.empty()) {
            return MutId::None;
        }
        for (std::uint16_t i = 1; i < static_cast<std::uint16_t>(MutId::Count); ++i) {
            const auto id = static_cast<MutId>(i);
            if (CrypticHint(id) == hint) {
                return id;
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
