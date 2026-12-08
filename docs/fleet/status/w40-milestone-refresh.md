# w40-milestone-refresh — status

Task: refresh the evidence narrative in `docs/fleet/VERIFIED_MILESTONES.md`
through completed w39 from the actual status docs and root evidence; fix
stale ownership headers, wave references and no-import-routing claims while
retaining production inactive. No code, no boot, no generation, no git
writes. Owned: `docs/fleet/VERIFIED_MILESTONES.md`, this status file,
`docs/fleet/outbox/w40-milestone-refresh.md`, ignored
`build/w40-milestone-refresh/`.

## What was done

- **Header/attribution**: retitled "waves 31–33 combat chain" → "waves
  31–39"; added this refresh's attribution (sources: completed w37/38/39
  owner statuses + root evidence `frozen-g_nstidj` and the sealed
  `build/w38-gameplay-loop/verify-final.log`); milestones 1–9 preserved as
  history.
- **Ownership refresh**: replaced the stale "[wave 36] ownership now"
  sentence with the current succession — boot/canonical unchanged
  (w32-bridge-exit → w33-combat-observation → w36-combat-reload, terminal),
  last authorized bounded gameplay boots = w38-gameplay-loop's three runs,
  wave 40 has **no boot owner** and preserves accepted seals; build rules
  w34-build-media-lanes → w36-build-frame-lanes → w38-runtime-build
  (terminal; wave-40 successor w40-focused-registration); wave 40 freezes
  the CPU/dispatch/lifter exit core for review while USER32/CRT exit layers
  have distinct new owners ([wave 38], [wave 40] links — no links to
  not-yet-written w40 status files).
- **Percentage policy retained, sharpened**: kept "no completion
  percentages" and added explicitly that root's rough conversational
  toward-release judgment is a judgment, not a metric, and appears nowhere
  in the doc. No fabricated percent anywhere.
- **New milestones 10–15**, each bound to owner statuses + existing sealed
  paths (all existence-checked):
  - 10 w38-gameplay-loop: damaged-state persistence — live HP 14080 →
    13568 → 12800 (display 55 → 53 → 50 of 55), XP 33 unchanged; exact
    attacker NOT established, no outgoing hit/kill claimed; saved
    fractional raw HP 12921/14080 explicitly distinct from client 12800;
    run-3 fresh-session reload/resave preserved HP 12921 → 12921, XP 33 →
    33; three bounded runs only; root independently verified (per wave-40
    assignment); verbatim PASS lines quoted from verify-final.log.
  - 11 w37-plan + w38-exit-propagation: cooperative exit core, "12
    generated controls + 12 zero-continuation stops" scoped to CPU-bound
    authored contexts; root's fresh `frozen-g_nstidj` re-passed; activation
    blocked (wave-40 USER32/CRT owners); production inactive.
  - 12 w37-runtime-thread-adoption + w38-runtime-review + w39-runtime-
    quiesce: adoption/join-error review/owner-thread quiesce; the six
    core-file drift honestly recorded; no run/start API, no boot adoption.
  - 13 w37-cine-provider + w38-surface-lease + w39-surface-compose: real
    FFmpeg provider 184 frames 640×240 and the provider→owner bridge
    composition real 184 frames, isolated opt-in only; graphics-lock audit
    names the missing production publisher; no playback activation.
  - 14 w39-apple-completion: session completion fence fixture — explicitly
    "not device", launch gate closed.
  - 15 registration/CI/packaging/audits: census 16/4→3 honest gaps, frame
    lanes + cine-metadata-callers in CI, four runtime lanes, tracked
    w36-reload evidence checker, gallery 12 stages/118 captures, portable
    recipes, audio activation contract, commit inventory.
- **"Explicitly not yet verified" refreshed**: general combat (adds w38
  damage persistence, still no second player-inflicted hit/kill/XP), device
  (fence fixture ≠ device), audio (contract fixture-only; quiesce seam
  without integration), cinematic (replaced stale "No Bink import
  registration … wave-36 work in flight" wording — isolated fixtures now
  route real frames, so blanket no-import-routing claims are stale, while
  production activation stays unclaimed), plus new honest bullets:
  cooperative-exit activation and whole-tree green (117/0/4 aggregate
  predates wave-34…39 work).
