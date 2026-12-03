# Mutation testing checklist

Force one outcome at a time from Board → **Config**: set **any-change chance** to 100%, hit **Solo** on the id, start a short mission, then History → Debug → **force complete** (success or fail as noted). Talk the follower for the reveal. Reset Solo/chance when done.

Soft deps for visuals: RaceMenu / SKEE Override + BodyMorph; overlay packs SFO / WP / TC as listed. Config shows which packs are present. Missing textures skip paint only — talk still fires. Log: `Documents/My Games/Skyrim Special Edition/SKSE/NFFAdventures.log`.

Save/reload once after any visual mut: morphs, overlays, hair, and boon abilities should reappear after the short post-load grace (~3s).

---

## Force-test loop

- [ ] Config soft-deps look right (SKEE, packs you expect)
- [ ] Solo + 100% chance → force complete → cryptic report line
- [ ] Follower wants talk → WantsWord reveal matches the mut
- [ ] Visual / gear / behavior matches the row below
- [ ] Save → reload → still applied

---

## Features

- [ ] Followers leave after UI closes
- [ ] Followers plop nearby on return (when at their home)
- [ ] Body Mods decay
- [ ] Roster and Mission Filters

---

## Appearance (already exercised)

- [x] **HairShift** — style swap (not color)
- [x] **ScarFace** / **ScarBurn** / **ScarClaw** — SFO overlays; fail-biased for burn/claw

---

## Appearance — next

Needs SKEE BodyMorph (body) or Override + pack textures (overlays).

| Done | Id | Success/Fail | Expect |
|---|---|---|---|
| [ ] | **BodyHeavy** | either | Chubby/BigTorso/breast/waist under `NFFA` (+0.15–0.55, ~2× targets). Soft on stealth. Solo again grows (after silent ×0.75 heal). Log: `BodyMorph: … Heavy intensity=`. |
| [ ] | **BodyGaunt** | fail | Skinny (+ breast smaller / negative waist) at ~2×; silent heal each return like Heavy. |
| [ ] | **BodyMuscle** | success (tier ≥2) | MuscleAbs/Arms/Legs + shoulders at ~2×; **no** heal decay. Combat score bump. |
| [ ] | **MissingEye** | fail (tier ≥3) | SFO face eye scar. Stealth up / other down. |
| [ ] | **FalmerScarred** | fail + Falmer tag | SFO face. Same score shape as MissingEye. |
| [ ] | **Frostbitten** | fail | NFFA wash + blue tint α0.45 (face+body+hands+feet). ResistFrost +25 once. Frost tag score bump. Conflicts with FelTouched / DaedraTouched. |
| [ ] | **FelTouched** | either (tier ≥3) | NFFA greyscale wash + red tint α0.45 (face+body+hands+feet). Evicts a scar face slot if full. ResistFire +25 once. Fire tag score bump. Conflicts with Frostbitten / DaedraTouched. |
| [ ] | **DaedraTouched** | either (tier ≥3) | NFFA wash + violet tint α0.45 (face+body+hands+feet). ResistMagic +25 once. Daedra tag score bump. Conflicts with FelTouched / Frostbitten. |
| [ ] | **TattooBrand** | either (tier ≥2) | WP body/face ink. |
| [ ] | **TattooRitual** | either (tier ≥3) + Daedra bias | WP ritual marks. |
| [ ] | **PaleEyes** | either (tier ≥3) | TC head + tint. |
| [ ] | **VampireCosmetic** | either (tier ≥4) | TC head + dark tint. Nightlife/undead score bump. |
| [ ] | **WereCosmetic** | either (tier ≥3) | WP marks. Combat bump. |
| [ ] | **DraugrTouched** | either (tier ≥3) | WP bones/plates. Undead tag bump. |
| [ ] | **SprigganMark** | either (tier ≥3) | WP body grass/bugs. Wilderness bump. |
| [ ] | **HagravenBargain** | either (tier ≥4) | Mild Skinny 0.25 + sickly grey-olive hair tint + Arcane up / Social down. |
| [ ] | **Limp** | fail (tier ≥2) | No limp anim — SpeedMult −8 once + talk. |

