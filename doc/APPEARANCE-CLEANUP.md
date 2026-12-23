# Appearance / booth cleanup & refactor notes

Parked work from the portrait-booth mut sync effort (through ~0.31.8). Come back when adding visual muts or touching booth clone sync.

## Current pattern (keep)

**Channels + one apply pipeline — not a per-MutId interface.**

| Layer | Role |
|-------|------|
| Catalog (`mutations.json` / `MutDef`) | Data channels: overlays, `hairTint`, `eyes` keyword |
| `ApplyAppearanceVisuals(actor, state, AppearanceKind)` | Single visual entry for live + booth |
| `AppearanceKind::Booth` flags | Safer opts only: no overlay rebuild, grace bypass, no eye remesh, HairShift-only remesh |
| BodySync mirrors | Foreign layers PlaceAtMe does not inherit: OBody preset, non-OBody SKEE morphs, MTF overlays, MTF eye glow, subject alpha |

Do **not** introduce `IMutation` / virtual `Apply()` per MutId. Other mods add muts as data ([MUTATION-PACKS.md](MUTATION-PACKS.md)), and score, stats and abilities are data too; those are intentionally off the booth.

Enforcement for new muts: [MUTATIONS.md](MUTATIONS.md) Extending checklist — “looks different?” must go through `ApplyAppearanceVisuals` (or a helper it already calls).

## What landed

- Booth reapplies NFFA mut appearance instead of subject-mirroring soft hair tint.
- Removed `ApplyHairTintToClone` / `ApplyEyesToClone` / `ApplyOverlaysToClone` parallel lists.
- FaceGen-ready settle in booth (`ActorHasFaceGraph` + `TrySettleCloneAppearance`); no unconditional `RequestFaceGenRebuild` on open (that remeshed custom hair).
- MTF eye glow copy (`CopySubjectEyeGlowToClone`); non-glow eyes muts no longer clear Eye-node emissive.
- Haunted opacity in shared appearance path; BodySync also mirrors subject `GetAlpha`.

## Cleanup backlog

Do these when next in this area; not blocking.

### Code hygiene

- [ ] Confirm `RequestFaceGenRebuild` has no other call sites that remesh booth clones by accident.
- [ ] `SyncHauntedOpacity` is called from shared visuals *and* still from `ApplyFollower` after defer — fine (idempotent); optionally document why both exist (deferred apply skips visuals until 3D/grace).
- [ ] Trim dead helpers left from the subject-mirror tint era in `HairTintApply.cpp` if any remain unused.
- [ ] Booth logging is noisy (`booth appearance` every resync pass) — gate behind `NFFADVENTURES_DEBUG` or settle-only once FaceGen is ready.
- [ ] `ForceFadeVisible` vs `Actor::SetAlpha` (Haunted): different systems; note in code if fade ever fights opacity again.

### Channel consolidation (optional)

Prefer catalog fields over one-off `Has(MutId)` when a *family* of looks grows:

- [x] (0.56.0) Haunted-style opacity → optional `MutDef` / JSON `opacity` (or similar) applied in `ApplyAppearanceVisuals`, so new fade muts don’t need a dedicated switch.
- [x] (0.56.0, `morphs`; the three stacking shapes stay in code) Body morph targets → data-driven morph list on `MutDef` instead of hard-coded Heavy/Gaunt/Muscle blocks in `ApplyBody` (only if we add more body shapes).
- [ ] New eye *tokens* still need `AliasesFor` / curated TextureSets in `EyesApply.cpp` — keep that as the extension point; don’t special-case booth.

### Booth / foreign layers

- [ ] Re-test: Sera Halden MTF tattoo eye glow, Meira FaceGen hair style unchanged, Venus Haunted alpha.
- [ ] Overlay copy is still Papyrus-async (`CopyOverlaysFrom` + delayed show); if booth tattoos flake, consider sync SKEE write or settle-gated re-copy after FaceGen (same pattern as mut settle).
- [ ] Followers with **no mut ledger row** skip `ApplyBoothAppearance` but still get BodySync mirrors — OK; if a mut visual is missing, check ActorKey / ledger membership first.

### Docs / tests

- [ ] [TESTING.md](TESTING.md) booth rows: mark MTF tattoos / eye glow / Haunted alpha / FaceGen hair preserved.
- [ ] Optional: unit-facing note that `AppearanceKind` is the only booth vs live branch for mut visuals (no second effect list).

## Explicit non-goals (for now)

- Per-mutation OOP interface / plugin registry.
- Moving all NiOverride writes off Papyrus (timing polish only if booth flakes).
- Auto re-capture portraits when appearance changes.
- Applying AV/boons/gear/vamp-were ladders on the temporary booth clone.

## Touch points

- `src/mutation/Apply.cpp` — `ApplyAppearanceVisualsImpl`
- `src/mutation/Apply.h` — `AppearanceKind`
- `src/mutation/EyesApply.*` — `EyesApplyOpts`, `CopySubjectEyeGlowToClone`
- `src/mutation/OverlayApply.*` — `ApplyOverlays(..., rebuildAssignments)`
- `src/mutation/HairTintApply.*` — soft tint + FaceGen helpers
- `src/portrait/BodySync.cpp` — foreign mirrors
- `src/portrait/Stage.cpp` — FaceGen-ready settle, no remesh-on-open
- `doc/MUTATIONS.md` — Extending checklist
