# Mutation testing checklist

In a debug build (`NFFADVENTURES_DEBUG` ON; release hides these controls), force one outcome at a time from Board → **Config**: set **any-change chance** to 100%, hit **Solo** on the id, start a short mission, then History → Debug → **force complete** (success or fail as noted). Talk the follower for the reveal. Reset Solo/chance when done.

Soft deps for visuals: RaceMenu / SKEE Override + BodyMorph; overlay packs SFO / WP / CO2 / Lyru as listed. Config shows which packs are present. Missing textures skip paint only — talk still fires. Log: `Documents/My Games/Skyrim Special Edition/SKSE/NFFAdventures.log`.

Save/reload once after any visual mut: morphs, overlays, hair, and boon abilities should reappear after the short post-load grace (~3s).

---

## Force-test loop

- [ ] Config soft-deps look right (SKEE, packs you expect)
- [ ] Solo + 100% chance → force complete → cryptic report line
- [ ] Follower wants talk → WantsWord reveal matches the mut
- [ ] Visual / gear / behavior matches the row below
- [ ] Save → reload → still applied

---

## Game versions

Run this on 1.6.1170 and on 1.7.104. For 1.7, use a separate mod manager profile and a new save, with SKSE 2.3.x. PapyrusUtil and ConsoleUtilSSE aren't needed: NFF checks for ConsoleUtil before using it, and NFF Adventures only uses PapyrusUtil to work with New Day New Duds. Any SKSE plugin built only for 1.6 can crash 1.7, so leave those out. Turn Skyrim Runtime Swapper off with the game closed. Leave Engine Fixes, its preloader and Splash Screen out unless they have 1.7 versions: the preloader can load plugins before SKSE checks them.

- [ ] Log: `starting, runtime` shows the version you meant to test, then `KeepGear: installed` (debug builds: `logging 4 of 4 other places`)
- [ ] Board opens; Config lists the right mods
- [ ] Send a team, finish the mission, collect the haul
- [ ] Follower comes home dressed, and still is after you leave and re-enter
- [ ] Portrait booth: take, retake and accept a photo
- [ ] Save, quit, reload: missions and portraits are still there
- [ ] Without RaceMenu: no crash, overlays are skipped
- [ ] With RaceMenu and OBody for that game version: overlays, body morphs and booth body sync work

### Optional mods on 1.7

Before the Nexus page can say these work on 1.7. Add one mod (or one group) at a time to the 1.7 profile, using its 1.7 build, then check the Config tab lists it and the log has no errors or crash. A mod with no 1.7 build: leave it out and note that on the page.

Mods with an SKSE plugin can crash 1.7 if only their plugin is installed, with no 1.7 DLL, or with a 1.6-only DLL. Test that case on purpose where noted.

