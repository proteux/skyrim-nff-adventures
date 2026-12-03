# NFF Adventures

WoW-style mission board for [Nether's Follower Framework](https://www.nexusmods.com/skyrimspecialedition/mods/55653) followers.

Send teams of 1–3 followers on timed missions from a Magelight UI. Success depends on level, skills, and gear from their NFF Normal outfit chest. Contracts show Difficulty / Rarity stars and reward Types; hauls go to Sera’s **Order Haul** chest (multiple returns share one chest) — take what you want to finish, or sell the rest.

## Requirements

- SKSE64 + Address Library
- [Magelight UI](https://www.nexusmods.com/skyrimspecialedition/mods/193303) 0.16.0+
- Nether's Follower Framework 2.8.x+
- Soft: [Legacy of the Dragonborn](https://www.nexusmods.com/skyrimspecialedition/mods/11802) (gold bonus on success when present)
- Soft for portraits: RaceMenu / SKEE BodyMorph, OBody NG (booth body sync)
- Soft for adventure scars/paints: RaceMenu Override + installed overlay packs (SFO / WP / TC). Missing packs skip visuals. Ships `skee64_custom.ini` (body 12 / face·hands·feet 6, `bPlayerOnly=0`) — let NFFA win that file conflict over Magic Tattoos Framework. HairShift soft-swaps loaded hair HeadParts; some muts also tint hair via shipped ColorForms (no RaceMenu needed). Board → **Config** shows soft-deps and adventure-change odds.

## Quick start

1. Install the mod and Magelight UI.
2. Talk to **Sera Halden** at the Bannered Mare in Whiterun — she walks you through the Order (journal quest).
3. Open the board with the **Adventures Board** lesser power, or ask Sera about missions.
4. Start a mission, wait it out (or recall for a 50% refund), then talk to Sera for the haul chest — take everything to settle, or sell the leftovers. History → **Track Sera on the map** puts a quest marker on her.
5. Portraits: Roster → **Photograph** (same cell/worldspace) opens a clone booth with a face circle guide. **Mouse** looks for the background (subject stays framed facing you), **hold Space** for live pose/expression settle, **[** / **]** for expression, **,** / **.** for pose, **Enter** / **Photograph** to shoot, **Esc** to cancel, then Retake/Accept. The **Photograph** power opens the booth for whoever is under the reticle (or shoots if the booth is already open).

## Roguelike effects

On mission complete (not recall), each party member may pick up a permanent change — scars, vices, trophies, rare themes, and the like. Chance of *any* effect:

| Tier | Success | Failure |
|---|---|---|
| 1 | 9% | 16% |
| 2 | 12% | 20% |
| 3 | 15% | 24% |
| 4 | 18% | 28% |
| 5 | 21% | 32% |

If one lands, a second has a flat 12% chance. Weights are skewed: light marks and trophies are common; habits uncommon; vampire/were/hagraven-tier themes are rare. Party bonds (friend/rival/lover) are separate affinity rolls, not this table.

## Settings

Mutation weights, cryptic lines, reveal dialogue, and overlay soft-maps live in `Data/SKSE/Plugins/NFFAdventures/mutations.json`. Board → **Config** lists every entry from that file. Apply logic for a brand-new id still needs a C++ `MutId`.

`Data/SKSE/Plugins/NFFAdventures.ini` — `[Portrait]` keys:

| Key | Default | Notes |
|---|---|---|
| HideFrames | 2 | Frames to hide HUD before capture |
| OutputRoot | (empty) | Defaults to `Data/Magelight/NFFAdventures` |
| MugshotFraction | 0.30 | Square crop as fraction of screen height |
| MugshotSize | 256 | Output PNG size |
| DossierWidth / DossierHeight | 800 / 1200 | Tall 2:3 art |

Rebuilds do not overwrite an existing INI.

## Logs

`Documents/My Games/Skyrim Special Edition/SKSE/NFFAdventures.log`

## Build

```
make live      # quit Skyrim first; runs tests
make test
make package
```

Needs Visual Studio C++ tools and vcpkg (`VCPKG_ROOT`). Set `SKYRIM_DIR` if needed. Papyrus compiler defaults to Nemesis_Engine under `Data` (`PAPYRUS_COMPILER` override).

## Uninstall

1. Magelight Settings → **Reset all** only if you built with debug commands, or load a save from before the mod / clear cosave state by removing the plugin.
2. `make uninstall-live` (removes DLL/ESP/scripts/views; leaves captured portraits/dossiers).
3. Cosave data stops applying once the SKSE plugin is gone.
