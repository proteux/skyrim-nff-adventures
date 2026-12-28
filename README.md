# NFF Adventures

WoW-style mission board for [Nether's Follower Framework](https://www.nexusmods.com/skyrimspecialedition/mods/55653) followers.

Send teams of 1–3 followers on timed missions from a Magelight UI. Success depends on level, skills, and gear from their NFF Normal outfit chest. Contracts show difficulty stars, rarity (rarer ones pay more and better loot) and reward types; hauls go to Sera’s **Order Haul** chest (multiple returns share one chest) — take what you want to finish, or sell the rest.

## Requirements

- Skyrim SE/AE 1.6.1170 or 1.7.104 (one DLL for both; other versions from 1.6.629 should work but are untested)
- SKSE64 and Address Library for your game version
- [Magelight UI](https://www.nexusmods.com/skyrimspecialedition/mods/193303) 0.16.0+ — board UI and portrait Retake/Accept
- [Nether's Follower Framework](https://www.nexusmods.com/skyrimspecialedition/mods/55653) 2.8.x+ — roster, Normal outfit chests, dispatch
- [Face Discoloration Fix SE](https://www.nexusmods.com/skyrimspecialedition/mods/42441) (`FaceGenFixes.dll`; 1.0.4+ on 1.7) — a face rebuilt in game for new hair or eyes turns dark without it, so those looks are skipped until it's installed

ESP masters `Skyrim.esm` only. Everything below is optional and soft-probed (Board → **Config** shows what’s detected). Missing soft-deps skip that feature; talk reveals and mission math still work.

## Soft dependencies

| Soft dep | Enables |
|---|---|
| [Legacy of the Dragonborn](https://www.nexusmods.com/skyrimspecialedition/mods/11802) | Extra gold on mission success |
| RaceMenu + SKEE BodyMorph | BodyHeavy / BodyGaunt / BodyMuscle (and Hagraven skinny) morphs under key `NFFA` |
| SKEE Override (RaceMenu) | Adventure scars, brands, marks, and complexion washes via RaceMenu overlay slots |
| [OBody NG](https://www.nexusmods.com/skyrimspecialedition/mods/108885) | Portrait booth body sync with the live follower |
| [SkFO / SFO Skin Feature Overlays](https://www.nexusmods.com/skyrimspecialedition/mods/20183) (textures) | **Start here:** enough on its own for every mutation with a visible mark. Scars, plus stand-ins for the packs below |
| Warrior's Paints [Vol. 1](https://www.nexusmods.com/skyrimspecialedition/mods/76441) and [Vol. 2](https://www.nexusmods.com/skyrimspecialedition/mods/76608) (WP overlays) | Bones / wilderness marks (WereReal, DraugrTouched, SprigganMark) |
| [Community Overlays 2 (31-50)](https://www.nexusmods.com/skyrimspecialedition/mods/26224), main file for CBBE and male | Ritual tattoos and pale-eyed markings (TattooRitual, PaleEyes) |
| [Lyru's Tattoo pack collection](https://www.nexusmods.com/skyrimspecialedition/mods/75222) (the first pack, not collection 2) | Body brands (TattooBrand) |
| [Sacrosanct](https://www.nexusmods.com/skyrimspecialedition/mods/3928) | VampireReal hemomancy ladder (starts at Blood Seed; nightlife/undead successes can unlock Brand → Garden → Scourge → Guillotine) |
| [Better Vampires](https://www.nexusmods.com/skyrimspecialedition/mods/1925) | VampireReal stays cosmetics-only (no vanilla Sanguinare — avoids fighting BV’s turn system) |
| [Growl](https://www.nexusmods.com/skyrimspecialedition/mods/31245) | WereReal Beastblood ladder (starts at Beastblood; wilderness successes can unlock regen / speed / racial gift) + NFFA temp Beast Form |
| [Moonlight Tales](https://www.nexusmods.com/skyrimspecialedition/mods/3116) | WereReal cosmetics only when Growl is absent (avoids fighting MT’s turn system) |
| Wet Function Redux (`WetFunction.esp`) | Sweaty skin for followers who are hungover or in withdrawal |
| KS Hairdo's (`KS Hairdo's.esp`) | New hairstyles when an adventure changes a follower's hair. Without it, they get base game hair. The SMP version (`KSHairdosSMP.esp`) isn't used |

NFFA ships `skee64_custom.ini` (body 12 / face·hands·feet 6, `bPlayerOnly=0`) and a small wash DDS under `textures/.../overlays/NFFA/` for complexion muts. Let NFFA win the `skee64_custom.ini` conflict over Magic Tattoos Framework. HairShift picks a playable hair from the plugins in its `hairPlugins` list in `mutations.json` (default `KS Hairdo's.esp`), or from the base game when none fit the follower (`"hairFallback": "none"` turns that off). Hair tint and eye swaps use whatever HeadParts and ColorForms are already loaded.

## Quick start

1. Install the mod and Magelight UI.
2. Once you have a home and at least two followers (not counting Sera), a courier brings you a letter that starts the quest. A bought house, a Hearthfire house with at least its first room built, or any NFF home base counts as a home. Followers count if they're in your party or have an NFF home or outfit.
3. Talk to **Sera Halden** at the Bannered Mare in Whiterun — she walks you through the Order.
4. Open the board with the **Adventures: Missions** lesser power, or ask Sera about missions.
5. Start a mission, wait it out (or recall for a 50% refund), then talk to Sera for the haul chest — take everything to settle, or sell the leftovers. **Track Sera on the map** (left rail) puts a quest marker on her.
6. Portraits: Roster → **Photograph** (same cell/worldspace) opens a clone booth with a face circle guide. **Mouse** looks for the background (subject stays framed facing you), **hold Space** for live pose/expression settle, **[** / **]** for expression, **,** / **.** for pose, **Enter** / **Photograph** to shoot, **Q** to cancel, then Retake/Accept (Esc on the review screen discards). The **Adventures: Photo Booth** power opens the booth for whoever is under the reticle (or shoots if the booth is already open).

### A follower didn't come back

Stand somewhere safe, then use Board → **Config** → **Stuck followers** → **Bring stuck followers to me**. It finds followers who aren't on a mission but were left in the "NFF Adventures Holding" cell, or came back invisible.

### Photo booth poses

Board → **Config** → **Photo booth poses** sets what **,** / **.** goes through. Changes save as you make them.

- Everything is in one table, with the ticked poses first: the built-in ones, and animations from your other mods (anything with an FNIS list, so FNIS, Nemesis and Pandora mods). Nothing from a mod is ticked by itself. Some mods list scene animations as normal ones, so check what you tick.
- Names are tidied up for reading: hover over one to see the animation's real name. **scene** marks one half of an animation for two or more, going by its name. **Hide scenes** leaves those out, except ticked ones.
- Search by name or mod, or pick one source in the dropdown (clicking a mod's name in the table does the same).
- If an animation event or idle isn't listed, type its name in the search box and press **Add**.
- A ticked pose from a mod can be renamed. With everything off, the booth uses Stand.
- **Hide the follower's shield in photos** leaves the shield off in the booth, for every follower. They keep it equipped in the game.

If a pose doesn't play, run Pandora, Nemesis or FNIS again: the game only knows animations that were installed when it last ran. A pose marked **once** plays through and stops, so hold Space to play it and release at the moment you want. To see it from the start again, switch to another pose and back.

Your choices are saved in `Data/SKSE/Plugins/NFFAdventures/booth-poses.json`. Updates don't touch it.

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

## Energy, leave and R&R

Every mission uses up some of a follower's energy: more on higher tiers and harder contracts, less with more Stamina. A mid-tier mission costs about a third of it. It comes back in about four days at home, but not while they travel with you.

Someone who sets out with less than 40% energy is **tired**. They get hurt more easily, even when the mission goes well, and may come back with a mutation nobody would want. The less energy they have left, the bigger the risk; staging shows it.

Someone who runs out finishes the mission as normal, then takes at least four days off at an inn, longer if the mission took much more than they had left, or if they got hurt. The board says which inn. Friends and lovers on leave at the same time share one, up to three at each. You can visit or recruit them there, but they can't go on missions until their leave is over. Buy them a round (50 gold, once per leave) and they are back a day sooner. Sera rests at home.

Now and then an **R&R trip** turns up first on the board, and stays for half a day. It costs 1,500 to 4,000 gold and a mission slot, always goes well, and brings up to three followers back at full energy, even if they are on leave. You get a notification when one is posted, and never wait much longer than two days for the next. Going together brings them closer, and rivals can make up.

They also come back **refreshed**, and look happy: their next three missions use less energy, 30% for a Rare trip, 40% for Epic and 50% for Legendary. One refreshed follower on a team is enough for everyone on it. Boons don't add up: only the best one counts, and only that follower uses up one of their three missions. So three friends back from a trip can stay together for nine. Another trip starts the three again and keeps the better percentage.

### Cures

An R&R trip can also rid each follower of one mutation, good or bad. Click **+ cure** under their portrait: it lists what they have told you about, and what each needs. The item is used up. Vampires and werewolves can't be cured.

| Find or buy | Cures |
|---|---|
| Sleeping Tree Sap | Insomnia |
| Redwater Den Skooma | Skooma habit |
| Black-Briar Reserve | Drinking habit |
| Flin | Gambling itch |
| Potion of Blood | Bloodthirst |
| Soul Husk Extract | Haunted, draugr-touched, fear of the undead |
| Ashfire Mead | Fear of fire |
| Shein | Fear of caves, fear of Falmer |
| Elsweyr Fondue | Gaunt |
| Sujamma | Muscular build, battle-hardened |
| Philter of the Phantom | Shadow-soft |

| Cook at a cooking pot | Cures | Ingredients |
|---|---|---|
| Mara's Mending Broth | Facial scar, burn scar, claw scars | Troll Fat, Honeycomb, 2 Red Mountain Flower, 2 Blue Mountain Flower |
| Bonesetter's Stew | Limp, damaged kit | Giant's Toe, 2 Bone Meal, Garlic, Salt Pile |
| Eyebright Tonic | Missing eye, Falmer scars, pale eyes | 2 Eye of Sabre Cat, Falmer Ear, Glow Dust |
| Hagraven's Refund | Hagraven bargain | Hagraven Claw, Hagraven Feathers, Briar Heart |
| Kynareth's Cleansing Tea | Spriggan mark, frostbitten, woodswalker | Spriggan Sap, 3 Snowberries, 2 Lavender |
| Vigilant's Purgative | Fel-touched, Daedra-touched, zeal for the Daedra | Daedra Heart, 3 Garlic, 2 Salt Pile |
| Ink-Lifter's Soak | Brand, ritual tattoo, changed hair | Ice Wraith Teeth, 2 Nightshade, Salt Pile |
| Greybeard's Gruel | Heavy build, zeal for the Divines, divine favor | 3 Wheat, Salt Pile, 2 Juniper Berries |
| Forget-Me Draught | Any knack (combat, stealth, arcane, digs, people), arcane attunement, lucky charm, trophy weapon (they keep it), Dwemer scrap | Crimson Nirnroot, Void Salts, Lavender |

A cursed weapon needs no cure: whoever carries it has the curse, so take it from them or give it to someone else. It helps in combat and hurts everywhere else. There are ten, and you find each only once.

Contracts with an Alchemy reward bring back one of these nine recipes each time until you know them all, starting with what your followers complained about. The recipe then appears at the cooking pot. If you have Sera sell the rest of a haul, she gives you any recipe that is still in it.

To change which item cures what, edit the `cures` list in `mutations.json` and restart the game. Any food, drink or potion works, also from another mod: `{ "name": "My Tea", "plugin": "SomeMod.esp", "form": "0x000D62", "removes": ["Insomnia"] }`. The log names any row it can't use. Keep a copy: updates replace this file.

To change how fast followers tire, edit `stamina` in `scoring.json`. `drainScale` 0 turns energy off. `boonPercent` and `boonMissions` set what an R&R trip gives. `tiredBelow`, `tiredInjury` and `tiredChange` set when followers are tired and how risky that is; `tiredBelow` 0 turns it off.

## Settings

Mutation weights, cryptic lines, reveal dialogue, and overlay soft-maps live in `Data/SKSE/Plugins/NFFAdventures/mutations.json`. Board → **Config** lists every entry from that file. Apply logic for a brand-new id still needs a C++ `MutId`.

### Turning mutations off

Don't edit `mutations.json`: every update replaces it. Make your own file next to it, `Data/SKSE/Plugins/NFFAdventures/mutations.user.json`, which updates never touch:

```json
{
  "mutations": [
    { "id": "VampireReal", "weight": 0 },
    { "id": "WereReal", "weight": 0 }
  ]
}
```

- A weight of 0 means missions never give that mutation. Any other weight up to 1000 changes how often it comes up next to the others; the usual ones run from 0.1 (rare) to 4 (common).
- The ids are in `mutations.json`. List only the ones you want to change.
- Restart the game after a change. Board → **Config** then shows a **Your mutations.user.json** row with how many are off, or what is wrong with the file. No row means the file wasn't found: check that Windows didn't name it `mutations.user.json.txt`.
- Followers keep the mutations they already have.

`Data/SKSE/Plugins/NFFAdventures.ini` — `[Portrait]` keys:

| Key | Default | Notes |
|---|---|---|
| HideFrames | 2 | Frames to hide HUD before capture |
| OutputRoot | (empty) | Defaults to `Data/Magelight/NFFAdventures` |
| MugshotFraction | 0.30 | Square crop as fraction of screen height |
| MugshotSize | 256 | Output PNG size |
| DossierWidth / DossierHeight | 800 / 1200 | Tall 2:3 art |
| HDR | Auto | Converts HDR frames from Community Shaders / Open Shaders to normal photos. Auto follows the shader mod's saved HDR Display setting, so save its settings after switching HDR. `On` if photos look washed out, `Off` if too dark |

`[UI]` keys:

| Key | Default | Notes |
|---|---|---|
| Scale | Auto | Board and photo booth size. Auto matches 1080p on any screen (200% on 4K); or a percent, 100–300, capped so the board still fits. Set it from Board → **Config** → Display. Needs Magelight UI 0.31.7+ |

Board → **Config** → Display also picks a colour theme: Nightfall, Dusk, Ember, High contrast or Parchment. It is saved with Magelight, not in the INI.

Rebuilds do not overwrite an existing INI.

## Logs

`Documents/My Games/Skyrim Special Edition/SKSE/NFFAdventures.log`

## Build

```
make live      # quit Skyrim first; runs tests
make test
make package
```

Needs Visual Studio C++ tools and vcpkg (`VCPKG_ROOT`). Set `SKYRIM_DIR` if needed. Papyrus compiler: the Creation Kit's in the game folder, else Nemesis_Engine's under `Data` (`PAPYRUS_COMPILER` overrides).

## Uninstall

1. Magelight Settings → **Reset all** only if you built with debug commands, or load a save from before the mod / clear cosave state by removing the plugin.
2. `make uninstall-live` (removes DLL/ESP/scripts/views; leaves captured portraits/dossiers).
3. Cosave data stops applying once the SKSE plugin is gone.

## License

Copyright (C) 2026 proteux

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See `LICENSE` (`LICENSE.txt` in the release zip) for the full text of the GPL-3.0.

The release zip lists the libraries it includes in `THIRD_PARTY_NOTICES.txt`.
