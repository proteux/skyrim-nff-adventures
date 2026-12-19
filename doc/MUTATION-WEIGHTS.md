# Mutation catalog weights

Source of truth: `data/SKSE/Plugins/NFFAdventures/mutations.json` (shipped to `Data/SKSE/Plugins/NFFAdventures/mutations.json`). Embedded into the DLL at build time as a fallback.

Board → **Config** builds its weight sliders from that file (grouped by `group`). Editing the JSON and restarting Skyrim updates rolls + Config without a UI change. New effects still need a `MutId` + apply hook in C++.

Used only after the any-effect gate succeeds (see README). Relative share among entries still in the pool after tier / success-fail filters; matching offer tags multiply weight by `tagBias`. `familyBias` and `failWeightMult` apply as listed in the JSON.

Skill quirk is one slot — which id depends on mission family (`skillFamily` on each SkillQuirk* row).

See the JSON for the live table (weight, minTier, onSuccess/onFail, tag bias, overlays, cryptic/reveal text).

## Boon persist shaders

| MutId | Ability (ESP) | Vanilla Hit Shader |
|---|---|---|
| DivineFavor | `nffa_DivineFavorAb` (0x841) | HealMysticFXS `0x04E220` |
| ArcaneAttuned | `nffa_ArcaneAttunedAb` (0x843) | AbsorbBlueFXS `0x0ABF08` |
| ShadowSoft | `nffa_ShadowSoftAb` (0x845) | GhostFXShaderNightingale `0x0C5EF7` |
| Woodswalker | `nffa_WoodswalkerAb` (0x847) | AbsorbGreenFXS `0x0ABF07` |
| BattleHardened | — | none |
| LuckyCharm | — | none |
