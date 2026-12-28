# Stats

Permanent history recorded for a future achievement system. Players don't see it yet. Debug builds list everything under History → Stats, and totals go to `NFFAdventures.log` after a load and after each finished mission.

Saved under the cosave JSON key `stats`. Code: `src/stats/Stats.h` (pure logic, tested in `tests/main.cpp`), filled in from `src/mission/Engine.cpp`.

**Names are permanent.** They live in players' saves, so add new ones but never rename or reuse one. A new counter needs no migration: it starts at zero, and counters a build doesn't know are kept.

## Mission records

One per finished or recalled mission, never trimmed. Prefer these when an achievement needs several facts about the same mission. See `MissionRecord` for the fields. Unknown values are `-1` (`chance`, `started`, member `xp`), `0` (`tier`) or empty (`lootValue`).

| Flag | Meaning |
|---|---|
| `forced` | Finished with the debug button. On record, but adds nothing to any counter |
| `customTraitOdds` | Trait chance or weights were changed in Config. Counted as normal |
| `backfilled` | Rebuilt from an old report on the first load with tracking |

## Counters

Each holds an amount and the first and last game day it changed. "Both" means an Order total and one per follower, keyed by `FormRef::key()`.

| Counter | For | Counts |
|---|---|---|
| `missionsWon`, `missionsLost`, `missionsRecalled` | Both | Missions. Also `.t1` to `.t5` by tier. The Order counts each mission once, not once per member |
| `missionsCancelled`, `offersSkipped` | Order | Called off before dispatch; contracts skipped |
| `goldSpent`, `goldEarned`, `relicsFound` | Order | Dispatch cost, gold actually paid out, relics. Also by tier |
| `goldRefunded`, `goldGambled`, `haulsSettled`, `suppliesUsed` | Order | Recall refunds, gold lost to gamblers, hauls collected, supplies packed |
| `lootValue` | Order | What hauls were worth on return, sold or not. Also by category: `.Gear`, `.Collectables`, `.Smithing`, `.Alchemy`, `.Arcane`, `.Gold` (the coin) |
| `skillLevels` | Both | Skill levels gained, with fractions. Also by skill, e.g. `.OneHanded` |
| `followerXp`, `followerLevels` | Both | Points toward character levels (catch-up bonus included) and levels gained |
| `spellsLearned`, `injuries` | Both | From missions |
| `trait.<MutId name>` | Both | Times a trait was gained, e.g. `trait.ScarFace`. Repeats count |
| `talksHeard` | Both | Confessions heard. Also by kind: `.mut`, `.marriage`, `.hemomancy`, `.beastblood`, `.generic` |
| `beastFormCombat`, `beastFormLunar` | Both | Transformations (not the debug buttons) |
| `cursesPassedOn` | Both | A follower got the curse by being handed a cursed weapon |
| `skoomaGiven`, `aleGiven`, `vicesRefused` | Both | Answers to a follower asking for a fix |
| `vacations` | Both | Times someone ran out of energy and took leave |
| `tiredMissions` | Both | Missions someone was sent on while tired |
| `roundsBought` | Both | Rounds bought for followers on leave |
| `tripRomances` | Order | Couples made on a pub crawl |
| `restTrips` | Both | R&R trips finished, once per member. Also by trip, Order only and once per trip: `.ski`, `.mudspa` and so on. They aren't missions: no record, and not in the counters above |
| `restGoldSpent` | Order | Gold paid for R&R trips |
| `boonMissions` | Order | Missions dispatched with an R&R boon on the team |
| `mutationsCured`, `cured.<MutId name>` | Both | Mutations removed on R&R trips, e.g. `cured.Limp` |
| `recipesFound` | Order | Cure recipes brought back from Alchemy contracts |
| `portraitsSaved` | Both | Accepted portraits; Order only if the subject isn't a follower |
| `boothCustomPosePhotos` | Both | Accepted portraits taken in an imported pose. Also counted in `portraitsSaved` |
| `gearGiven`, `gearTaken` | Both | Times gear was sent to or recalled from a follower on the board |

## Saves from before 0.43.0

The first load rebuilds missions from the saved reports (the last 40). Loot value and follower XP were never stored, so they start from there. Traits already held start at 1. `since` is the day tracking began, and `winsBefore` is every win up to then, including the backfilled ones.
