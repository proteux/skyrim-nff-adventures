# Making a mutation pack for NFF Adventures

Followers sometimes come back from a mission changed: scarred, superstitious, blessed. A mutation pack adds your own changes. Most packs are a single JSON file, with no plugin and no scripts.

## Quick start

1. Create `Data/SKSE/Plugins/NFFAdventures/mutations/mypack.json`:

```json
{
  "schema": 1,
  "id": "mypack",
  "name": "My Pack",
  "author": "You",
  "version": "1.0",
  "mutations": [
    {
      "id": "RiverLegs",
      "label": "River legs",
      "weight": 1.0,
      "reveal": ["Three days wading upstream. My legs have never been stronger."],
      "power": [{ "tags": ["wilderness"], "mult": 1.08 }]
    }
  ]
}
```

2. In `Data/SKSE/Plugins/NFFAdventures.ini`, under `[Packs]`, set `AuthorMode=1`. If the file has no `[Packs]` section (it came from an older version), add both lines.
3. Start the game, open the board and go to **Config → Add-ons**. Your pack should be listed without warnings.
4. Use **Give** to put the mutation on a follower, then talk to them.
5. Edit the file and press **Reload packs**. No restart needed.

Point your editor at `mutation-pack.schema.json`, in the same folder, for autocomplete and error checking. Comments are allowed in the JSON.

## Rules that will save you trouble

- **Never rename an `id` after release.** Saves store `mypack:RiverLegs`. Change `label` instead.
- **Choose a distinctive pack `id`**, using letters, digits and underscores. If two packs share one, the second doesn't load.
- **Ship only your own file.** Don't include or edit `mutations.json`.
- **Don't copy another mod's textures** without permission. You can point to them where they are installed.
- **Uninstalling is safe.** The effects go away, and come back if the pack is reinstalled.

## Pack fields

| Field | What it does |
|---|---|
| `schema` | Always `1` |
| `id`, `name`, `author`, `version` | Who you are. `name` groups your mutations on the board |
| `requires` | Plugins the whole pack needs. If one is missing, the pack is off |
| `uses` | Optional things to list under Add-ons: `plugin`, `dll` or `texture`, with a `label` and `note`. Information only |
| `mutations` | Your mutations |
| `extend` | Additions to built-in mutations |

## Mutation fields

### When it happens

| Field | What it does |
|---|---|
| `weight` | Share of the common pool, 0–10. Built-ins run from 0.1 (rare) to 4 (common) |
| `chance` | `{ "success": 0.3, "fail": 0.5 }`: its own roll instead of the pool. A follower gets at most one of these per mission |
| `minTier` | Lowest mission tier, 1–5 |
| `onSuccess`, `onFail` | Set to `false` to rule out that result |
| `tag`, `tagBias` | More likely on missions with this tag, multiplied by `tagBias` |
| `familyBias` | Multiplier by mission type: `{ "Combat": 2.5 }` |
| `failWeightMult` | Extra multiplier after a failure |
| `who` | Which followers can get it |
| `requires` | Plugins this one mutation needs |

**Pool or own roll?** Use `weight` for lasting changes: they are rare and compete with the built-ins. Use `chance` for short, common things like dirt or a hangover.

**Tags:** `undead`, `falmer`, `dwemer`, `nightlife`, `wilderness`, `cave`, `fire`, `frost`, `daedra`, `divine`.
**Mission types:** `Combat`, `Stealth`, `Arcane`, `Dig`, `Social`.

### What the player reads

| Field | What it does |
|---|---|
| `label` | Name in the Power tooltip |
| `cryptic` | One vague line that never gives it away |
| `reveal` | What the follower says when asked, one picked at random. A line can be text or `{ "text": "...", "who": {} }`. Matching `who` lines win |
| `talk` | `false` for no conversation. Good for things you can see |

Write reveals in first person, short and spoken. Text is one language only.

### What it does

| Field | What it does |
|---|---|
| `power` | Changes the follower's Power on missions |
| `stats` | Flat bonuses or penalties: `{ "Sneak": -5 }` |
| `abilities` | Constant abilities from a plugin: `"MyMod.esp\|0x800"` |
| `skillXp` | One-time training: `{ "family": "Arcane", "points": 2 }` |
| `items` | One-time gifts: `{ "form": "MyMod.esp\|0x801", "count": 1 }` |

