# w43-milestone-update — status

Task: refresh milestone evidence in `docs/fleet/VERIFIED_MILESTONES.md`
after root verified the w41 second-kill XP66 evidence and actually committed
the cinematic foundation `2f89227`. Docs-only: no code, no boots, no
aggregate, no artifact regeneration, no git writes, no new tests for docs.
Owned: `docs/fleet/VERIFIED_MILESTONES.md`, this status file,
`docs/fleet/outbox/w43-milestone-update.md`, ignored
`build/w43-milestone-update/`.

## What was done

All claims restated from the owners' completed statuses, the wave 42/43
rosters, and the sealed runs they cite; milestones 1–15 preserved as
history. Deliberately still **no completion percentage**, and active
wave-43 tasks are nowhere counted as done.

- **Header/attribution**: retitled "waves 31–39" → "waves 31–42"; added
  this refresh's attribution (root-verified [GAMEPLAY_TARGET_W41.md] second
  kill, actual commit `2f89227`, and the five completed owner statuses).
- **Ownership refresh (intro)**: boot succession extended with
  w41-targeted-gameplay (terminal, three runs); **w43-xp66-reload is the
  sole boot owner** for the pending XP66 fresh-session reload (active, not
  done). Build-rules succession now ends at w40-focused-registration
  (terminal) → **w42-build-integration** owns Makefile/check_all and is the
  only frozen-aggregate owner (active). Winshim chain: w35 membership →
  w41 stop binding → w42 production dispatcher adapter; **w43-worker-rollback
  owns `winshim.c/h`** (active repair of the milestone-19 gap) and
  **w43-runtime-stop-optin owns `game_runtime.c/h`** (active). First
  production commit `2f89227` noted.
- **New milestones 16–20**, each bound to owner status + sealed paths
  (existence-checked):
  - 16 second bounded kill (w41-targeted-gameplay, root-verified):
    identity-confirmed class-5 Zombie health 32768 → 0 mode 12, live/saved
    XP 33 → 66, HP 14080 unchanged; run-1/run-2 honest failures preserved;
    save 985 B checksum 1196849267 SHA-256 `88f797a0…`; 81 captures, seals
    659/660/662; no hit count/tick/intermediate damage/reload claim.
  - 17 authored cinematic full chain (w42-cine-full-chain): real
    IAT/binding/provider/bridge/session/copy/graphics/owner/packed/SDL chain
    over an explicitly authored 56-byte `RAW2` decoder seam — not Bink or
    FFmpeg decode evidence; owner run-ecs7egqd plus root's rerun
    run-p5_zsj0q over identical 83 frozen input hashes, `DRIFT []`.
  - 18 production worker dispatcher binding (w42-worker-dispatch):
    `d2r_dispatch_worker_binding` + explicit `d2r_thread_group_begin_stop`,
    RETURNED/STOPPED semantics; verified-z4xunvej, 53/53 frozen, seven
    modes × GCC/Clang/ASan+UBSan + membership/dispatch/winshim regressions;
    no host adoption or activation claimed.
  - 19 worker binding review (w42-worker-binding-review): four modes green;
    the **failed-launch rollback gap stays open** (`retained_mappings=2
    joins=0`), owned by the active w43-worker-rollback — explicitly not
    counted as fixed.
  - 20 first production commit `2f89227`: the exact 13-path
    COMMIT_CLOSURE_W42 group (12 implementation/test files + report);
    bounded group, not a whole-tree acceptance.
- **"Explicitly not yet verified" refreshed with concrete current limits**:
  general combat (two bounded kills; XP66 fresh-session reload **pending**
  with w43-xp66-reload sole boot owner), device/Apple **pending** (fence
  fixture ≠ device), audio **media activation pending**
  (w43-audio-retirement active, not counted), cinematic production
  (authored full chain ≠ decode/activation), cooperative-exit activation
  (wave-40 USER32/CRT layers landed bounded, still no live activation), new
  worker failed-launch cleanup bullet, whole-tree green (117/0/4 aggregate
  predates wave-34…42; only active w42-build-integration may run the next).
- **Strict guest exit**: the three w41 boots continue the
  `strict false solely status guest-exit` pattern verbatim.
- **Closure/edits/commits**: current-source-edits list extended through
  wave-42; gameplay frozen closure restated as byte-separate from the
  current mutable core; commits paragraph rewritten — HEAD `2f89227` is the
  only production commit, everything else remains uncommitted inherited
  dirty work, no other dirty change integrated.
