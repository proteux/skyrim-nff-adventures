---
name: Live actor booth
overview: Phase 0 showed Sera’s clone recovers head and poses; Mona’s head recovers but bones never move (handLat frozen). Drop PlaceAtMe clones and booth the live subject so FaceGen and the anim graph stay the ones that already work.
todos:
  - id: snapshot
    content: Add subject snapshot/restore (pos, AI, drawn, package pin) on Begin/End/Abandon/OnSave
    status: pending
  - id: retarget
    content: Point placement, pose, expression, SMP, framing at target_; remove PlaceAtMe clone path
    status: pending
  - id: strip-face-repair
    content: Remove EnsureCloneFaceHead / remesh / recover; keep HealSubjectFace only if still needed
    status: pending
  - id: verify-capture
    content: Confirm Take/Capture stems and booth UI still key off real FormID
    status: pending
  - id: cleanup-verify
    content: Strip debug logs, bump VERSION, make live; verify Sera + Mona
    status: pending
isProject: false
---

# Live-subject portrait booth

## Phase 0 verdict

| | Sera (`FE23D821`) | Mona (`FE1E7800`) |
|---|---|---|
| Head after soft clear | 2 → **11** (`faceNode` true) | 0 → **10** (`faceNode` true) |
| Remesh | none | none |
| Pose bones | `handLat` moves (15→34 across idles) | **`handLat` stuck ~22.98** every pose |

So dropping remesh fixed FaceGen for both. Mona’s failure is **clone anim graph / PlayIdle no-ops on bones**, not a missing head. Further clone remesh/recover work will not help Mona.

**Yes — placing the real actor is the better approach** for pose reliability: the subject already has a working FaceGen head and a working behavior graph. Clones buy isolation but reintroduce PlaceAtMe FaceGen + graph breakage we have spent weeks papering over.

## Approach

Rewrite the booth subject path in [`src/portrait/Stage.cpp`](m:/Repositories/personal (github)/skyrim-nff-adventures/src/portrait/Stage.cpp) / [`Stage.h`](m:/Repositories/personal (github)/skyrim-nff-adventures/src/portrait/Stage.h) to **stage `target_` itself** instead of `PlaceObjectAtMe` + `copy_`.

```mermaid
flowchart LR
  begin[Begin] --> snap[Snapshot subject]
  snap --> place[Move subject in front of camera]
  place --> hide[HideOthers]
  hide --> pose[PlayIdle / expression on subject]
  pose --> capture[Capture stem from real FormID]
  capture --> restore[Restore snapshot on End]
```

Keep unchanged: Magelight hints/review, `Capture`, first-person framing, Space=live settle, Q quit, mutation apply on the subject (already the real NPC), INI/settings.

## Snapshot / restore (required)

On `Begin`, store and later restore:

- Cell + position + angle (or `MoveTo` home marker equivalent)
- AI enabled, weapon drawn, collision
- Package / DoNothing pin state (reuse `PinDoNothing` / existing park hooks if already used)
- Any booth-only skin slot clears (prefer **none** on live path — subject head already works)

On `End` / `Abandon` / load: restore before unlocking controls. Reuse patterns from `HealSubjectFace`, `LeaveScene`, NFF park if present.

## Code surgery (concrete)

1. **Replace clone lifecycle** — Remove or no-op `SpawnCopy`, `DeleteCopy`, clone faction mark/sweep for the booth subject. `copy_` / `copyId_` become aliases of `target_` / `targetId_` during the session (or delete clone fields and point all pose/expression/SMP paths at `target_`).
2. **Placement** — Retarget `PlaceCopyInFront` to move `target_` (same camera-relative math). Reframe in `BoothTick` as today.
3. **Delete face-repair path** — Remove `EnsureCloneFaceHead`, `faceRemeshed_`, `poseRecoverTicks_` remesh recovery, soft-slot clear for clones. Live subject does not need them.
4. **Pose / expression** — Keep `ApplyPose` / `WriteExpression` / `SettleAnim` / `FreezeClone` (AI off) but operate on the subject. Soft SMP rebind stays.
5. **HideOthers** — Continue hiding other actors; do **not** hide the subject.
6. **Capture** — `Take()` already stems from the real actor FormID; verify it still targets the staged subject, not a deleted clone id.
7. **Cleanup** — Strip agent NDJSON instrumentation in `Stage.cpp` once Mona+Sera both pass; bump `VERSION`.

## Risks and mitigations

- **Leaving subject stuck** — Snapshot must restore on every exit path (`End`, `Abandon`, `OnSave`, Fail). Prefer restore-first in `LeaveScene`.
- **NFF / packages stealing AI** — Keep DoNothing pin while booth active (already used for clones).
- **Player sees teleport** — Subject moves briefly; hide others + first-person already mask most of it. Acceptable for booth.
- **Shared SkinNaked clears** — Do not clear ARMO slots on the live path (avoids mutating live equipment defs).

## Success criteria

- Sera: still good head + poses (regression check).
- Mona: poses change visibly (`handLat` / eye check); head remains correct.
- Esc/Q/load leaves Mona/Sera at prior position with AI/weapons restored.
- No `PlaceAtMe` portrait clones left behind (faction sweep can remain as safety for old leftovers).
