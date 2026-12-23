# Wildermyth-style follower mutations

Discovery-first permanent changes for NFF Adventures. Followers can come back from missions *different*, and those changes stick. The Magelight board does **not** list traits, scars, or relationships — the player finds out by looking, talking, and sending them out again. The one exception is the Power tooltip on a roster card: with a contract selected it names the traits and team bonds that change that follower's Power there. A trait whose reveal talk is still pending shows only as "Something they haven't told you about".

## Intent

- Roguelike / lite permanence inspired by Wildermyth themes + relationships.
- Drop-in for other load orders: ESP still masters `Skyrim.esm` only; optional mods are soft-probed.
- Missing soft-deps skip visuals/APIs but keep mission math, cryptic report lines, and talk reveals.

## What can change

| Category | Examples | Soft-dep |
|---|---|---|
| Appearance | Body heavy/gaunt/muscle (SKEE morphs under key `NFFA`, additive vs OBody; +0.15–0.55/hit; Heavy/Gaunt silent ×0.75 heal per return); scars/brands/marks via RaceMenu overlays soft-mapped to installed SFO/WP/CO2/Lyru textures (skip if pack missing); FelTouched / Frostbitten / DaedraTouched / VampireReal skin washes via shipped `overlays/NFFA/wash.dds` + tint/alpha (exclusive); catalog `eyes` picks matching `kEyes` HeadParts when ValidRaces match and soft-applies via `SetEyeTexture` (VampireReal / ZealDivine white / LuckyCharm green / SkillQuirkSocial blue / WereReal yellow); HairShift soft HeadPart style swap; catalog `hairTint` ColorForm swap (BloodThirst / Insomnia / ZealDaedra / ZealDivine / HagravenBargain / VampireReal / WereReal dark) | SKEE BodyMorph + Override / RaceMenu (`NiOverride.AddOverlays` per follower; shipped `skee64_custom.ini`); hair style needs any loaded hair HeadParts; hair tint ColorForm + NiOverride/material soft tint (ESP ships the CLFMs; FaceGen styles kept) |
| Vices | Skooma, alcohol, gambling, insomnia, phobias, zeal | None (vanilla items); Wet Function Redux for sweaty skin |
| Gear / skills | Trophy / cursed / Dwemer weapons on the follower; damaged kit chews NFF Normal chest; family skill quirks | NFF chest only for damaged-kit removals |
| Boons | Divine favor, arcane attunement, battle-hardened, shadow-soft, lucky charm, woodswalker (success-leaning) | Persist shaders via ESP abilities |
| Bonds | Friend → rival / lover → married (rings); silent team chemistry | None |
| Rare themes | VampireReal (corpse wash + ashen hair + vamp eyes when ValidRaces match; Sacrosanct → hemomancy ladder starting at Blood Seed, more spells on nightlife/undead successes; no overhaul → Sanguinare; Better Vampires alone → looks only), WereReal (WP marks + dark brown hair + yellow/amber eyes + SpeedMult +20; Growl → Beastblood ladder on wilderness successes; night party combat → temp WerewolfBeastRace; full Masser stretch (3 nights, sky-synced) while colocated → 2 game-hour Beast Form once per night; Moonlight-only → looks only; legacy WereCosmetic coalesces to Real), draugr-touched, Falmer-scarred, Dwemer scrap, hagraven bargain, frostbitten / fel / daedra washes, spriggan mark | Sacrosanct hemomancy soft-add; Growl Beastblood soft-add; NFFA-driven temp Beast Form |

### Persistent shaders (boons)

Do **not** use `ApplyEffectShader` as the source of truth — it does not survive save/load cleanly. Shader-backed boons ship a **Constant Effect Ability** in `NFFAdventures.esp` (PluginGen) whose MagicEffect has **FX Persist** and a **Hit Shader** FormLink to a vanilla `Skyrim.esm` EffectShader. `ApplyFollower` / `ReapplyAll` `AddSpell` that ability. Only use shaders that read as a subtle looping membrane; skip particle cloaks.

