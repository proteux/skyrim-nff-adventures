# Nexus release checklist

Paste into the Nexus Mods upload form for Skyrim Special Edition.

## Before the first release

- [ ] Make the GitHub repo public. The description links it. Check the history first.
- [ ] Finish the rows still open in `doc/TESTING.md` for anything the description promises.
- [ ] Take the screenshots listed below.

## Build the archive

```
make package    # builds, tests, writes dist/NFFAdventures-<version>.zip
```

Confirm the zip has `NFFAdventures.esp`, `Seq/NFFAdventures.seq`, `SKSE/Plugins/NFFAdventures.dll`, `SKSE/Plugins/NFFAdventures/*.json`, `Scripts/*.pex` and `Magelight/NFFAdventures/views`, and no `.pdb`. `SKSE/Plugins/NFFAdventures/` should also have `LICENSE.txt` and `THIRD_PARTY_NOTICES.txt`. `make package` always builds with debug off and stops if the DLL has it on.

## Mod details

| Field | Value |
| --- | --- |
| Game | Skyrim Special Edition |
| Name | NFF Adventures |
| Author | proteux |
| Version | Same as `VERSION` |
| Category | Followers & Companions |
| Adult content | No, as long as the screenshots are clean |
| Language | English |

**Brief overview** (350 characters max): paste `nexus/summary.txt`.

**Detailed description:** paste `nexus/description.bbcode`. Use the Nexus BBCode toggle (`[ ]`) before pasting.

**Tags:** Followers, SKSE, Gameplay, User Interface, Quests. Add the AI-generated content tag if Nexus offers one.

## Requirements tab

| Mod | Notes |
| --- | --- |
| [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444) | |
| [Magelight UI](https://www.nexusmods.com/skyrimspecialedition/mods/193303) | 0.16.0 or later |
| [Nether's Follower Framework](https://www.nexusmods.com/skyrimspecialedition/mods/55653) | 2.8 or later |
| [Face Discoloration Fix SE](https://www.nexusmods.com/skyrimspecialedition/mods/42441) | 1.0.4 or later on 1.7; keeps faces from turning dark after hair and eye changes |

Off-site:

| Name | URL |
| --- | --- |
| SKSE64 | https://skse.silverlock.org/ |

Leave the optional mods in the description. Don't list them as requirements.

## Files tab

| Field | Value |
| --- | --- |
| File | `dist/NFFAdventures-<version>.zip` |
| File name | NFF Adventures |
| Category | Main Files |
| Version | Same as `VERSION` |

**File description:**

> SKSE plugin + ESP (ESL-flagged). Install with Vortex or MO2. For Skyrim SE/AE 1.6.1170 and 1.7.104.

## Images

| Role | File | Notes |
| --- | --- | --- |
| Header banner | `nexus/assets/banner.jpg` (2600x744) | Manage → Images → header |
| Primary / cover | `nexus/assets/cover.jpg` (1920x1080) | Upload first; set as primary thumbnail |

To change either one, edit `nexus/assets/render.html` and run `bash nexus/assets/render.sh`.

Screenshots still to take, at 1920x1080 or larger. Save them in `nexus/assets/`:

1. `board.png`: Board tab with a contract selected, a team staged and the odds showing. The most important one.
2. `roster.png`: Roster with portraits filled in.
3. `active.png`: Active Missions with two or three teams out.
4. `booth.png`: photo booth with the face guide and hints.
5. `sera.png`: Sera at the Bannered Mare with her dialogue open.
6. `haul.png`: the Order Haul chest open.
7. `changed.png`: the same follower before and after a scar, side by side.
8. `talk.png`: a follower explaining what happened to them.

Use vanilla or fully clothed followers, with vanilla-style gear, so the page stays unflagged. Check each roster portrait too. Take them with the DLL from `make package`, or with `NFFADVENTURES_DEBUG` off, so the Debug tab doesn't show.

## Permissions (GPL-3.0 via CommonLibSSE-NG)

- Upload to other sites: Yes
- Convert to other games: Yes
- Modify and release: Yes, under GPL-3.0
- Use assets in other mods: Yes
- Credit: required
- Source code: https://github.com/proteux/skyrim-nff-adventures

## After publishing

- Tag the commit: `git tag v<version> && git push --tags`.
- Add the Nexus link to `README.md`.
