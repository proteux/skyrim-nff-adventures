#!/usr/bin/env python3
"""One-shot generator for data/SKSE/Plugins/NFFAdventures/mutations.json."""
from __future__ import annotations

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "data" / "SKSE" / "Plugins" / "NFFAdventures" / "mutations.json"

CRYPTIC = {
    "HairShift": "Their hair isn't quite how you remember it.",
    "ScarFace": "A new line crosses their face.",
    "ScarBurn": "The skin still smells faintly of smoke.",
    "ScarClaw": "Something clawed them - and left a mark.",
    "BodyHeavy": "They've put on weight since you last looked.",
    "BodyGaunt": "Their cheeks are thinner. The road was hard.",
    "BodyMuscle": "There's new muscle under the armor.",
    "PaleEyes": "Their eyes catch the light strangely.",
    "WereCosmetic": "There's a wildness in how they hold themselves.",
    "TattooBrand": "Fresh ink - or a brand - peeks from the collar.",
    "TattooRitual": "Ritual marks crawl along their skin.",
    "MissingEye": "They keep turning their good side toward you.",
    "Limp": "They favor one leg now.",
    "SkoomaHabit": "Their hands tremble until they find a bottle.",
    "AlcoholHabit": "You catch the sour sweet of mead on their breath.",
    "GamblingItch": "They're already talking about the next wager.",
    "Insomnia": "Dark circles. They say the night won't let them rest.",
    "BloodThirst": "They glance too long at a cut on your hand.",
    "PhobiaCaves": "They stiffen at the mention of closed stone.",
    "PhobiaFire": "They flinch when the hearth pops.",
    "PhobiaFalmer": 'Say "Falmer" and watch their jaw lock.',
    "PhobiaUndead": "Barrows make them quieter than usual.",
    "ZealDivine": "They mutter a prayer under their breath.",
    "ZealDaedra": "A Daedric name slips out like a habit.",
    "TrophyWeapon": "They're carrying something that wasn't theirs before.",
    "DamagedKit": "Their kit looks worse for wear.",
    "CursedTrophy": "The new blade hums wrong in the quiet.",
    "SkillQuirkCombat": "They move like the fight taught them something.",
    "SkillQuirkStealth": "You almost don't hear them approach.",
    "SkillQuirkArcane": "Sparks linger at their fingertips.",
    "SkillQuirkDig": "Dust of old ruins still sits in the seams of their gear.",
    "SkillQuirkSocial": "Their tongue's sharper - or kinder - than before.",
    "VampireReal": "The sun doesn't sit well on them anymore.",
    "VampireCosmetic": "Pale. Hungrier somehow.",
    "WereReal": "On bad nights, they ask to be left alone.",
    "DraugrTouched": "Their voice sounds like it came from a barrow.",
    "FalmerScarred": "One eye doesn't track the light the same.",
    "DwemerScrap": "Brass and oil - a scavenged weapon from the deep.",
    "HagravenBargain": "Power, yes. But something was traded away.",
    "Frostbitten": "Fingers still bluish at the tips.",
    "SprigganMark": "Bark-like mottling along the forearm.",
    "Haunted": "Light passes through them a little too easily.",
    "DivineFavor": "There's a quiet light about them - like a blessing that stuck.",
    "ArcaneAttuned": "Sparks answer them a little too eagerly now.",
    "BattleHardened": "They stand like the fight never quite left them.",
    "ShadowSoft": "Edges go soft around them when they want them to.",
    "LuckyCharm": "They keep touching something in their pocket - a finder's habit.",
    "Woodswalker": "Leaves and trail-dust seem to cling to them kindly.",
}