## How it runs

1. Mission completes (`CompleteMissionUnlocked`) — not on recall.
2. Pair affinity bumps for the 1–3 party; romance/rival thresholds; marriage grants gold rings.
3. Each member has a low chance of 0–2 mutations (skewed weights: scars/trophies common, habits uncommon, rare themes scarce).
4. World apply: morphs, RaceMenu overlays (when Override + texture files exist), HairShift HeadPart swap, hair tint ColorForm, catalog `eyes` HeadPart swap, chest gear, boon abilities (persist shaders), AV tweaks (once), Sacrosanct hemomancy ladder or Sanguinare when safe, Growl Beastblood ladder when present. Nightlife/undead successes can unlock the next hemomancy spell (~28%) with a talk reveal; wilderness successes can unlock the next Beastblood gift the same way. WereReal followers may temporarily SwitchRace to WerewolfBeastRace on night party combat (combat end / 2h cap) or on full Masser nights (sky phase days 1–3) while you share their location (2 game hours, once per night) — always reverts on load/dispatch/strip.
5. Report gets one cryptic fragment (“Someone came back changed.”) — never a trait list.
6. Talk quest + WantsWord dialogue delivers first-person reveals; activate still handles vice beg/take. On load: re-apply morphs/overlays/hair style/hair tint/gear.

### Vices on the actor

`PlanVice` (`src/mutation/Vice.h`, pure) decides from habit, hour and timers; `TickVices` applies it once a second to loaded followers who are not on a mission.

| State | When | What |
|---|---|---|
| Hungover | Alcohol, 06:00-12:00 | Sweaty skin |
| Drunk | Alcohol, 12:00-17:00 | Vanilla `DrunkStart` / `DrunkStop` graph state; re-sent when `iState` shows it was lost |
| Bedtime | Alcohol, 17:00-06:00, not in the party, bed nearby | Alias in `nffa_ViceBedQuest` (priority 98) with a copy of vanilla's sleep package |
| High | Skooma, 2 game hours after being given one | `nffa_SkoomaHighAb` |
| Withdrawal | Either habit, half a day after being refused | `nffa_WithdrawalAb`, sweaty skin, `IdleNervous` fidgets; hidden while drunk or high |

Sweat is a soft dep on Wet Function Redux (`WetFunction.esp`): `nffa_SweatUtil` sets its per-actor forced wetness and restores any value the player had forced. Without it they just don't look sweaty.

### RaceMenu overlays