- **Strict guest exit**: w38's three boots continue the pattern verbatim.
- **Closure/edits/commits section**: wave-33…36 "in flight" → wave-33…39
  completed working-tree work; commits paragraph updated (HEAD `80c922e`,
  461 dirty/untracked paths, w38-commit-dependencies groups) — root alone
  commits.
- **Milestone 4**: frozen-vs-current paragraph extended through wave-38
  (frame lanes 63 → 67, runtime lanes → 71 ⇒ 145 rows; drift since 19:33Z).

## VERIFY — exact commands + actual output

```sh
$ python3 tools/check_doc_links.py --root .
check_doc_links: root=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284
scanned: 1424 files (775 markdown, 388 C/H); 993 links/references checked
ok: 547 (code-doc: 139, inline: 408)  broken: 0  skipped URLs (no network, by policy): 391  skipped private evidence paths (gitignored, by policy): 55  skipped outside-repository targets (by policy): 0
check_doc_links: clean — no broken repository links (0 broken)
```

Existence check over every non-URL link target in the document (the checker
skips gitignored `build/` by policy; this covers those), log at
`build/w40-milestone-refresh/link-existence.log`:

```text
links checked (non-URL): 92
RESULT: ALL EXIST      # rc=0
```

Read-only frozen-snapshot re-check of root's fresh core freeze, log at
`build/w40-milestone-refresh/core-check-snapshot.log`:

```text
$ python3 tests/astra_wave38/test_cooperative_exit.py --check-snapshot build/w38-exit-propagation/frozen-g_nstidj
EVIDENCE_HASH_CHECK PASS
FROZEN_HASH_CHECK PASS
MANIFEST_SHA256 858adf3d4fad728aa83988f410706fdd2d0065afac116df772ec83166e18f5d6
LIVE_DRIFT ["runtime/src/dispatch.c", "runtime/src/winshim.c", "runtime/include/d2r/crt_native.h", "runtime/include/d2r/winshim.h"]
rc=0
```

(Same manifest SHA as the owner's `frozen-ve_phm2_`; the four live-tree
drift paths are reported, expected, and claimed by nobody here.)

```sh
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Root re-run: the four commands above (fast, read-only, no compilers/boots).

## Evidence sources read (not modified)

docs/FLEET_WAVE40.md; docs/fleet/status/w37-{cine-provider,combat-gallery,
exit-propagation-plan,portable-runtime-recipe,registration-census,
runtime-thread-adoption}.md; w38-{audio-activation-plan,commit-dependencies,
exit-propagation,frame-ci,gameplay-loop,media-recipe,reload-evidence,
runtime-build,runtime-review,surface-lease}.md; w39-{apple-completion,
caller-ci,graphics-lock-path,runtime-quiesce,surface-compose}.md;
docs/fleet/{FLEET_STATUS,OWNER_INDEX}.md; build/w38-exit-propagation/
frozen-g_nstidj/ + frozen-ve_phm2_/; build/w38-gameplay-loop/verify-final.log.

## Limits / non-claims

- Everything cited is restated from owner statuses and existing sealed
  artifacts; nothing was re-run, re-frozen, regenerated or booted except
  the read-only checks above. No code, no boot, no generation, no install,
  no nested agents, no schedules, no git writes.
- Root's w38-gameplay-loop verification is stated per root's wave-40
  assignment, bound to the existing sealed verifier log; no new gameplay
  run is claimed.
- The doc deliberately contains **no completion percentage**; root's rough
  conversational judgment toward release is acknowledged as a judgment, not
  a metric.
- Isolated fixture passes (cooperative-exit core, cine provider/composition,
  Apple fence, runtime lanes) are never presented as gameplay or production
  completion; production stays inactive throughout.

## READY TO COMMIT

- `docs/fleet/VERIFIED_MILESTONES.md` (refreshed)
- `docs/fleet/status/w40-milestone-refresh.md` (this file)
- `docs/fleet/outbox/w40-milestone-refresh.md` (FYI only)

STATUS: done. Blockers: none.