REVEAL = {
    "HairShift": [
        "I know - the hair. Cut it on the road when it kept catching on my helm. Still getting used to the mirror.",
        "Don't stare. I changed the cut while we were out. Felt like shedding an old skin.",
    ],
    "ScarFace": [
        "This line on my face? Blade got through. Healed crooked. I'll wear it - proof I walked out.",
        "Yeah, that's new. Caught a hit I shouldn't have. Hurts less when I stop poking it.",
    ],
    "ScarBurn": [
        "The burn still itches when the hearth kicks. Fire got closer than I like to admit. I'm careful around open flame now.",
        "Smoke scent clings to the skin. We were in it too long. I flinch at sparks - can't help it.",
    ],
    "ScarClaw": [
        "Something with claws decided I was dinner. I disagreed. The marks stay as a reminder to watch the brush.",
        "Beast left its signature. Deep enough to remember every time weather turns.",
    ],
    "BodyHeavy": [
        "I've put weight on - good meals when we could get them, and less marching than I pretended. Armor's snugger.",
        "Don't need to say it. Softened up a bit on the road. Still swing fine. Just... fuller.",
    ],
    "BodyGaunt": [
        "Rations ran thin. Sleep ran thinner. I know I look hollow - I'm eating again. Give it time.",
        "The road chewed me down. Cheeks, belts, all of it. I'm not proud, but I'm here.",
    ],
    "BodyMuscle": [
        "Hauling, fighting, climbing - it stacked on. Feel stronger in the shoulders. Kit sits different.",
        "Worked hard out there. Muscle followed. Not showing off - just saying the gear fits tighter across the chest.",
    ],
    "PaleEyes": [
        "Light hits my eyes wrong now. People notice. I notice. Came on after that dark stretch - hasn't left.",
        "Something in the dark stuck behind my eyes. Pale catch in the lamp. Still see fine. Looks cursed, I know.",
    ],
    "WereCosmetic": [
        "I carry myself different - shoulders higher, scent sharper. No full moon story. Just a wildness that won't shake off.",
        "There's a restlessness under the skin. Howl's a joke until you feel it in your bones. I'm managing.",
    ],
    "TattooBrand": [
        "Ink - or a brand, hard to tell. Got it when the night ran strange. It's mine now. Means I walked through.",
        "Fresh mark under the collar. Didn't plan it. Won't scrape it off either.",
    ],
    "TattooRitual": [
        "Ritual lines. Someone's idea of a bargain. They crawl a little when I dream. Daytime I'm myself.",
        "These marks weren't decorative. Rite on the road. Power hummed once. Now they're just skin that remembers.",
    ],
    "MissingEye": [
        "Lost the eye. Patch helps. Depth's a liar now - keep me on your good side in a scrap.",
        "One eye's gone. I turn so you don't have to look at it. Still shoot. Still watch the door.",
    ],
    "Limp": [
        "Leg took a bad hit. Healer said walk on it. So I limp. Slow on stairs - not soft in a fight.",
        "I favor this side now. Won't ask you to wait. Just don't make me sprint for fun.",
    ],
    "SkoomaHabit": [
        "I need skooma more than I want to say. Hands shake without it. If you've got a bottle - I'm not proud.",
        "The road put sugar-glass in my veins. I can work without it. I don't want to. Ask soft if you can spare any.",
    ],
    "AlcoholHabit": [
        "Mead takes the edge off. Without it the nights get loud. Spare drink keeps me civil.",
        "I've been leaning on the bottle. Not falling-down drunk - just... needing it. You'll smell it. Sorry.",
    ],
    "GamblingItch": [
        "Every quiet stretch turns into odds in my head. Next wager, next toss. I'll try not to bet the haul.",
        "Can't sit still without thinking about a stake. Luck felt close out there. Still chasing it.",
    ],
    "Insomnia": [
        "Sleep won't take me. Circles under the eyes aren't fashion. If I'm short, that's why.",
        "Nights stretch. I hear every board creak. Exhausted and wide awake - charming combination.",
    ],
    "BloodThirst": [
        "Cuts draw my eye too long. Hunger that isn't food. I'm keeping it leashed. Tell me if I stare.",
        "Something in me wants red. I haven't acted on it. Don't leave me alone with open wounds and no warning.",
    ],
    "PhobiaCaves": [
        "Closed stone makes my chest lock. Caves, crypts - I'll go if I must. Don't expect me cheerful about it.",
        "Mention a deep tunnel and my jaw sets. We spent too long underground. Air and sky first, always.",
    ],
    "PhobiaFire": [
        "Hearth pops and I jump. Fire did real work on us. I'll hold a torch. Just... don't surprise me with flame.",
        "Open fire sits wrong now. Useful, necessary, hated. Keep the campfire small when I'm near.",
    ],
    "PhobiaFalmer": [
        "Falmer. Even the word. I freeze. Blind or not, I hear them in quiet halls. Warn me before that country.",
        "We brushed their dark. I still feel fingers that aren't there. Don't send me ahead into falmer ground.",
    ],
    "PhobiaUndead": [
        "Barrows hush me. Draugr voices stick. I'll fight undead - after a breath, and not alone if I can help it.",
        "Dead that walk make my tongue dry. Crypts first, courage second. Stay close if we go that way.",
    ],
    "ZealDivine": [
        "I've been praying without meaning to. Divine names on the breath. Comfort, not a sermon - unless you ask.",
        "A blessing caught and stayed. I mutter thanks at dawn. Laugh if you want. It steadies me.",
    ],
    "ZealDaedra": [
        "A Daedric name slips out when I'm tired. Not a cult story - a habit from dark help we took. Watching myself.",
        "I bargained tone with something that isn't Aedra. Words stick. Pull me up if I sound like a shrine.",
    ],
    "TrophyWeapon": [
        "This blade wasn't mine when we left. Owner doesn't need it. Balance is good. I'll keep it honest.",
        "Picked up a weapon off the field. Trophy, maybe. Tool, definitely. Don't ask whose blood first.",
    ],
    "DamagedKit": [
        "Kit's chewed up - straps, plates, the lot. Fought hard, packed light coming home. Need repairs before the next send.",
        "Look at the gear. Road won a few rounds. Still serviceable. Barely.",
    ],
    "CursedTrophy": [
        "New blade hums wrong in quiet rooms. Sharp, hungry, not entirely mine. I sleep with it sheathed.",
        "Took a prize that whispers. Power's real. So is the unease. Tell me if it changes how I stand.",
    ],
    "SkillQuirkCombat": [
        "Fight taught me something - timing, footwork. I move like the scrap never ended. Useful. A little loud in taverns.",
        "I came back sharper in a brawl. Muscle memory got rewritten. Spar me sometime - you'll see.",
    ],
    "SkillQuirkStealth": [
        "I learned to go quiet. Soft boots, softer breath. Catch myself vanishing in doorways. Handy for scouting.",
        "Noise got expensive out there. I step light now. Wave if you lose me in a crowd.",
    ],
    "SkillQuirkArcane": [
        "Sparks answer quicker. Fingertips tingle near foci. Not a master - just tuned tighter after what we touched.",
        "Magic left a residue. Cantrips come easier. Don't flinch if a spark jumps when I'm mad.",
    ],
    "SkillQuirkDig": [
        "Ruin dust in every seam. I read stone better - seams, traps, old work. Dig sites feel like home now.",
        "We lived in rubble. I know Dwemer joints and barrow packing by feel. Useful if you keep sending me down.",
    ],
    "SkillQuirkSocial": [
        "Tongue got sharper - or kinder, depending who you ask. Talk opened doors steel wouldn't. Still calibrating.",
        "I practiced people like a skill. Smiles, threats, bargains. Comes out automatic. Say if it's too much.",
    ],
    "VampireReal": [
        "Sun sits wrong on me. Thirst is real. I won't dress it up. Keep me shaded and fed, and I stay your ally.",
        "It's in the blood now - not a story. Daylight burns patience. Night feels honest. Trust me carefully.",
    ],
    "VampireCosmetic": [
        "Pale, hungrier look. Not the full curse - echo of it. Mirrors are unkind. Appetite's... pointed.",
        "Something vampiric brushed me and left makeup on the soul. I pass for mortal. Barely.",
    ],
    "WereReal": [
        "Bad nights I need space. Moon pulls hard. Chains and distance beat surprises. I'll warn you when it's close.",
        "The change is real. I come back to myself after. Don't corner me on those nights.",
    ],
    "DraugrTouched": [
        "Voice sounds barrow-deep even to me. Cold in the throat. Words come out older than they should.",
        "Crypt air stuck in my chest. I speak and hear stone. Still me - just echoing.",
    ],
    "FalmerScarred": [
        "One eye doesn't track light the same - falmer gift. Depth lies. I'll call distances twice.",
        "Blind ones marked me. Vision's skewed on that side. Keep threats on the good eye.",
    ],
    "DwemerScrap": [
        "Brass and oil - scavenged deep work. Weapon's ugly and precise. Dwemer don't waste edges.",
        "Pulled scrap from the gears. It cuts. Hums like a machine dreaming. Better in my hand than theirs.",
    ],
    "HagravenBargain": [
        "Power, yes. Something got traded - warmth, maybe a piece of luck. I don't regret walking out. I do notice the hole.",
        "Hagraven terms. Gift with teeth. Stronger, emptier. Ask before you envy it.",
    ],
    "Frostbitten": [
        "Fingers stay bluish. Cold nested in them. Fine for gripping steel. Bad for delicate work.",
        "Frostbite that wouldn't leave. Tips numb, then stabbing. Gloves help. Fire helps more.",
    ],
    "SprigganMark": [
        "Bark mottling on the arm. Grove left a signature. Itches before rain. Animals watch me longer.",
        "Spriggan touch under the skin. Greenish when light's kind. Nature's not done with me.",
    ],
    "Haunted": [
        "Something of the dead clung on. I look solid enough until the light hits me wrong - then you can see through. Not all the way. Just... enough.",
        "I came back thinner somehow. Not flesh - presence. Edges go soft. People walk into me in markets. I'm still here. Mostly.",
    ],
    "DivineFavor": [
        "Quiet light sticks to me - a blessing that didn't fade. Wounds close a hair faster. I try to deserve it.",
        "Divines left a fingerprint. Calm in the chest when things go loud. Not invincible. Just held.",
    ],
    "ArcaneAttuned": [
        "Sparks answer too eagerly. Magicka feels close to the skin. Good for casting. Bad for wet powder nearby.",
        "Attuned - that's the word. Arcane currents tug when I focus. Useful. A little showy.",
    ],
    "BattleHardened": [
        "Fight never quite left my stance. Sleep in armor habits. I'll soften in town. Eventually.",
        "Hardened. Less flinch, more forward. Tavern jokes bounce off. That's the cost.",
    ],
    "ShadowSoft": [
        "Edges go soft when I want them to. Shadows like me better. Don't startle when I vanish mid-hall.",
        "Night taught me to blur. Stepping into dark feels like a door. I'll use it for us - not on you.",
    ],
    "LuckyCharm": [
        "Keep touching this charm in my pocket. Finder's habit. Luck's followed since. Knock wood anyway.",
        "Pocket piece from the dig. Dumb superstition until the traps missed. I'm keeping it.",
    ],
    "Woodswalker": [
        "Trail-dust and leaves cling kindly. Woods open for me. Cities feel louder. I'll scout green places first.",
        "Wild paths like my step now. Less snap underfoot. Call me when the map turns to trees.",
    ],
}