- [ ] **RaceMenu** (skee64 for 1.7): a scar or mark mutation shows on the follower and survives save and reload. Booth photo shows it. Log has no `Failed to dispatch message to skee`.
- [ ] **RaceMenu plugin with no working skee64 DLL:** no crash; overlays and morphs are skipped. Papyrus log may show NiOverride errors, which is fine
- [ ] **Skin Feature Overlays, Warrior's Paints, Community Overlays 2, Lyru's Tattoos** (texture-only, with RaceMenu): marks use their textures, not the shipped fallback
- [ ] **OBody NG** (1.7 DLL): booth clone matches the follower's body shape (log: `BodySync: … obody=true`)
- [ ] **Legacy of the Dragonborn:** a mission can return a display item, and it's added to the haul
- [ ] **Sacrosanct** and **Growl:** a follower who comes home a vampire or werewolf gets the new powers over time
- [ ] **Better Vampires** or **Moonlight Tales** (without Sacrosanct or Growl): vampire and werewolf followers only change how they look
- [ ] **Wet Function Redux:** the alcohol habit's 8 am sweat works (`set gamehour to 8`)
- [ ] **New Day New Duds** (needs a 1.7 PapyrusUtil): follower outfits sync without Papyrus errors
- [ ] **Diziet's bathing** (`dz_undress_common.esp`): a follower who bathes is dressed again afterwards
- [ ] **HDT-SMP** (1.7 build): booth hair and cloth settle (log has no `hdtSMP64 not loaded` or `DynamicHDT.ResetPhysics not found`)
- [ ] **HDT-SMP older than 3.0.0** (or its `DynamicHDT.pex`): changing pose in the booth doesn't crash, and the log says `DynamicHDT.ResetPhysics not found`
- [ ] **Community Shaders** (1.7 build), HDR on and off: photos look right, not washed out or too dark (log: `Portrait frame format`)
- [ ] **Relationship Dialogue Overhaul:** Sera shows one "Follow me" and her follower commands
- [ ] **Face Discoloration Fix SE** (required; 1.0.4 on 1.7, 1.0.3 only loads on 1.6): Config lists it as found. **Without it:** Config shows it missing, the log warns at load, and HairShift changes nobody's hair (no dark faces)
- [ ] **HairShift on a follower** (any follower, 1.7), with Face Discoloration Fix: the new hair shows and the face isn't dark. Without the fix, any hair or eye change at runtime turns the face dark, on vanilla hair too
- [ ] **HairShift on a follower with custom makeup** (Vel Rosi, whose contour sits in the war paint slots): no war paint on her face within a second or two (log: `FaceTint: … back to`). Same after a reload, in the photo booth, and after the cure
- [ ] **HairShift with KS Hairdo's:** the log's `Hair:` line names `KS Hairdo's.esp`, never `KSHairdosSMP.esp` or another mod. Config lists KS Hairdo's as found
- [ ] **HairShift without KS Hairdo's**, or on a Khajiit or Argonian: the `Hair:` line names a base game master and says `fallback`

---

## Features

- [ ] Followers leave after UI closes
- [ ] Followers plop nearby on return (when at their home)
- [ ] Body Mods decay
- [ ] Roster and Mission Filters
- [ ] Left rail: **Track Sera on the map** toggles her quest marker and stays set after reload
- [ ] Release build (`make package` DLL): no History tab, tabs numbered I–V, Config has no Adventure changes section, Supplies row shows in the chance panel when packed supplies add Power

### Sera's letter

Needs a new game, or a save from before the mod was installed. Requirements are checked every 15 game minutes; the courier then finds you in or near a town.

- [ ] New game: no journal entry or marker; asking Sera about work gets the "home and two companions" hint and no powers
- [ ] Home only, followers only, or Sera plus one follower: no letter
- [ ] City house + two followers (party, no NFF home): one letter; quest and Sera marker appear as the courier hands it over
- [ ] Hearthfire house counts once its first room (small house) is built; bare land doesn't
- [ ] NFF home base with no house counts
- [ ] Save → reload while the letter is on its way: still arrives, only once
- [ ] Sera's intro then unlocks the powers as before
- [ ] Save from before the mod was installed: Sera's "additional work" line is there on first load, with no save and reload
- [ ] Hire Sera before her intro and wait an hour: the line stays, also after dismissing her. A save where it was already lost gets it back within 15 game minutes
- [ ] Older save with the "Talk to Sera" objective: still there, and her intro works without a letter
- [ ] Older save with the board unlocked: no letter
- [ ] Without Relationship Dialogue Overhaul: Sera offers "Follow me. I need your help." in Mjoll's voice, and hiring her works. With a follower already and NFF off, she gives the "you already have someone" reply
- [ ] With RDO: still one "Follow me" line, and hiring works
- [ ] Hired Sera, without RDO: Wait, Follow me, trade, "I need you to do something" (and its commands) and "It's time for us to part ways" all show, in Mjoll's voice

### Sera's face and hair
Her face is exported in the 1.7 Creation Kit (Ctrl+F4 on `nffa_StarterNpc`, with only Skyrim.esm and NFFAdventures.esp loaded), then staged with `make sera-face`. The build log says whether her FaceGen shipped.
- [ ] No dark face, no neck seam, no grey skin; updo, light blue eyes
- [ ] Walk into the Bannered Mare on 1.6.1170 and on 1.7.104: no crash (1.7 can't read faces from the 1.6 Creation Kit)
- [ ] Fontana Di Trevi with its hairline and scalp, with and without KS Hairdo's installed (it's bundled)
- [ ] Save and reload, and walk out and back into the Bannered Mare: the hair stays
- [ ] HairShift on Sera: her mutation hair replaces Fontana Di Trevi
- [ ] Portrait booth photo of Sera shows the same face and hair
- [ ] Change her face in PluginGen without exporting again: build warns the FaceGen is stale and ships none

