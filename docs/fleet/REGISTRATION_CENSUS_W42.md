# Registration census, wave 42 — curated delta (w42-census-update)

Census time: **2026-10-07 (wave 42, live shared worktree)**. Fourth revision
of the bounded curated audit (w16-test-registration → w24-test-catalogue →
w37-registration-census → this), and the first successor census maintenance
pass since w39-caller-ci. Audited sources unchanged in kind: `Makefile`,
`platform/host/host.mk`, `.github/workflows/ci.yml`, textually, read-only,
via the existing parser in `tools/check_test_registration.py` — no parsing
semantics changed this wave.

Snapshot pins (peers edit concurrently; the Makefile and ci.yml are actively
owned by w42-build-integration, so these hashes bind this audit to a moment,
not to "the tree forever" — re-run, never quote stale):

| File | SHA256 at census time |
|---|---|
| `Makefile` | `0bff42f7f908202e439ee5a69678ec7cc61c8a6bfa981eb2a3849aa120ac15e1` |
| `platform/host/host.mk` | `8e7030eb73e7d1b00a1fbee663f622ca06d86ce9f85010d9232dbd981a43cfc6` |
| `.github/workflows/ci.yml` | `4c423c1f8533651a7b5dfe2aa5016a4c2af1adb427ee061b8526125488c4ebbf` |
| `tools/check_test_registration.py` (this revision) | `3adf38bf0638eaa2f04b3cf2be16b3d25066a330dc0ae99cc1ffd87adc663c91` |
| `tests/astra_wave38/test_cooperative_exit.py` | `55829cea970320d6080b56f0414085b93be2a5cd12f5557af46520ed646e0fc2` |
| `tests/astra_wave38/cine_surface_owner_test.c` | `4a391c5a51c4ca0a2ac07845e4ad94981773e6887f077882534208db788ecd9e` |

## What changed: curated table 16 → 18 entries

Served the w40-focused-registration census handoff
(`docs/fleet/outbox/w40-focused-registration.md`, "TO root"): the two
completed wave-38 tests registered by the wave-40 build owner are now
curated one entry each. No checker semantics changed — both files already
classified REGISTERED before curation; the table growth documents owner
provenance and means a future lane loss degrades to an honest MANUAL_ONLY
gap with a published command instead of UNREGISTERED triage bait.

| new curated candidate | registering lanes at snapshot | ci |
|---|---|---|
| `tests/astra_wave38/test_cooperative_exit.py` | `test-cooperative-exit` (aggregate-only, single-passed by `tools/check_all.sh`) | **yes** |
| `tests/astra_wave38/cine_surface_owner_test.c` | `test-cine-surface-owner{,-sanitize}` | **no** |

- The gate's `ci=yes` is the w41-exit-ci wiring: appended to ci.yml's
  Synthetic Python suites make line, exactly once per runner, never per CC
  pass (the gate self-matrixes gcc AND clang internally). Observed, not
  claimed: no CI run was started by this census.
- The surface-owner pair has no ci.yml invocation at snapshot; the census
  records `ci=no` and claims no coverage. Wiring is the build/CI owners'
  decision; a successor must re-pin deliberately if it lands.
- While REGISTERED, both curated fallback commands are withheld by the tool
  (landing a registration supersedes the manual entry). The gate fallback is
  the direct gate invocation; the surface-owner fallback is the exact
  w40-published closure compiled directly (authored test +
  `cine_surface_owner` + `cine_frame_copy` + `address_space`, single GNU ld
  wrap `--wrap=d2r_mem_unmap`, `timeout 30`, gcc lane shown, one-compiler
  audit budget) — both re-run green by this census (below).

## Result at snapshot: 18 curated candidates — 15 registered, 3 documented manual-only gaps