OVERLAYS = {
    "ScarFace": {
        "priority": 0,
        "face": [
            {"kind": "sfo-face", "name": "Face Scar Slashed Cheek"},
            {"kind": "sfo-face", "name": "Face Scar Slashed"},
            {"kind": "sfo-face", "name": "Face Scar Mouth Gash 1"},
            {"kind": "sfo-face", "name": "Face Scar Mysterious"},
        ],
    },
    "ScarBurn": {
        "priority": 0,
        "face": [{"kind": "sfo-face", "name": "Face Scar Burn Side 1"}],
        "body": [
            {"kind": "sfo-body", "name": "Scars Burn Back.dds"},
            {"kind": "sfo-body", "name": "Scars Burn Shoulder.dds"},
            {"kind": "sfo-body", "name": "Scars Burn Belly 1.dds"},
        ],
    },
    "ScarClaw": {
        "priority": 0,
        "face": [
            {"kind": "sfo-face", "name": "Face Scar Slashed"},
            {"kind": "sfo-face", "name": "Face Scar Slashed Cheek"},
        ],
        "body": [{"kind": "sfo-body", "name": "Scars Clawed Back.dds"}],
    },
    "MissingEye": {"priority": 0, "face": [{"kind": "sfo-face", "name": "Face Scar Eye"}]},
    "FalmerScarred": {
        "priority": 0,
        "face": [
            {"kind": "sfo-face", "name": "Face Scar Eye"},
            {"kind": "sfo-face", "name": "Face Scar Mysterious"},
        ],
    },
    "TattooBrand": {
        "priority": 1,
        "tint": "0xFF0000",
        "body": [
            {"kind": "wp-body", "name": "013_TribalRavager"},
            {"kind": "wp-body", "name": "010_Bravery"},
            {"kind": "wp-body", "name": "001_StraightLines"},
        ],
        "face": [
            {"kind": "wp-head", "name": "013_TribalRavager"},
            {"kind": "wp-head", "name": "010_Bravery"},
            {"kind": "wp-head", "name": "001_StraightLines"},
        ],
    },
    "TattooRitual": {
        "priority": 1,
        "body": [
            {"kind": "wp-body", "name": "007_Circles"},
            {"kind": "wp-body", "name": "009_Egyptian"},
            {"kind": "wp-body", "name": "014_Lunari"},
            {"kind": "wp-body", "name": "019_Knots"},
        ],
        "face": [
            {"kind": "wp-head", "name": "007_Circles"},
            {"kind": "wp-head", "name": "009_Egyptian"},
            {"kind": "wp-head", "name": "014_Lunari"},
            {"kind": "wp-head", "name": "019_Knots"},
        ],
    },
    "SprigganMark": {
        "priority": 1,
        "body": [
            {"kind": "wp-body", "name": "018_Grass"},
            {"kind": "wp-body", "name": "017_Bugs"},
        ],
    },
    "DraugrTouched": {
        "priority": 1,
        "body": [
            {"kind": "wp-body", "name": "006_Bonesy"},
            {"kind": "wp-body", "name": "012_Plates"},
        ],
        "face": [
            {"kind": "wp-head", "name": "006_Bonesy"},
            {"kind": "wp-head", "name": "012_Plates"},
        ],
    },
    "Frostbitten": {
        "priority": 2,
        "tint": "0x8899AA",
        "face": [
            {"kind": "sfo-face", "name": "Face Freckles 1"},
            {"kind": "sfo-face", "name": "Face Scar Mysterious"},
        ],
    },
    "PaleEyes": {
        "priority": 2,
        "tint": "0xCCDDEE",
        "face": [
            {"kind": "tc-head", "name": "001_Mourning"},
            {"kind": "tc-head", "name": "003_Warrior"},
        ],
    },
    "VampireReal": {
        "priority": 0,
        "tint": "0x6A5A78",
        "alpha": 0.4,
        "face": [{"kind": "nffa-wash", "name": "wash"}],
        "body": [{"kind": "nffa-wash", "name": "wash"}],
        "hands": [{"kind": "nffa-wash", "name": "wash"}],
        "feet": [{"kind": "nffa-wash", "name": "wash"}],
    },
    "WereReal": {
        "priority": 2,
        "body": [
            {"kind": "wp-body", "name": "006_Bonesy"},
            {"kind": "wp-body", "name": "017_Bugs"},
        ],
        "face": [
            {"kind": "wp-head", "name": "006_Bonesy"},
            {"kind": "wp-head", "name": "017_Bugs"},
        ],
    },
}