### Followers at home keep their gear

Use followers without an NFF outfit unless noted. Log: `KeepGear: installed` at startup, `KeepGear: … stays dressed` per follower, `OutfitKit: … put on:` for gear changes. Anyone already in their default outfit needs one Send or **Take unused** first.

- [ ] Mission ends while you are away, then go home: wearing what they left in, with no moment undressed
- [ ] Leave and re-enter twice: still dressed
- [ ] They go to bed and get up again: still dressed
- [ ] NPCs who aren't followers still change clothes for bed and load in normally
- [ ] Mission ends while you are in the house, and save → reload in the house: dressed
- [ ] Send a better piece from the board, then give another by trading: worn at once, still worn after re-entering
- [ ] Send a worse piece: stays in their bag; **Take unused** returns it and leaves the rest alone
- [ ] Recall a worn piece: next best goes on at once. Recall a spare: no change. Repeat with an NFF Normal outfit
- [ ] Shield + two-handed weapon: the two-hander goes on, and **Take unused** returns the shield
- [ ] Two rings: only the better one goes on and says Equipped. **Take unused** returns the other. Repeat with an NFF Normal outfit and **Apply outfit**: the better ring is the one they wear
- [ ] Party members don't change after trading
- [ ] A New Day New Duds Home outfit stays on

### Equipped means best gear

