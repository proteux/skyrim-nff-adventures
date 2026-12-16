# NFF Adventures — Vision

## Inspiration

NFF Adventures is a Skyrim take on the **World of Warcraft garrison / mission-table** fantasy: pick contracts from a board, stage a small team, send them out, and come back later for results.

In Skyrim that fantasy lands on a real problem. With [Nether's Follower Framework](https://www.nexusmods.com/skyrimspecialedition/mods/55653) you can keep a large roster — but most of them sit idle while you chase dragons. The board is how those people keep working **while you handle the big threats**.

The UI and framing borrow the feel of a war-table ledger more than a vanilla quest menu: rotating contracts, order rank, field reports, dispatch language, and a quiet empty board when nothing is posted. Portrait mugshots and tall dossiers ensure you know who you're sending.

## Purpose

Give NFF-stored followers something meaningful to do off-screen. Level in specific skills. Ensure gear is updated.

- The player plans on a Magelight board.
- Followers leave, work, and return on a timer shaped by travel and on-site hours.
- Success hinges on **level, skills, the gear they have equipped, and packed consumables** (potion / scroll / edible, one per follower, scored by quality × mission fit) — not pure RNG.
- Rewards are claimed **in the world** by trading the haul with the guild master (then selling the rest), so the Order still feels present in Tamriel.

Sera Halden at the Bannered Mare is the face of that system: she keeps the books, unlocks the Adventures Board power, and is the only contact for turn-ins. She is recruitable so you can move her (via NFF) if you want the Order's desk somewhere else. Magelight History can put a quest marker on her.

## Fantasy

You run — or advise — the **Follower Order**: a loose company that takes contracts across Skyrim's holds. The board is the Order's ledger. Contracts cover combat, stealth, arcane work, excavation, and social jobs. Order rank rises with success and opens harder tiers. The seal is a compass rose crossed with a torch: go out, bring light back.

Tone stays practical and Nordic — frost-blue, ember-gold, charcoal — muted war-room elegance rather than carnival UI.

## Goals

1. **Roster investment pays off** — leveling, skilling, and outfitting NFF followers changes mission odds.
2. **Parallel play** — up to three missions of 1–3 followers each, so the company works while the Dragonborn does main-story beats.
3. **Fair, readable stakes** — estimated success before dispatch; too little combined Power and unmet skill demands hurt; fail can injure; recall forfeits rewards for a partial gold refund.
4. **World-facing payoff** — planning in Magelight, claiming by activation, not a clipboard Collect button.
5. **Identity on the roster** — optional mugshot + dossier portraits so the board feels like *your* people.
6. **Soft, polite integration** — ESP masters Skyrim only; NFF and LotD are soft deps. LotD, when present, sweetens gold on success; it is not required and does not replace digs.
7. **Come back different** — missions can leave permanent marks (body, vices, trophies, bonds, rare themes); the player discovers them in the world, not on a trait checklist.

## Design pillars

| Pillar | What it means in practice |
|---|---|
| Magelight war-table | Board / Roster / In the Field / Reports / History as command HQ |
| NFF as truth | Stored followers and Normal outfit chests drive who can go and how strong they are |
| Time and geography | Work duration plus map travel between members and the mission zone |
| In-world claim | Sera holds the haul; trade then sell remainder |
| Portrait identity | Face-framed booth capture; Magelight for Retake/Accept only |
| Contemplative empty states | Bare table, fading footprints — quiet when nothing is afoot |
| Discovery-first permanence | Scars, habits, gear, and relationships stick; board stays quiet; talk and look to find out |

## Come back different

Wildermyth-style **themes and relationships**: every return can change a follower forever, and those changes shape the next dispatch. Inspiration is roguelike permanence — not a loot ATM with the same faces forever.

**Discovery first.** The Magelight board does not list traits, scars, or who loves whom. Reports may hint that someone came back changed. The rest is observation and interaction: a new limp, a trophy in the Normal chest, a quiet ask for skooma, two teammates who fight better together (or worse), rings after enough shared work.

**What can stick:** appearance (body morphs when SKEE is present; scars/brands/marks soft-mapped onto installed RaceMenu overlay packs when present; HairShift soft HeadPart style swaps), vices and phobias, field trophies and damaged kit, skill quirks, friendships / rivalries / romance / marriage, and rare themes (cosmetic vamp/were with safe bail-outs if overhauls are installed; draugr-touched, Falmer-scarred, Dwemer scrap, hagraven bargains, and kin).

**Drop-in.** Soft-deps only; missing RaceMenu/SKEE/OBody, overlay texture packs, hair HeadParts, or vamp/were overhauls degrade gracefully (talk reveals still work). Adventure overlays use per-follower `AddOverlays`; shipped `skee64_custom.ini` raises slots and keeps `bPlayerOnly=0` for MTF coexistence. Implementation detail and extension notes live in [`MUTATIONS.md`](MUTATIONS.md).

## Non-goals

- Not a new follower framework or party AI replacement.
- Not a LotD dig / museum questline substitute.
- Not a full travel simulator — followers depart and park; the mission resolves on the timer.
- Sera is the Order's contact first; recruiting her is for relocating the desk, not a new companion framework.

## North-star loop

Get a home and two followers → courier brings Sera's letter → meet Sera → open the board → pick a contract → stage 1–3 available followers → pay gold → dispatch → wait (or recall) → trade haul with Sera → notice who came back different → grow Order rank → take harder contracts.

When that loop feels like running a small adventuring company instead of clicking a loot ATM, the mod is doing its job.