# id, weight, minTier, onSuccess, onFail, tag, tagBias, group, familyBias, failMult, skillFamily
ROWS = [
    ("ScarFace", 4.0, 1, True, True, None, None, "Appearance", None, 1.4, None),
    ("ScarBurn", 2.5, 1, False, True, "Fire", 3.0, "Appearance", None, 1.4, None),
    ("ScarClaw", 2.5, 1, False, True, "Wilderness", 2.5, "Appearance", None, 1.4, None),
    ("HairShift", 3.0, 1, True, True, None, None, "Appearance", None, None, None),
    ("BodyHeavy", 1.0, 1, True, True, None, None, "Appearance", None, None, None),
    ("BodyGaunt", 1.0, 1, False, True, None, None, "Appearance", None, None, None),
    ("BodyMuscle", 1.2, 2, True, False, None, None, "Appearance", None, None, None),
    ("TattooBrand", 0.6, 2, True, True, None, None, "Appearance", None, None, None),
    ("TattooRitual", 0.25, 3, True, True, "Daedra", 3.0, "Appearance", None, None, None),
    ("MissingEye", 0.3, 3, False, True, None, None, "Appearance", None, None, None),
    ("Limp", 0.9, 2, False, True, None, None, "Appearance", None, 1.4, None),
    ("SkoomaHabit", 0.35, 2, True, True, "Nightlife", 2.5, "Vices", None, None, None),
    ("AlcoholHabit", 0.55, 1, True, True, None, None, "Vices", None, None, None),
    ("GamblingItch", 0.45, 2, True, True, None, None, "Vices", None, None, None),
    ("Insomnia", 0.5, 2, False, True, None, None, "Vices", None, None, None),
    ("BloodThirst", 0.25, 3, True, True, "Undead", 3.0, "Vices", None, None, None),
    ("PhobiaCaves", 0.9, 1, False, True, "Cave", 3.0, "Vices", None, None, None),
    ("PhobiaFire", 0.8, 1, False, True, "Fire", 3.0, "Vices", None, None, None),
    ("PhobiaFalmer", 0.7, 2, False, True, "Falmer", 4.0, "Vices", None, None, None),
    ("PhobiaUndead", 0.7, 2, False, True, "Undead", 4.0, "Vices", None, None, None),
    ("ZealDivine", 0.3, 2, True, False, "Divine", 3.0, "Vices", None, None, None),
    ("ZealDaedra", 0.3, 3, True, True, "Daedra", 3.0, "Vices", None, None, None),
    ("TrophyWeapon", 2.5, 1, True, False, None, None, "Gear", None, None, None),
    ("DamagedKit", 2.0, 1, False, True, None, None, "Gear", None, 1.4, None),
    ("CursedTrophy", 0.35, 3, True, True, "Daedra", 2.5, "Gear", None, None, None),
    ("SkillQuirkCombat", 2.0, 1, True, False, None, None, "Skills", None, None, "Combat"),
    ("SkillQuirkStealth", 2.0, 1, True, False, None, None, "Skills", None, None, "Stealth"),
    ("SkillQuirkArcane", 2.0, 1, True, False, None, None, "Skills", None, None, "Arcane"),
    ("SkillQuirkDig", 2.0, 1, True, False, None, None, "Skills", None, None, "Dig"),
    ("SkillQuirkSocial", 2.0, 1, True, False, None, None, "Skills", None, None, "Social"),
    ("PaleEyes", 0.2, 3, True, True, "Undead", 2.0, "Rare", None, None, None),
    ("VampireReal", 0.12, 4, True, True, "Undead", 4.0, "Rare", None, None, None),
    ("WereReal", 0.12, 3, True, True, "Wilderness", 4.0, "Rare", None, None, None),
    ("DraugrTouched", 0.18, 3, True, True, "Undead", 3.0, "Rare", None, None, None),
    ("FalmerScarred", 0.22, 3, False, True, "Falmer", 4.0, "Rare", None, None, None),
    ("DwemerScrap", 0.4, 3, True, False, "Dwemer", 4.0, "Rare", None, None, None),
    ("HagravenBargain", 0.1, 4, True, True, "Daedra", 2.0, "Rare", None, None, None),
    ("Frostbitten", 0.55, 2, False, True, "Wilderness", 2.0, "Rare", None, None, None),
    ("SprigganMark", 0.15, 3, True, True, "Wilderness", 3.0, "Rare", None, None, None),
    ("Haunted", 0.15, 3, True, True, "Undead", 3.0, "Rare", None, None, None),
    ("DivineFavor", 0.5, 2, True, False, "Divine", 3.0, "Boons", None, None, None),
    ("ArcaneAttuned", 0.45, 2, True, False, None, None, "Boons", {"Arcane": 2.5}, None, None),
    ("BattleHardened", 1.0, 2, True, False, None, None, "Boons", {"Combat": 2.5}, None, None),
    ("ShadowSoft", 0.45, 2, True, False, "Nightlife", 2.5, "Boons", {"Stealth": 2.0}, None, None),
    ("LuckyCharm", 0.9, 2, True, False, None, None, "Boons", {"Dig": 2.5}, None, None),
    ("Woodswalker", 0.4, 2, True, False, "Wilderness", 3.0, "Boons", None, None, None),
]