---

## Vices / habits

| Done | Id | Expect |
|---|---|---|
| [ ] | **SkoomaHabit** | Activate: takes skooma from player or begs; withdrawal debuff if empty. |
| [ ] | **AlcoholHabit** | Same with ale. |
| [ ] | **GamblingItch** | Mission gold loot skimmed when they return. |
| [ ] | **Insomnia** | Score hit on Nightlife-tagged offers; ashen hair tint. |
| [ ] | **BloodThirst** | Combat up / Social down; deep blood-red hair tint. |
| [ ] | **PhobiaCaves** / **PhobiaFire** / **PhobiaFalmer** / **PhobiaUndead** | Matching offer tags → refuse-style score hit. |
| [ ] | **ZealDivine** / **ZealDaedra** | Family score bias; ZealDaedra also dark-violet hair tint. |

---

## Gear / skills

| Done | Id | Expect |
|---|---|---|
| [ ] | **TrophyWeapon** | Vanilla-ish weapon on the follower. |
| [ ] | **CursedTrophy** | Cursed weapon + combat score swing. |
| [ ] | **DwemerScrap** | Dwemer-flavored weapon; Dig/Dwemer bias. |
| [ ] | **DamagedKit** | One weapon/armor removed from NFF Normal chest (or actor inv). |
| [ ] | **SkillQuirkCombat** / **Stealth** / **Arcane** / **Dig** / **Social** | One-shot family XP + score bias; Solo only rolls the quirk matching the mission family. |

---

## Boons

| Done | Id | Expect |
|---|---|---|
| [ ] | **DivineFavor** | Ability + HealMysticFXS persist; Social bump. |
| [ ] | **ArcaneAttuned** | Ability + AbsorbBlueFXS; Arcane bump. |
| [ ] | **ShadowSoft** | Ability + Nightingale ghost shader; Stealth bump. |
| [ ] | **Woodswalker** | Ability + AbsorbGreenFXS; Wilderness bump. |
| [ ] | **BattleHardened** | No shader — combat XP once + Combat score bump. |
| [ ] | **LuckyCharm** | No shader/ability — Dig score bump + talk only. |

---

## Rare — vamp / were paths

| Done | Id | Expect |
|---|---|---|
| [ ] | **VampireReal** | No vamp overhaul → Sanguinare Vampiris. Overhaul present → demotes to VampireCosmetic. |
| [ ] | **WereReal** | Always demotes to WereCosmetic (no NPC race swap). Confirm cosmetic overlays + talk. |

---

## Bonds (not catalog Solo)

Send 2–3 followers together repeatedly (no Solo needed).

- [ ] Friend affinity rises on shared success
- [ ] Rival / lover thresholds fire talk
- [ ] Married → gold rings on both + marriage talk

---

## Persistence / edge

- [ ] Overlay mut re-rolls a *different* unused texture when Solo’d again (slot capacity allowing)
- [ ] BodyHeavy/Gaunt Solo again can still grow after ×0.75 heal; Muscle Solo grows with no heal; Heavy vs Gaunt exclusive
- [ ] Uneventful returns (no new body mut) visibly ease Heavy/Gaunt toward normal; no talk for heal alone
- [ ] Conflicting pairs don’t stack (opposite body directions; vamp real/cosmetic; were real/cosmetic; opposing zeals)
- [ ] Portrait booth clone shows current hair / overlays / morphs
- [ ] Second mutation on same return (~12%) when not Solo’d

---

## Not ready / skip for now

- Hair **color** (HairShift is cut/style only) — see `outstanding-tasks.md`
- True werewolf race / full vamp overhaul integration
- Limp idle animation
- Magelight player-facing trait panel (debug History only when `NFFADVENTURES_DEBUG` is ON)

Catalog source: `Data/SKSE/Plugins/NFFAdventures/mutations.json`. Design notes: `doc/MUTATIONS.md`.