- [ ] Follower bathing (Diziet) or undressed far away: the card, Power and odds look the same as when dressed
- [ ] Send gear to someone bathing or in a scene: it goes on after they are done, not during
- [ ] Undressed when dispatched: dressed again soon after you are near them back home
- [ ] **Take unused**, then open Equipment: everything left says Equipped, or Backup for a bow (or an archer's other weapon and shield). Their Power doesn't change
- [ ] Custom follower with built-in armor you can't take: still listed as Equipped
- [ ] NFF Normal outfit: send a necklace you enchanted with a resistance. Its Power and that resistance go up by the same amount as for a follower without an outfit, and don't change after **Apply outfit**. The row says so in the Send window (count on missions only) and on the card (plain when worn)
- [ ] Recall it: Power and resistance drop back, and you get the enchanted copy
- [ ] Follower wearing resistance gear: their Skills tab shows the same resistance next to you and in another hold, and the roster's resistance filter finds them in both places. Also for a Nord (frost) and a follower with a resistance perk

### Dual wielding

The Send window says "Can dual wield" for followers whose combat style allows it (VelRosi and Clarynthe do).

- [ ] Send one of them two different one-handed weapons: both in hand, the weaker in the left and listed as **Equipped, off hand** at half Power
- [ ] Two of the same weapon: one row, **Equipped ×2**, both in hand. With one enchanted copy and one plain: two rows, both in hand
- [ ] Start a fight with them in the party: they swing both. Leave and re-enter, and save → reload: both still in hand
- [ ] Send a shield better than half the second weapon: it takes the left hand, and **Take unused** returns the weapon. Recall it: the weapon goes back. Repeat with an NFF Normal outfit
- [ ] Someone who can't dual wield: the second weapon isn't Equipped, and **Take unused** returns it
- [ ] Sword and bow, with arrows: the bow says Backup and stays after **Take unused**. They use it at range

### Copies and enchantments

- [ ] Carry a plain Silver Ring and two with different enchantments, one renamed: three rows in the Send window, with the right names and effect text (compare with your inventory). A tempered piece shows (Fine) and so on
- [ ] Send the weaker enchanted one: that one leaves your inventory, not another. Recall it: the same one comes back
- [ ] Wear one of them: only that one is missing from the list. Favorite one: only that one is hidden
- [ ] Give a follower all three, then **Take unused**: the best one stays and is the one they wear
- [ ] Search the Send window for "fire": finds items by their effect

### Energy and leave

Debug builds: pick followers on the Roster, then History → Debug → **Energy and R&R**. The log lines start with `Leave:`.

- [ ] **First, one follower:** Wear out. They turn up at the inn the board names, dressed, and sit, eat and wander there. Still there after 2 days of waiting, after save → reload, and after leaving and re-entering the inn. Use someone with an NFF home: until 0.61.3 they ran off to it. `NFF is sending … home` in the log may show once after loading an older save, but not again and again
- [ ] Use up someone's energy with a real mission: it pays out as normal, the report says where they went, and after the days staging promised (4 or more) they are home at 100%
- [ ] **Buy a round:** talk to a guest at an inn: "This round's on me. (50 gold)" is offered, one of four answers shows, 50 gold is gone and the roster shows a day less. Not offered again on that leave, with less than 50 gold, to anyone else, or after a reload; offered again on their next leave
- [ ] Set energy to 30% and stage them: the well turns yellow and staging says "is tired" with the risk. Send them out a few times (Force success): some come back injured or with an unwelcome mutation. The report shows **Injured**
- [ ] Injured on the roster: the energy bar reads **Injured** with the time left and fills as they heal, then goes back to **Energy**
- [ ] Hurt and worn out on the same mission: no separate injury, the leave is longer
- [ ] **Leave together:** Wear out two friends or lovers, one after the other: both at the same inn. A third friend joins them, a fourth goes elsewhere. Rivals and strangers get inns of their own. Stand in the inn of someone on leave and wear out their friend: the friend goes to another inn
- [ ] All 18 inns (`Leave: … to <inn>` in the log): nobody is stuck in furniture, behind the bar or in a private room
- [ ] Recruit someone on leave: they follow normally, stay blocked from missions, and go home when dismissed
- [ ] Be in the inn when the leave ends (End all leave): they don't vanish in front of you, and go home after you leave. Someone without an NFF home doesn't appear next to you: they go back to their own routine (`has no NFF home` in the log)
- [ ] Someone with AlcoholHabit on leave, from 17:00: `Vice: … off to bed`, and they sleep in a bed at the inn, then get up at 6 and wander there again. Try a new game and an older save
- [ ] Bring stuck followers to me (Config) and Reset all state while someone is on leave. Repeat with a custom follower with their own AI
- [ ] Sleep past the end of a mission and of the leave after it in one go
- [ ] Energy goes up at home, and not while in the party. Recall a mission early: costs only part, never leave
- [ ] Leave the board open on the Roster for 5 minutes with a big roster: it never shows "No followers", and no cards vanish and come back. Dismiss or recruit someone, then reopen the board: they are listed correctly
- [ ] Roster sorted by Energy or Power, one card's Equipment list scrolled down: leave it open while a mission ends, and stage someone. No card changes place and the list stays scrolled. Switching tabs, changing the sort, or closing and reopening the board sorts again
- [ ] Roster cards on Skills and on Equipment, for available followers and one on a mission: move the cursor on, across and off each, scroll the lists, and stage and unstage. Nothing goes blank
- [ ] Roster card → Skills: their spells are listed next to the resistances, highest Power first, and the counted ones add up to the spells part of the Power tooltip. Spells past the best 8 are dimmed. The list is as tall as the resistances and scrolls inside, and the school symbols show. Selecting a contract of another type reorders them
- [ ] Roster card of someone on leave: the energy row above the tabs reads **On leave** with the time left, the bar fills as days pass, and hovering explains energy. It goes back to **Energy 100%** when leave ends
- [ ] Sera runs out: she stays where she lives and hauls can still be claimed
- [ ] `drainScale` 0 in `scoring.json`: missions cost nothing
- [ ] Load a save from before 0.61.0: everyone at 100%, nothing else changed

To get to an inn, use its console command. Wear out everyone you want to test first: nobody is sent to the inn you are standing in.

| Inn | Command |
|---|---|
| The Bannered Mare | `player.moveto 1F88C` |
| The Drunken Huntsman | `player.moveto 1F88D` |
| Sleeping Giant Inn | `player.moveto 8AFC4` |
| The Bee and Barb | `player.moveto 44367` |
| The Winking Skeever | `player.moveto 10C073` |
| Silver-Blood Inn | `player.moveto 1F320` |
| Candlehearth Hall | `player.moveto 209D3` |
| New Gnisis Cornerclub | `player.moveto 209DA` |
| Windpeak Inn | `player.moveto 10FCC6` |
| The Frozen Hearth | `player.moveto 1EB7F` |
| Moorside Inn | `player.moveto 10DE51` |
| Dead Man's Drink | `player.moveto 7266A` |
| Four Shields Tavern | `player.moveto 20007` |
| Vilemyr Inn | `player.moveto 226AB` |
| Braidwood Inn | `player.moveto 20A08` |
| Frostfruit Inn | `player.moveto 65654` |
| Old Hroldan Inn | `player.moveto 1F7D2` |
| Nightgate Inn | `player.moveto 20059` |

### R&R trips and cures

- [ ] Finish a trip: everyone who went smiles (log: `Mood: … is happy`), and their roster card reads **Refreshed · 3 left**. Still so after save → reload, after changing cells, and after talking to them: their lips still move
- [ ] Stage one of them with two others: all three costs drop by the trip's percentage, and Dispatch takes what staging showed. Two boons on one team: only the higher counts, and only that one goes down
- [ ] Someone on leave can be staged for a trip, but not for a contract: pick a trip, stage them, pick a contract, and they are dropped. Cancel before Dispatch: they are still at the inn. Dispatch: they walk off and come back at 100%. Recall early: the rest of their leave is still there
- [ ] The report tells a story with somebody's name in it. History → Debug shows the bonds going up. Two rivals on a trip make up
- [ ] A notification names the trip when a card is posted. Sleep a day at a time: a trip about every other time
- [ ] Cancel before Dispatch keeps the boon as it was. After the third mission the smile and the label are gone
- [ ] A refreshed follower with a Magic Tattoos mood keeps the tattoo's expression
- [ ] Post R&R trip: the card is first on the board. Cancel, recall and complete one: gold and packed cures are right each time
- [ ] **+ cure** lists only what they have told you about. What you don't carry is greyed, with a hint
- [ ] Cure one each of overlay, hair, eyes, body, limp (`getav speedmult` before and after), Haunted and boon. Reload and take a booth photo after each
- [ ] Limp on a werewolf follower: `getav speedmult` is the same before and after a beast form. Also with FelTouched and `getav fireresist`, and after a second beast form. `BeastForm: … lost actor value` in the log means the change of race wiped one and it was put back
- [ ] Win an Alchemy contract: the haul has one new recipe note, and the report lists it. A failed or recalled one gives none
- [ ] Read a recipe note: the guild seal is stamped in the top right corner, and all the text fits on one page, down to "R&R trip". Longest: Forget-Me Draught. Sera's invitation (new game) has the seal too, on two pages
- [ ] The recipe isn't at the cooking pot before that, and is after, also with the note dropped and after a reload. An older save hides it again
- [ ] Sell the rest with a note still in the chest: you get the note
- [ ] Cook all 9 (console: set their `nffa_` globals to 1)
- [ ] `mutations.json`: move Insomnia to another item, add another mod's drink and a broken row. After a restart the picker shows the change and the log names the bad row

### Undressed followers

Debug builds write `NFFAdventures-gear.log` next to `NFFAdventures.log`. It survives restarts (4 files of 5 MB). Search it for `>>>`, then read that follower's earlier lines:

| Just before the `>>>` line | Meaning |
|----|----|
| `first look` is already `BARE` | Undressed in the save. They should get dressed (`[found undressed]`) once you are near them |
| `OFF` for everything at once, later `Gold Ring` on and off | Diziet's undressing mod: they bathed, and the ring is its cue to dress again. `[found undressed]` should follow within a minute |
| `worn N -> 0` from `inventory reset`, `save load reverts inventory`, `reset list` or `console` | The engine stripped them through a place `KeepGear` leaves alone |
| `allowed, worn N -> 0` with `teammate=true`, then `sent on mission` or `parked` | Stripped while in the party, and the party flag went before their armor was back on |
| `allowed` with `nffOutfitSlot` 0 or more, or `NFF outfit rebuilt` | The NFF outfit is blank, empty or half built |
| `before they counted as a follower` or `follower=false` | Dressed before our follower list was ready |
| `beast form ended`, or `race=000CDD84` just before | The werewolf form took it off and nothing put it back |
| `OFF ... stack #n` | Find `stack #n:` in the log: the DLL names show which mod did it. Scripts show up as plain `SkyrimSE.exe` |
| `NOT DRAWN` | Marked as worn, but the body doesn't show it |
| `NOTHING CARRIED` | The gear itself is gone, not just taken off |

---

## Appearance (already exercised)

- [x] **HairShift** — style swap (not color)
- [x] **ScarFace** / **ScarBurn** / **ScarClaw** — SFO overlays; fail-biased for burn/claw
| [X] | **BodyHeavy** | either | Chubby/BigTorso/breast/waist under `NFFA` (+0.15–0.55, ~2× targets). Soft on stealth. Solo again grows (after silent ×0.75 heal). Log: `BodyMorph: … Heavy intensity=`. |
| [x] | **TattooBrand** | either (tier ≥2) | WP body/face ink. |

---

## Appearance — next

Needs SKEE BodyMorph (body) or Override + pack textures (overlays).

| Done | Id | Success/Fail | Expect |
|---|---|---|---|
| [ ] | **MissingEye** | fail (tier ≥3) | SFO face eye scar. Stealth up / other down. |
| [ ] | **PaleEyes** | either (tier ≥3) | TC head + tint. |
| [ ] | **WereReal** (looks) | either (tier ≥3) | WP marks + dark brown hair + glowing yellow/amber eyes + SpeedMult +20. Combat / wilderness score bump. |
| [ ] | **DraugrTouched** | either (tier ≥3) | Pale blue glowing WP devil eyes / CO2 corruption on the body; SFO nose/mouth scars on the face. Undead tag bump. |
| [ ] | **SprigganMark** | either (tier ≥3) | Bright green glowing SFO body freckles. Wilderness bump. |
| [ ] | **HagravenBargain** | either (tier ≥4) | Mild Skinny 0.25 + sickly grey-olive hair tint + Arcane up / Social down. |
| [ ] | **Limp** | fail (tier ≥2) | No limp anim — SpeedMult −8 once + talk. |

---

## Vices / habits

| Done | Id | Expect |
|---|---|---|
| [ ] | **SkoomaHabit** | Activate with skooma on you: takes one, then 2 game hours of +15 speed / +100% stamina regen (won't take another meanwhile). Without: begs, then half a day of withdrawal: -10 speed, -50% stamina regen, sweaty, nervous fidget every 40-90s while standing still. |
| [ ] | **AlcoholHabit** | Ale: same take/beg and withdrawal, no high. Daily, `set gamehour to`: **8** sweaty (Wet Function), **13** drunk stance/walk (stops for combat, sitting, drawn weapon, then resumes), **17** goes to bed if at home with a bed within reach, up at **6**. In the party they never go to bed. Save/reload while drunk and while asleep; recruit a sleeper. Log: `Vice:`. |
| [ ] | **GamblingItch** | Mission gold loot skimmed when they return. |
| [ ] | **Insomnia** | Score hit on Nightlife-tagged offers; ashen hair tint. |
| [ ] | **BloodThirst** | Combat up / Social down; deep blood-red hair tint. |
| [ ] | **PhobiaCaves** / **PhobiaFire** / **PhobiaFalmer** / **PhobiaUndead** | Matching offer tags → refuse-style score hit. |
| [ ] | **ZealDivine** / **ZealDaedra** | Family score bias; ZealDivine white hair + white/ice/grey eyes; ZealDaedra dark-violet hair tint. |

---

## Gear / skills

| Done | Id | Expect |
|---|---|---|
| [ ] | **TrophyWeapon** | Vanilla-ish weapon on the follower. |
| [ ] | **CursedTrophy** | One of ten named weapons on the follower + combat score swing. Take it: the curse lifts and no second one appears, also after a reload. Give it to someone else: they get the curse. Same through the Normal chest. |
| [ ] | **DwemerScrap** | Dwemer-flavored weapon; Dig/Dwemer bias. |
| [ ] | **DamagedKit** | One weapon/armor removed from NFF Normal chest (or actor inv). |
| [ ] | **SkillQuirkCombat** / **Stealth** / **Arcane** / **Dig** / **Social** | One-shot family XP + score bias; Solo only rolls the quirk matching the mission family. Social also soft-swaps blue eyes. |

---

## Boons

| Done | Id | Expect |
|---|---|---|
| [ ] | **DivineFavor** | Ability + HealMysticFXS persist; Social bump. |
| [ ] | **ArcaneAttuned** | Ability + AbsorbBlueFXS; Arcane bump. |
| [ ] | **ShadowSoft** | Ability + Nightingale ghost shader; Stealth bump. |
| [ ] | **Woodswalker** | Ability + AbsorbGreenFXS; Wilderness bump. |
| [ ] | **BattleHardened** | No shader — combat XP once + Combat score bump. |
| [ ] | **LuckyCharm** | Dig score bump + green eyes (soft HeadPart match). No shader/ability. |

---

## Rare — vamp / were paths

| Done | Id | Expect |
|---|---|---|
| [ ] | **VampireReal** | Corpse wash + ashen hair + glowing vamp eyes when ValidRaces match. Sacrosanct → Blood Seed at first apply; nightlife/undead successes can unlock Brand → Garden → Scourge → Guillotine (~28%) + talk. Better Vampires only → looks only. Neither → Sanguinare. Legacy VampireCosmetic coalesces to Real. Nightlife/undead score bump. |
| [ ] | **WereReal** | WP marks + dark brown hair (`0x3C2414`) + glowing yellow/amber eyes + SpeedMult +20. Growl → Beastblood at first apply; wilderness successes unlock regen → speed → regen II → racial (~28%) + talk. Moonlight only → looks only. Neither/Growl → night party combat temp Beast Form (combat end / 2h cap); full Masser nights (sky phase days 1–3) while colocated → 2 game-hour Beast Form once per night; reverts on load/dispatch/strip. Legacy WereCosmetic coalesces to Real. |

---

## Bonds (not catalog Solo)

Send 2–3 followers together repeatedly (no Solo needed).

- [ ] Friend affinity rises on shared success
- [ ] Rival / lover thresholds fire talk
- [ ] Someone with a partner can find another; three who are all together have no third wheel
- [ ] Married → gold rings on both + marriage talk

---

## Persistence / edge

- [ ] Overlay mut re-rolls a *different* unused texture when Solo’d again (slot capacity allowing)
- [ ] BodyHeavy/Gaunt Solo again can still grow after ×0.75 heal; Muscle Solo grows with no heal; Heavy vs Gaunt exclusive
- [ ] Uneventful returns (no new body mut) visibly ease Heavy/Gaunt toward normal; no talk for heal alone
- [ ] Conflicting pairs don’t stack (opposite body directions; vamp vs were / washes; opposing zeals)
- [x] Portrait booth clone shows current hair / overlays / morphs
- [ ] Portrait booth clone shows MTF tattoos (NiOverride textures + live alpha/tint)
- [ ] Config → Photo booth poses: one table, ticked poses first, mod animations listed below unticked; tick a looping one (`mzinBatheA4_S0`), turn off two built-ins, close and reopen the board: choices kept
- [ ] Booth: Arms Crossed, Hands Behind Back, Pray and Bow Head show fully as soon as they are picked, without Space. Holding Space doesn't restart them. From each one, go to Stand, Examine and an imported pose: arms don't stay crossed and the next pose plays. Same while holding Space and switching quickly
- [ ] Config → Photo booth poses: names read well, with the real one on hover; **Hide scenes** drops the `scene` rows but keeps ticked ones; clearing a renamed label brings the tidy one back
- [ ] Booth: for each of those four the log has `Portrait pose … -> true, arm turned N deg`; `false`, or a turn near 0, means it didn't play
- [ ] Config → Photo booth poses: the source dropdown starts at All sources and lists Built in and each mod; it combines with search and Hide scenes; clicking a source name in a row picks it, clicking again goes back to all
- [ ] Booth: photograph in another pose and expression, then Retake, twice: both are kept. Photograph someone else afterwards: starts at the first pose and Neutral
- [ ] Booth hints: the pose shows its place (`3 / 12`), right after going past either end too
- [ ] Booth: the turned-off poses are gone and the imported one plays and holds. From it, go to Stand, a built-in and another imported pose: no T-pose, no leftover prop, expression kept, and no `fresh copy` line in the log for a pose change
- [ ] Booth: nobody stands in T-pose. `has no body` in the log means a copy came up with a dead animation graph and was replaced (as an error: every try failed)
- [x] Booth: Sera, several times in one session, and again after an imported pose: she poses. `3D up after … (N reloads)` in the log says how many copies it took (usually 1 for her, 0 for others). Before the 300 ms opening pause (0.57.1), every first copy needed replacing on 24 Dec 2026: compare. No crash in the seconds after a swap or after closing the booth
- [ ] Booth: a pose marked `once` plays on while Space is held and freezes where it is released. Tap Space many times: no T-pose, no "didn't play" hint
- [ ] Add a made-up name in Config: the booth shows "This pose didn't play" and the next pose still works
- [ ] Config → **Hide the follower's shield in photos**: with it on, a follower with a shield has none in the booth, through pose changes, holding Space and Retake; the real one still wears it afterwards. Off again: the shield is back. The choice survives reopening the board
- [ ] Booth copies and saves: photograph several followers, save (also within a second of closing the booth), quit, reload: nobody in T-pose. The log says how many `booth copies on record`; `came back with the save` means one was saved alive and then removed. At save time, `N had lost their deleted mark, N of those still have` should be 0 and 0; `can't be marked deleted` means the fix failed. Each deletion logs `persistent=` and `marked=` before and after, then checks again for 5 seconds (`lost its deleted mark by check N`). The session before is in `NFFAdventures.1.log`
- [ ] Config → **Stuck followers** (also in a `make package` build, where History is hidden): with an NFF follower who isn't on a mission moved into the holding cell (`prid` them, then `moveto` the marker, local ID 831 in NFFAdventures.esp), the button brings them to you, visible and moving. Followers on a mission stay away. With nobody stuck: "No stuck followers found"
- [ ] Config → **Stuck photo copies**, in a save with old ones (Lair of Succubi, Sleeping Giant Inn): Find names them, Remove clears them, real followers stay. Save and reload: still gone. With none near: "None found near you"
- [ ] Every pose off: the booth offers only Stand. Accepting a photo in an imported pose adds 1 to `boothCustomPosePhotos` (History → Stats)
- [ ] Photo with HDR Display on (Open Shaders or Community Shaders) matches the screen, not washed out; log says `Portrait frame format 24: HDR`
- [ ] Photo with HDR Display off, settings saved, looks as before; log says `SDR`
- [ ] `mutations.user.json` with `VampireReal` at 0: Config lists **Your mutations.user.json** with `1 turned off`, the log says `VampireReal is off`, and Solo on VampireReal gives nothing. Break the JSON and restart: the game starts normally and that row names the line. Delete the file: no row. `make live` leaves the file alone
- [ ] Second mutation on same return (~12%) when not Solo’d

---

## Not ready / skip for now

- Hair **color** (HairShift is cut/style only) — see `outstanding-tasks.md`
- Better Vampires spell integration; vampire fangs (no vanilla teeth HeadPart); Growl Call of the Blood / werebear
- Limp idle animation
- Magelight player-facing trait panel (debug History only when `NFFADVENTURES_DEBUG` is ON)

Catalog source: `Data/SKSE/Plugins/NFFAdventures/mutations.json`. Design notes: `doc/MUTATIONS.md`.