Each `power` rule is one of:

```json
{ "mult": 0.95 }
{ "family": "Social", "mult": 0.9, "otherwise": 1.02 }
{ "tags": ["undead"], "mult": 1.1 }
{ "tags": ["cave"], "fear": true }
```

`mult` runs from 0.5 to 1.5, and so does a follower's total. Built-ins mostly stay between 0.9 and 1.1. `fear` drops them to 55% on matching missions and ignores every other bonus.

`stats` accepts `Health`, `Magicka`, `Stamina`, `CarryWeight`, `SpeedMult`, `ResistFire`, `ResistFrost`, `ResistShock`, `ResistMagic`, `ResistPoison`, `ResistDisease`, and the 18 skills by their in-game names without spaces (`OneHanded`, `Archery`, `Speech`).

### How it looks

| Field | What it does |
|---|---|
| `overlays` | Designs for `face`, `body`, `hands` and `feet` |
| `morphs` | Body sliders: `{ "Skinny": 0.25 }`. Names depend on the body mod |
| `opacity` | 0.2–1 |
| `hairColorForm` | A hair color from a plugin |
| `eyes` | `blue`, `green`, `white`, `yellow`, `vampire`, or part of an eye part's editor id |

```json
"overlays": {
  "priority": 3, "tint": "0x5A0A0A", "alpha": 0.9,
  "face": [{ "kind": "file", "name": "MyMod/Marks/{sex}/Face" }]
}
```

- `file` starts at `Data/Textures`; `texture` starts at `Data/Textures/Actors/Character`. Leave off `.dds`.
- `{sex}` becomes `F` or `M`. Leave it out if one file fits both.
- List each design under the area it was painted for.
- A follower has 6 face, 6 hand, 6 foot and 12 body slots, shared with every other overlay mod. Lower `priority` wins when they run out. Scars use 1, so 3 is polite.
- A missing texture only skips the look. Overlays and morphs need RaceMenu.

### How it ends or changes

| Field | What it does |
|---|---|
| `lastsDays` | Wears off after this many game days. Leave it out for permanent |
| `endsOnEffect` | Ends while one of these magic effects is active on a nearby follower. Add `lastsDays` too, as unloaded followers aren't checked |
| `becomes` | Turns into another mutation in your pack: `{ "id": "Next", "afterDays": 3, "chance": 0.5 }` or `{ "id": "Next", "onRepeat": true }` |
| `replaces` | Pushes these out instead of being blocked by them |
| `conflicts` | Can't exist alongside these |
| `exclusive` | Only one mutation per group. Names are private to your pack, except the shared `skin`, `body` and `grime` |

A plain id means your own pack first, then a built-in. Use `otherpack:Name` for another pack.

### Choosing followers with `who`

```json
"who": { "race": ["KhajiitRace"], "sex": "female", "not": { "mutation": ["VampireReal"] } }
```

Fields: `race`, `keyword`, `sex`, `faction`, `spell`, `follower`, `mutation`, and `not`. A list means any of these; separate fields must all match. Under `not`, any one match rules the follower out. `follower` takes the placed actor or its base. It is checked when a mutation is gained, so nobody loses one by changing later. List vampire races separately, such as `NordRaceVampire`.

## Adding to a built-in

```json
"extend": [
  { "id": "ScarFace", "weight": 5, "reveal": ["A new line."],
    "overlays": { "face": [{ "kind": "file", "name": "MyMod/Scars/Cheek" }] } }
]
```

You can change odds and add lines or designs. You can't change what a built-in does.

## Scripts

You only need Papyrus for things JSON can't do, such as reacting to another mod's own events. Compile against `nffa_Mutations.psc`, which ships with NFF Adventures. Don't include it in your mod.

| Function | Returns |
|---|---|
| `GetVersion()` | API version |
| `IsKnown(id)` | Whether that mutation is loaded |
| `HasMutation(actor, id)` | Whether they have it |
| `GetMutations(actor)` | All their ids |
| `AddMutation(actor, id, tellPlayer)` | `true` if added |
| `RemoveMutation(actor, id)` | `true` if removed. Never works on `VampireReal` or `WereReal` |
| `WhyNot(actor, id)` | Why an add would be refused |

Use full ids. Only followers managed by Nether's Follower Framework can have mutations.

