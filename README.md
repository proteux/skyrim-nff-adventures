# NFF Adventures

WoW-style mission board for [Nether's Follower Framework](https://www.nexusmods.com/skyrimspecialedition/mods/55653) followers.

Send teams of 1–3 followers on timed missions from a Magelight UI. Success depends on level, skills, and gear from their NFF Normal outfit chest. Claim rewards by talking to a returned teammate or your guild master.

## Requirements

- SKSE64 + Address Library
- [Magelight UI](https://www.nexusmods.com/skyrimspecialedition/mods/193303)
- Nether's Follower Framework 2.8.x+
- Soft: [Legacy of the Dragonborn](https://www.nexusmods.com/skyrimspecialedition/mods/11802) for archaeology fragment/keystone/journal rewards

## Quick start

1. Install the mod and Magelight UI.
2. Talk to Sera of the Ledger outside Warmaiden's — she walks you through the Order (journal quest).
3. Open the board, start a mission, then claim rewards from a returned teammate or Sera. (Lesser power or **Let's see what missions are available.** also opens the board.)
4. Portraits: Roster → **Capture** opens a free-cam booth (clone at your feet). Frame with RMB / wheel keys, **F9** to shoot, Retake/Accept in Magelight. Esc cancels. Live **F9** still grabs whoever is under the reticle.

## Build

```
make live      # quit Skyrim first
make package
```

Needs Visual Studio C++ tools and vcpkg (`VCPKG_ROOT`). Set `SKYRIM_DIR` if needed.

## Uninstall

1. Magelight Settings → **Reset all** (clears cosave mission state), or load a save from before the mod.
2. `make uninstall-live` (or remove `NFFAdventures.*`, `NFFAdventuresPortrait.*`, `Magelight/NFFAdventures/`, and related scripts from `Data`).
3. Cosave data stops applying once the SKSE plugin is gone.