Appearance muts soft-map to existing DDS under `Data/Textures` (SFO scars, WP paints) or in a BSA (Community Overlays 2, Lyru's tattoos). On first trigger, one path is picked at random among candidates that exist on disk; re-triggering the same overlay mut stacks another unused candidate in a free RaceMenu slot when capacity allows. Chosen path + overlay slot are stored on the follower and reapplied after load / on portrait clones. Missing packs skip the visual only — talk reveals still fire.

Each design in `mutations.json` is a `kind` and a `name`. Kind `texture` takes any pack's file: `name` is the path under `textures/Actors/Character` without `.dds`, with `{sex}` where the file has `F` or `M` (males fall back to `F`). A design can set its own `tint` (`"0xRRGGBB"`), `alpha` (0-1), `glow` (a color) and `glowStrength` (1 = full); without them it uses the mutation's `tint` and `alpha`, and doesn't glow. `"backup": true` keeps a design out of the random pick unless none of the area's other designs are installed; SFO backups mean SFO alone covers every overlay mutation. Tint multiplies, and SFO art is mid-grey, so light colors need some glow to look light. List a design under the area it was painted for, since a body texture doesn't line up on a face. SFO `… M.dds` and WP/TC `…_femalehead_m.dds` are warpaint masks with no transparency, not male versions, so they are never used.

Face/Hands/Feet have 6 slots each, body 12 (via shipped `skee64_custom.ini`; C++ `OverlaySlotCount` matches). Nodes are RaceMenu `Face/Body/Hands/Feet [ovlN]`. We assign the **lowest free** slot first (skips our own assignments and any slot with a non-`default.dds` NiOverride texture from MTF/etc.), so washes sit under tattoos without stomping them. Priority-0 washes rebase on each apply / post-load flush. Lower `overlays.priority` wins when slots are full: a mut that still needs an area **evicts** a weaker (higher-number) overlay there.

### Body morphs (Heavy / Gaunt / Muscle)

Writes CBBE-style slider offsets under SKEE key `NFFA` (same additive-vs-preset model as MTF’s RaceMenu connector). Each roll adds a random **0.15–0.55** to persisted `bodyIntensity` (cap **1.0**); re-triggers are allowed until the cap. Apply uses ~**2×** BodySlide targets plus breast/waist/shoulder helpers, flushed with an immediate weight rebuild so mid-intensity hits still read under armor. Opposing body muts still conflict. `HagravenBargain` adds **+0.25 Skinny** on the same key. Legacy cosaves with a body mut but no intensity field migrate to **0.5**.

**Heal over time:** on each mission return (before the mutation roll), **BodyHeavy** / **BodyGaunt** silently move **25%** toward baseline (`bodyIntensity *= 0.75`). Below **0.05** the mut drops and morphs clear. No talk / history. **BodyMuscle** does not decay.

### HairShift

Soft-scans loaded playable-compatible hair `HeadPart`s (vanilla + any hair packs), filters by sex/race, picks a stable alternate ≠ current, stores original+chosen FormRefs, and reapplies on load / portrait clones via mesh `ChangeHeadPart`. No alternate → skip visual; talk still fires.

### Hair tint

Catalog `hairTint` (`0xRRGGBB`) maps to shipped `NFFAdventures.esp` ColorForms (`nffa_HairTint*`). On apply, capture the follower’s prior hair ColorForm and `TESNPC::SetHairColor` the tint for persistence, then tint live hair meshes via SKEE **NiOverride** `ShaderTintColor` on discovered `kHairTint` geometries (FaceGen node names like `0_hair…`, plus `Hair`/`Hairline`/`FacialHair`) and a direct `BSLightingShaderMaterialHairTint` write. That keeps custom FaceGen hair styles; we do **not** flip `bUseFaceGenPreprocessedHeads` for tint. Most recently acquired hair-tint mut wins; dropping all clears overrides and restores the original ColorForm. Portrait clones use the same soft path. Soft-deps RaceMenu/SKEE Override; without it, material tint still applies when 3D is loaded.

### Eyes

Catalog `eyes` (`"blue"` / `"green"` / `"white"` / `"yellow"` / `"vampire"`) soft-scans loaded `kEyes` HeadParts whose editor ID contains a matching token (white also accepts ice/albino/grey/gray; yellow also amber/gold; non-vamp keywords skip vamp eyes). Sex + ValidRaces filtered; no match → skip visual. Visual apply uses **`Actor.SetEyeTexture`** on the HeadPart’s TNAM (same soft path as Dawnguard vampire turn) so FaceGen custom hair is kept — no `ChangeHeadPart` remesh unless the HeadPart has no TextureSet. VampireReal / WereReal use curated TextureSets (`orc_yellow` `0x40254` / Dawnguard vamp) plus soft **emissive-only** glow via NiOverride (`ShaderEmissiveColor` + `EmissiveMultiple`, Beast_Eye yellow `0x887B27` @ 3×) — no tint/glow-map (those crash Community Shaders on FaceGen eyes). Reapplied after load / 3D rebuild. Most recently acquired eyes mut wins; dropping all restores the original texture and clears glow. Portrait clones use soft texture + glow.

NFFA ships `Data/SKSE/Plugins/skee64_custom.ini` (body 12 / face·hands·feet 6, `bPlayerOnly=0`) so scars/washes have room and Magic Tattoos Framework NPC tattoos keep working when this file wins the Vortex/MO2 conflict over MTF’s copy. Do not edit RaceMenu’s base `skee64.ini` — only the custom overlay. Restart Skyrim after changing slot counts (SKEE reads them at startup). Overlay writes set texture **and** alpha/gloss (dark SFO scars stay invisible if alpha stays 0 / gloss 0 — same lesson as MTF’s sheen floor). C++ dispatches to `nffa_OverlayUtil` (ObjectReference args), not `NFFAdventures` — calling non-native globals on the native-bound script logged Papyrus “incompatible arguments” and never painted. Post-load appearance grace is wall-clock (~3s) and flushed from the player alias’s 1s `OnUpdate` — not `UpdateGameTime` (that path never expired the old 180-tick grace in normal play).

Bonds (friend / rival / lover / married) are affinity bumps between party pairs — not catalog mutations.

Offer tags (`undead`, `falmer`, `dwemer`, `nightlife`, `wilderness`, `cave`, `fire`, `daedra`, `divine`) live on `MissionOffer` / `ActiveMission` and bias the catalog.

## Persistence

SKSE cosave JSON key `mutations` (record version 3): per-`FormRef` follower state + bond graph. Internal only — not a player-facing ledger UI.

## Extending

- **From another mod:** a JSON pack, see [MUTATION-PACKS.md](MUTATION-PACKS.md). Nothing below is needed.
- **Built in:** a row in `mutations.json`, with the same fields a pack uses: `power`, `stats`, `abilities`, `exclusive`, `conflicts`, `opacity`, `morphs`, `reveal`, `cryptic`. Every built-in name is still listed in `src/mutation/Ids.h`; names are in saves, so never rename one.
- Add C++ only for behavior a row can't describe (ladders, vices, HairShift, body shapes, trophies). If a pack could want it too, make it a field.
- Gains and losses go through `Lifecycle.cpp` (`Gain`, `RemoveMut`, `TickLifecycle`), so clocks, `becomes`, talk and mod events work.
- `Apply.cpp` compares what a follower should have with what was recorded as applied (`statsApplied`, `spellsApplied`, `morphsApplied`, `opacityApplied`) and changes the difference. One-time gifts use `freshMuts`.
- **Looks different on the follower?** Wire the visual through `ApplyAppearanceVisuals` in `Apply.cpp` (or a helper it already calls: overlays / `ApplyHairTint` / `ApplyEyes` / `ApplyBody` / `ApplyHair` / `SyncHauntedOpacity`). Live and portrait booth share that pipeline (`AppearanceKind::Live` vs `Booth`) — do **not** add a live-only visual side path or a separate `Apply*ToClone` list, or the photo booth will miss it. Booth-only safety belongs in flags (`bypassGrace`, no remesh, no overlay rebuild), not a second copy of the effect list. Foreign layers (MTF overlays/eye glow, OBody/RaceMenu morphs, subject alpha) stay as BodySync mirrors, not mut writers.
- Optional `hairTint` (`0xRRGGBB`): add a matching ColorForm in PluginGen + `HairTintApply.cpp` RGB→localId table (booth inherits automatically via `ApplyHairTint`).
- Optional `eyes` keyword: extend `AliasesFor` in `EyesApply.cpp` if a new color token needs extra editor-id aliases (booth uses the same `ApplyEyes` with soft opts).
- Pure logic stays in `nffa_core` + `tests/main.cpp`. Keep ESP free of hard masters.

## Non-goals (for now)

- Magelight trait / bond panels for players (History tab shows them only when `NFFADVENTURES_DEBUG` is ON).
- Talk-before-rejoin gates or pet bring-home.
- Hard-depending on SFO/WP/CO2/Lyru/RaceMenu (ESP still masters Skyrim only). Soft-dep packs skip visuals when missing; NFFA ships a small wash DDS under `textures/actors/character/overlays/NFFA/` for complexion muts.
- Editing RaceMenu’s base `skee64.ini` (slot/`bPlayerOnly` overrides live in shipped `skee64_custom.ini` only).
- Auto portrait re-capture after visual change.
- Dedicated hair-color-only muts (tint is an optional channel on existing muts; HairShift stays cut/style).
- Limp idle/animation visual (SpeedMult + talk only).