- **Milestone 11 drift sentence**: updated to the six live-drift paths I
  actually observed on re-check (adds `dispatch.h`, `video_driver.h` — the
  wave-42 concurrent edits recorded in w41's drift log).

## VERIFY — exact commands + actual output

```sh
$ python3 tools/check_doc_links.py --root .
check_doc_links: clean — no broken repository links (0 broken)
```
(log: `build/w43-milestone-update/check-doc-links.log`; 993-ish links
checked repo-wide, 0 broken)

```sh
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
(log: `build/w43-milestone-update/repo-guard.log`)

Existence check over every non-URL link target in the document (the repo
checker skips gitignored `build/` by policy; this covers those), log at
`build/w43-milestone-update/link-existence.log`:

```text
links checked (non-URL): 114
RESULT: ALL EXIST      # rc=0
```

Read-only git-fact check of the committed group, log at
`build/w43-milestone-update/git-facts.log`:

```text
2f89227eeb0d5e2ba9a082909a0c7ef7173efae8
feat(cine): add bounded frame copy, sequencing and surface ownership
13 files changed, 1682 insertions(+), 3 deletions(-)
```

Committed-group content vs the frozen hashes published in
COMMIT_CLOSURE_W42.md, log at
`build/w43-milestone-update/commit-hash-check.log`:

```text
committed-group hashes checked: 12; mismatches: []
RESULT: COMMIT MATCHES FROZEN HASHES   # rc=0
```

Read-only frozen-snapshot re-check (milestone 11), log at
`build/w43-milestone-update/core-check-snapshot.log`:

```text
EVIDENCE_HASH_CHECK PASS
FROZEN_HASH_CHECK PASS
MANIFEST_SHA256 858adf3d4fad728aa83988f410706fdd2d0065afac116df772ec83166e18f5d6
LIVE_DRIFT ["runtime/src/dispatch.c", "runtime/src/winshim.c", "runtime/include/d2r/crt_native.h", "runtime/include/d2r/dispatch.h", "runtime/include/d2r/video_driver.h", "runtime/include/d2r/winshim.h"]
rc=0
```

(Same manifest SHA as the owner's freeze; six live-tree drift paths are
reported, expected, and claimed by nobody here.)

Root re-run: the five commands above (fast, read-only; no compilers, no
boots).

## Evidence sources read (not modified)

docs/FLEET.md; docs/fleet/README.md; docs/FLEET_WAVE42.md;
docs/FLEET_WAVE43.md; docs/fleet/{GAMEPLAY_TARGET_W41,CINE_FULL_CHAIN,
WORKER_DISPATCH,WORKER_BINDING_REVIEW,COMMIT_CLOSURE_W42,FLEET_STATUS}.md;
status/w41-targeted-gameplay, w42-{cine-full-chain,worker-dispatch,
worker-binding-review,commit-closure}, w40-{user32-exit,crt-exit},
w41-worker-stop-binding, w40-milestone-refresh; sealed evidence dirs
build/w41-targeted-gameplay/run-{1,2,3}-*, build/w42-cine-full-chain/
run-{ecs7egqd,p5_zsj0q}, build/w42-worker-dispatch/verified-z4xunvej,
build/w42-worker-binding-review/frozen-7tplvvsz,
build/w42-commit-closure/run-r5kbcr1j.

## Limits / non-claims

- Everything cited is restated from owner statuses, the rosters and
  existing sealed artifacts; nothing was re-run, re-frozen, regenerated or
  booted except the read-only checks above. No code, no boot, no install,
  no nested agents, no schedules, no git writes, no new doc tests.
- Active wave-43 tasks (xp66-reload, runtime-stop-optin, worker-rollback,
  audio-retirement, …) are named as **active owners of pending limits**,
  never as done. Root's verified second-kill is the only gameplay claim
  added.
- No completion percentage anywhere; the doc keeps the w40 policy that
  root's conversational distance judgments are not measurements.
- Gameplay frozen closure and current core are kept explicitly separate;
  commit `2f89227` is described as a bounded group, not a tree acceptance.

## READY TO COMMIT

- `docs/fleet/VERIFIED_MILESTONES.md` (refreshed)
- `docs/fleet/status/w43-milestone-update.md` (this file)
- `docs/fleet/outbox/w43-milestone-update.md` (FYI only)

STATUS: done. Blockers: none.