```papyrus
Scriptname MyPackAlias extends ReferenceAlias

Event OnInit()
	RegisterForModEvent("NFFA_MutationGained", "OnGained")
EndEvent

Event OnPlayerLoadGame()
	RegisterForModEvent("NFFA_MutationGained", "OnGained")
EndEvent

Event OnGained(String asEvent, String asId, Float afTier, Form akFollower)
	If asId == "mypack:RiverLegs"
		; your code
	EndIf
EndEvent
```

`NFFA_MutationLost` works the same way.

## Troubleshooting

| Problem | Check |
|---|---|
| Pack not listed | The file is in the `mutations` folder and ends in `.json` |
| Listed with warnings | Each warning names the mutation and field |
| Never appears | Too low a `weight`, or `minTier`, `who`, `onSuccess`/`onFail` rule it out. Use **Solo** |
| Give is refused | The reason is shown: usually a conflict, a full group or `who` |
| No visible change | RaceMenu, the texture path, `{sex}`, or full overlay slots |
| Ability missing | The id after the plugin name, without its load order digits |

The log is `Documents/My Games/Skyrim Special Edition/SKSE/NFFAdventures.log`.

## Sample ideas

### JSON only: good first packs

- **Camp cook.** Comes home a better cook. `power` +5% on `wilderness`, one-time `items` of food, `talk` on.
- **Sea legs.** `CarryWeight` +15, a small Social penalty for the smell of fish, `lastsDays` 5.
- **Sworn off drink.** `conflicts` with `AlcoholHabit`, small Social penalty, better on `divine` missions.
- **Dwemer tinnitus.** After `dwemer` missions: `Sneak` -5, +8% on later `dwemer` missions because they know the sounds.
- **More scars.** Only `extend`: new designs and lines for `ScarFace`, `ScarClaw` and `ScarBurn`.
- **Marsh fever.** An illness with stages, shown below.

```json
{
  "schema": 1,
  "id": "marshfever", "name": "Marsh Fever", "author": "Sample", "version": "1.0",
  "mutations": [
    {
      "id": "Chills", "label": "Chills",
      "chance": { "success": 0.05, "fail": 0.12 }, "tag": "Wilderness", "tagBias": 2,
      "who": { "not": { "race": ["ArgonianRace", "ArgonianRaceVampire"], "mutation": ["VampireReal", "marshfever:Hardened"] } },
      "reveal": ["It's nothing. Just cold. Is it cold in here?"],
      "power": [{ "mult": 0.95 }],
      "exclusive": ["fever"],
      "becomes": { "id": "Fever", "afterDays": 3 }
    },
    {
      "id": "Fever", "label": "Marsh fever", "weight": 0,
      "reveal": ["I saw my mother by the bed. She's been dead ten years."],
      "power": [{ "mult": 0.8 }],
      "stats": { "Stamina": -30 },
      "exclusive": ["fever"],
      "becomes": { "id": "Hardened", "afterDays": 5 }
    },
    {
      "id": "Hardened", "label": "Survived the marsh", "weight": 0,
      "reveal": ["Fever broke in the night. I don't think much can kill me now."],
      "power": [{ "tags": ["wilderness"], "mult": 1.08 }],
      "stats": { "ResistDisease": 50 },
      "exclusive": ["fever"]
    }
  ]
}
```

### JSON with textures or a small plugin

- **Blood and dirt.** Grime that builds up and washes off.
- **War paint.** A victory leaves them painted for a few days. Own designs per race through `who`, Combat +5%.
- **Soul-scorched.** After `daedra` missions: a glowing mark, an ability with a faint shader, weaker with people.
- **Guild ink.** Tattoos only for members of a chosen `faction`.
- **Real limp.** An ability on a new mutation that an Open Animation Replacer pack uses as its condition.

### With scripts

- **Healer's visit.** A priest adds a dialogue option that calls `RemoveMutation` for a price.
- **Quest reward.** Finishing your quest calls `AddMutation` on the follower who came along.
- **Companion voices.** Your follower mod listens for `NFFA_MutationGained` and plays a recorded line when it's them.
- **Bathing or needs mods.** Listen for the other mod's event, then add or remove a mutation.

### Balance tips

- Pair a cost with a benefit. Interesting beats strong.
- Aim for one lasting mutation per theme, not ten.
- If it lasts a day or two, skip the talk or keep it to one line.