HAIR_TINT = {
    "Insomnia": "0xB8B8C0",
    "BloodThirst": "0x5A0C14",
    "ZealDivine": "0xB8B8C0",
    "ZealDaedra": "0x3A1458",
    "VampireReal": "0xB8B8C0",
    "HagravenBargain": "0x7A7A5A",
    "WereReal": "0x3C2414",
}

EYES = {
    "VampireReal": "vampire",
    "ZealDivine": "white",
    "LuckyCharm": "green",
    "SkillQuirkSocial": "blue",
    "WereReal": "yellow",
}


def main() -> None:
    muts = []
    for mid, weight, min_tier, ok_s, ok_f, tag, bias, group, fam, fail_m, skill_f in ROWS:
        assert mid in CRYPTIC and mid in REVEAL, mid
        row = {
            "id": mid,
            "weight": weight,
            "minTier": min_tier,
            "onSuccess": ok_s,
            "onFail": ok_f,
            "group": group,
            "cryptic": CRYPTIC[mid],
            "reveal": REVEAL[mid],
        }
        if tag:
            row["tag"] = tag
            row["tagBias"] = bias
        if fam:
            row["familyBias"] = fam
        if fail_m:
            row["failWeightMult"] = fail_m
        if skill_f:
            row["skillFamily"] = skill_f
        if mid in OVERLAYS:
            row["overlays"] = OVERLAYS[mid]
        if mid in HAIR_TINT:
            row["hairTint"] = HAIR_TINT[mid]
        if mid in EYES:
            row["eyes"] = EYES[mid]
        muts.append(row)

    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps({"version": 1, "mutations": muts}, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"wrote {len(muts)} mutations -> {OUT}")


if __name__ == "__main__":
    main()
