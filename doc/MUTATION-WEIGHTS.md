# Mutation catalog weights

Base weights from `Catalog.cpp` `BuildWeights`, highest first. Used only after the any-effect gate succeeds (see README). Relative share among entries still in the pool after tier / success-fail filters; matching offer tags multiply weight by the bias listed.

Skill quirk is one slot — which id depends on mission family (`SkillQuirkCombat` / `Stealth` / `Arcane` / `Dig` / `Social`).

| Weight | Effect | Min tier | On success | On fail | Tag bias |
|---:|---|---:|:---:|:---:|---|
| 4.0 | ScarFace | 1 | yes | yes | — |
| 3.0 | HairShift | 1 | yes | yes | — |
| 2.5 | ScarBurn | 1 | no | yes | Fire ×3 |
| 2.5 | ScarClaw | 1 | no | yes | Wilderness ×2.5 |
| 2.5 | TrophyWeapon | 1 | yes | no | — |
| 2.0 | DamagedKit | 1 | no | yes | — |
| 2.0 | SkillQuirk (family) | 1 | yes | no | — |
| 1.2 | BodyMuscle | 2 | yes | no | — |
| 1.0 | BodyHeavy | 1 | yes | yes | — |
| 1.0 | BodyGaunt | 1 | no | yes | — |
| 1.0 | BattleHardened† | 2 | yes | no | Combat family ×2.5 |
| 0.9 | Limp | 2 | no | yes | — |
| 0.9 | PhobiaCaves | 1 | no | yes | Cave ×3 |
| 0.9 | LuckyCharm† | 2 | yes | no | Dig family ×2.5 |
| 0.8 | PhobiaFire | 1 | no | yes | Fire ×3 |
| 0.7 | PhobiaFalmer | 2 | no | yes | Falmer ×4 |
| 0.7 | PhobiaUndead | 2 | no | yes | Undead ×4 |
| 0.6 | TattooBrand | 2 | yes | yes | — |
| 0.55 | AlcoholHabit | 1 | yes | yes | — |
| 0.55 | Frostbitten | 2 | no | yes | Wilderness ×2 |
| 0.5 | Insomnia | 2 | no | yes | — |
| 0.5 | DivineFavor | 2 | yes | no | Divine ×3 |
| 0.45 | GamblingItch | 2 | yes | yes | — |
| 0.45 | ArcaneAttuned† | 2 | yes | no | Arcane family ×2.5 |
| 0.45 | ShadowSoft† | 2 | yes | no | Nightlife ×2.5; Stealth family ×2 |
| 0.4 | DwemerScrap | 3 | yes | no | Dwemer ×4 |
| 0.4 | Woodswalker | 2 | yes | no | Wilderness ×3 |
| 0.35 | SkoomaHabit | 2 | yes | yes | Nightlife ×2.5 |
| 0.35 | CursedTrophy | 3 | yes | yes | Daedra ×2.5 |
| 0.3 | MissingEye | 3 | no | yes | — |
| 0.3 | ZealDivine | 2 | yes | no | Divine ×3 |
| 0.3 | ZealDaedra | 3 | yes | yes | Daedra ×3 |
| 0.25 | TattooRitual | 3 | yes | yes | Daedra ×3 |
| 0.25 | BloodThirst | 3 | yes | yes | Undead ×3 |
| 0.22 | FalmerScarred | 3 | no | yes | Falmer ×4 |
| 0.2 | PaleEyes | 3 | yes | yes | Undead ×2 |
| 0.18 | DraugrTouched | 3 | yes | yes | Undead ×3 |
| 0.15 | SprigganMark | 3 | yes | yes | Wilderness ×3 |
| 0.12 | WereCosmetic | 3 | yes | yes | Wilderness ×3 |
| 0.12 | VampireCosmetic | 4 | yes | yes | Undead ×3 |
| 0.1 | HagravenBargain | 4 | yes | yes | Daedra ×2 |
| 0.04 | VampireReal | 5 | yes | yes | Undead ×4 |
| 0.03 | WereReal | 5 | yes | yes | Wilderness ×4 |

† Base weight shown; family multiplier applied in `BuildWeights` when the mission family matches.

Failures also ×1.4 on ScarFace, ScarBurn, ScarClaw, Limp, and DamagedKit after filters.

## Boon persist shaders

| MutId | Ability (ESP) | Vanilla Hit Shader |
|---|---|---|
| DivineFavor | `nffa_DivineFavorAb` (0x841) | HealMysticFXS `0x04E220` |
| ArcaneAttuned | `nffa_ArcaneAttunedAb` (0x843) | AbsorbBlueFXS `0x0ABF08` |
| ShadowSoft | `nffa_ShadowSoftAb` (0x845) | GhostFXShaderNightingale `0x0C5EF7` |
| Woodswalker | `nffa_WoodswalkerAb` (0x847) | AbsorbGreenFXS `0x0ABF07` |
| BattleHardened | — | none |
| LuckyCharm | — | none |