`python3 tools/check_test_registration.py` → `RESULT 18 candidate(s),
3 gap(s)`, exit 2. Exit 2 is the audit working as designed: the three
wave-37 standalone regressions (`tests/astra_wave21/public_header_verify.py`,
`tests/astra_wave33/apple_geometry_order_test.py`,
`tests/astra_wave35/thread_membership_test.c`) are **actual registration
gaps**, kept MANUAL_ONLY with their owner-published commands and evidence
kinds — not faked to a pass, not counted as coverage. No unknown/manual gap
was closed or papered over this wave.

## No wave-42 build is claimed registered

The in-flight `test-user32-cooperative-exit{,-sanitize}` Makefile block
(w42-build-integration, referencing `dispatch.c`/`cpu.c` while
w42-worker-dispatch mutates them) is **out of census scope**: no wave-42
test file is curated, and no census row names a wave-42 target. This is
pinned by `tests/astra_wave42/test_registration_delta.py::
test_no_wave42_registration_claims`; a successor curating finished wave-42
work must re-pin deliberately.

## Regression state (honest)

- `tests/test_test_registration.py` (checker self-test, not mine): **20
  tests OK** — the curated growth satisfies every honesty guard, including
  `test_curated_table_matches_the_live_repository`.
- `tests/astra_wave42/test_registration_delta.py` (new, mine): **7 tests
  OK** — live pins (gate lane exact + ci=yes, owner pair exact + ci=no,
  manual gaps honest, no wave-42 claims) plus synthetic drift on existing
  semantics (gate lane deletion and owner wrong-link-set each flip the
  curated candidate to MANUAL_ONLY with its published command, never
  UNREGISTERED).
- `tests/astra_wave37/test_registration_census.py` (not mine; last edited
  by terminal w39-caller-ci): **7 of 8 OK, 1 FAIL** —
  `test_wave37_manual_candidates_report_actual_gaps` pins
  `statuses.count("REGISTERED") == len(LEGACY_REGISTERED) +
  len(W39_REGISTERED)` (13); the directed census growth makes the live
  count 15. Every other assertion in that test passes (exit-2 honesty,
  three MANUAL_ONLY rows with verbatim commands, no UNREGISTERED/MISSING,
  frame-lane pins, w39 ci-direct pin, curated-scope pin). The minimal
  re-pin is the file owner's to land; this census did not edit it
  (ownership), and reports the divergence instead of hiding it.

## Verification (all run by this census; outputs verbatim in the status file)

```sh
python3 tools/check_test_registration.py                 # 18 candidate(s), 3 gap(s); exit 2
python3 tools/check_test_registration.py --candidate \
    tests/astra_wave38/test_cooperative_exit.py --candidate \
    tests/astra_wave38/cine_surface_owner_test.c        # both REGISTERED, 0 gaps
nice -n 10 python3 tests/astra_wave38/test_cooperative_exit.py   # exit 0, LIVE_DRIFT []
nice -n 10 make --no-print-directory CC=gcc BUILD_DIR=…/build \
    test-cine-surface-owner test-cine-surface-owner-sanitize     # exit 0 ×2 lanes
PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave42/test_registration_delta.py  # 7 tests OK
PYTHONDONTWRITEBYTECODE=1 python3 tests/test_test_registration.py               # 20 tests OK
PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave37/test_registration_census.py # 7/8 (pinned count, see above)
nice -n 10 python3 tools/repo_guard.py tree              # clean
```

## Honest limits

- Textual audit over exactly the three audited files; the default scope is
  the curated table — a bounded hand-picked census, never a tree-wide or
  wave-42 completeness claim. No global aggregate ran; no boot, gameplay,
  gameplay-boot, or behavioural claim of any kind follows from these
  registrations.
- One-compiler budget: the gate's own run covers gcc AND clang internally
  (its published design); the surface-owner re-run is the gcc lane only —
  the owner's clang and sanitizer evidence is cited in the curated
  provenance, and the sanitize lane was additionally re-run green under
  gcc here.
- Snapshot taken on a shared dirty tree; Makefile/ci.yml classification is
  valid for the pinned hashes only.
