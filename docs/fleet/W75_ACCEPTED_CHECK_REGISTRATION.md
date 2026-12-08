# W75 accepted-check registration — wave-71 lanes into Make + fleet runner

2026-10-08 — w75-preflight-build-registration. Text/probe only: no compilers,
no CMake, no boots, no game input, no CI edits, no recipe edits, no git
writes, no nested agents, no schedules, no aggregate. Root alone commits.
Only the owned files at the bottom were written; all other modified files in
the shared worktree belong to concurrent agents.

Read docs/FLEET.md, docs/fleet/README.md, docs/fleet/W71_EXCEL_PREFLIGHT.md,
docs/fleet/W72_PREFLIGHT_REVIEW.md, docs/fleet/W71_APPLE_LIBRARY_BUILD.md,
docs/fleet/W70_BUILD_METADATA.md, docs/fleet/W73_REGISTRATION_PARITY.md, the
landing commits cfaded1 / 93c51dc / 0173e0b, the accepted recipes, the
Makefile wave-66 block and tools/check_all.sh.

## 1. Makefile: two focused lanes at the accepted bytes

New wave-75 block after the wave-66 block (existing blocks, recipes and the
runtime auto-rule are byte-identical; the diff removes no lines):

```make
.PHONY: test-excel-preflight
test-excel-preflight: tests/astra_wave71/preflight_test.c \
                      tests/astra_wave71/recipe.py
	$(PYTHON) -B tests/astra_wave71/recipe.py

.PHONY: test-apple-primary-library-build
test-apple-primary-library-build: tests/astra_wave71/apple_library_build_test.py
	$(PYTHON) -B tests/astra_wave71/apple_library_build_test.py
```

The authored files are explicit prerequisites (w66 convention): the
registration census sees direct references and a vanished fixture fails the
lane loudly. Both lanes ignore `CC` by design — each recipe runs its own
GCC AND Clang matrix internally — so there are no `-sanitize` twins and no
per-CC duplication.

## 2. tools/check_all.sh: classification and attribution

- `single_pass` gains `test-excel-preflight` and
  `test-apple-primary-library-build`: both recipes self-matrix (excel:
  gcc+clang each plus ASan+UBSan compile/run lanes; apple: two-compiler CMake
  library graph) and deliberately ignore CC, so a run must schedule each
  exactly once — same grounding as the wave-38/62 precedents (W70).
- `external` gains `test-apple-primary-library-build` only. Grounding: it is
  Linux-only (GNU ld wraps), needs CMake >= 3.24 plus system SDL3/zlib/bzip2
  dev packages, and is the heaviest registered lane (owner-published outer
  bound 850 s, two compilers x four configure/build graphs plus the authored
  consumer) — an explicit opt-in, never a `--list` default.
- `representatives`: `test-excel-preflight` ->
  `tests/astra_wave71/preflight_test.c`;
  `test-apple-primary-library-build` ->
  `tests/astra_wave71/apple_library_build_test.py` (fixture/driver sources).

## 3. Default impact, precisely

`bash tools/check_all.sh --list`, HEAD bytes vs this change (full outputs
kept at build/w75-registration/list-before.txt / list-after.txt):

    --- before
    +++ after
    +test-excel-preflight                     (one added default line)
    External/data-dependent opt-ins: test-apple-primary-library-build, ...test-shift

- Default target list: exactly one new member, `test-excel-preflight`.
- Default full run: the excel preflight recipe executes exactly once (first
  CC pass, labelled gcc) — internally two compilers x normal+ASan/UBSan
  (four compile+run lanes plus version probes), serial nice-10, 60 s
  per-command bounds, authored-only inputs, unique per-run dir under
  build/w71-excel-preflight/ (recipe-frozen, INPUTS_SHA256-pinned,
  live-drift-checked). The Apple lane is scheduled by no default run
  (external ⇒ zero default executions).
- Explicit runs: `--target <lane>` with several `--cc` values still runs each
  lane exactly once (first CC pass) via the unchanged single-pass rule.
- Row attribution: both lanes' summary rows move from the Makefile owner
  fallback (`owners_for('Makefile')` = `w42-build-integration`) to their
  fixture/driver sources, which resolve `orchestrator/unassigned` today — no
  roster in the runner's `wave_files` (FLEET_WAVE11..42) claims
  `tests/astra_wave71/` (probed with the runner's own parser; same honest
  no-roster-owner outcome as W70). It upgrades automatically if a roster
  claiming that directory joins `wave_files` (proposal below).
- Nothing else changes: `covered`, `poc`, `test`, `runtime`, `host`, `cine`,
  `runtime-sanitize`, repo-guard, drift reports and every existing lane are
  untouched.

## 4. Census impact

`tools/check_test_registration.py --json` over the three authored files:
all REGISTERED to exactly their own lanes (`test-excel-preflight`;
`test-apple-primary-library-build`) with `ci_covered = false` — no ci.yml
edit was made or needed. The default curated census is unchanged: 18
candidates, 3 documented MANUAL_ONLY gaps (public_header_verify,
apple_geometry_order, thread_membership), gap_count 3.

## 5. New gate: tests/glm_wave75/registration_test.py

Stdlib text/probe gate (w61/w66 pattern, W73 runner-parity block), frozen
snapshot under build/w75-registration/verify-*. Default mode proves:

- both targets .PHONY, exactly one rule each, exact authored prerequisites,
  exact `$(PYTHON) -B <file>` body, lane names exactly twice outside
  comments (never all:/test:/rosters/another rule);
- a harmless PYTHON probe receives exactly `-B <invoked file>` exactly once;
  PROBE_EXIT=23 propagates (make exit 2, `Error 23`); `make -n` prints the
  expanded command and executes nothing;
- accepted bytes: live == sealed SHA256 == `git show cfaded1/93c51dc` bytes
  for all three lane files (existing recipes verified unchanged);
- census REGISTERED/own-lane/not-CI-covered per authored file; default
  curated census bounded (no intersection with the lane files);
- `make -n test` references neither lane (no aggregate pass);
- runner parity: single-pass skip rule verbatim, snapshot runner == live
  runner; `--list` on the frozen copy has excel among defaults and the
  Apple lane only on the external opt-ins line; the runner's own parser
  (exec of its embedded prefix, run dirs under this task's private build
  dir) confirms single_pass membership, external/covered/defaults/public
  membership per lane, representatives == fixture sources, and — using the
  runner's own pass rule — excel scheduled exactly once per default run,
  the Apple lane zero times per default run and exactly once when
  explicitly requested across both CC passes.

`--execute` (default off, NOT exercised here) would replay the real
accepted recipes through their lanes; the owners' W71/W72 evidence plus the
orchestrator already recorded those matrices at these exact bytes, and this
task never repeats accepted compiler matrices.

## Verification (exact commands + real output)

```text
$ bash -n tools/check_all.sh                                  -> OK (no output)
$ python3 -m py_compile tests/glm_wave75/registration_test.py -> OK
$ bash tools/check_all.sh --list   (HEAD bytes vs changed; see section 3)
  diff: exactly +test-excel-preflight in defaults; external line gains
  test-apple-primary-library-build
$ nice -n 10 python3 -B tests/glm_wave75/registration_test.py
ACCEPTED tests/astra_wave71/apple_library_build_test.py == 93c51dc bytes == sealed sha256
ACCEPTED tests/astra_wave71/preflight_test.c == cfaded1 bytes == sealed sha256
ACCEPTED tests/astra_wave71/recipe.py == cfaded1 bytes == sealed sha256
test-excel-preflight-invoke: exit 0 ... -failure: exit 2 ... -dry-run: exit 0
test-apple-primary-library-build-invoke: exit 0 ... -failure: exit 2 ... -dry-run: exit 0
census: exit 0
census-default: exit 2 (expected; 18 candidates, 3 documented MANUAL_ONLY gaps)
ordinary-test-wiring: exit 0
runner-list: exit 0
RUNNER_PARITY ['test-apple-primary-library-build', 'test-excel-preflight']:
  single_pass + representatives(fixture source); ['test-excel-preflight'] in
  --list defaults; ['test-apple-primary-library-build'] external explicit
  opt-in; scheduled exactly once per run
LIVE_DRIFT=[]
INPUTS_SHA256=110f412095330e7b5a6647b4c23383ba4ba363da593f93081f43896e34aeeb81
RESULT_SHA256=0a166fc99c7091a1a356b3d5df6c0c8054502979226c3a7f3e4e20917edbffd5
PASS focused registration
(run: build/w75-registration/verify-7law19ne/; the first verify-4edhk889 run
caught a real gate bug — the exactly-once model expected the external Apple
lane inside default runs — fixed to model default vs explicit scheduling
with the runner's own rule, then rerun green)
$ nice -n 10 python3 -B tests/astra_wave61/registration_test.py
  -> PASS focused registration (LIVE_DRIFT=[])
$ nice -n 10 python3 -B tests/glm_wave66/registration_test.py
  -> PASS focused registration; RUNNER_PARITY [w62 lanes] unchanged; LIVE_DRIFT=[]
$ python3 -B tests/test_test_registration.py          -> Ran 20 tests OK
$ python3 -B tests/astra_wave37/test_registration_census.py -> Ran 9 tests OK
$ python3 -B tests/astra_wave25/test_ci_lane_contract.py    -> Ran 16 tests OK
$ python3 -B tests/astra_wave35/test_ci_media_lanes.py      -> Ran 28 tests OK
$ python3 -B tests/test_doc_links.py                  -> Ran 27 tests OK
$ python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
$ python3 tools/check_doc_links.py
  -> check_doc_links: clean — no broken repository links (0 broken)
```

Attribution probe (runner's own parser, live root):
`owners_for('Makefile') = ['w42-build-integration']`;
`owners_for('tests/astra_wave71/preflight_test.c')` and
`owners_for('tests/astra_wave71/apple_library_build_test.py')` =
`['orchestrator/unassigned']` (no roster claims the directory yet).

## Non-claims

No aggregate pass is claimed or implied: only the listed text/probe checks
ran. Neither accepted recipe was executed here (no compilers, no CMake, no
ASan/UBSan rerun, no boot, no game input); their accepted-matrix evidence
stays with w71/w72 and the orchestrator. `make poc test runtime` was not
run. No CI wiring was added (both lanes remain explicit, registration-only
opt-outs of ci.yml; classification is informational in the census). No
source semantics changed anywhere; the runtime auto-rule, all existing
lanes/recipes and every prior evidence byte are unchanged (gate-sealed).

## FILES (this task)

- `Makefile` — wave-75 block only (pure addition): test-excel-preflight,
  test-apple-primary-library-build
- `tools/check_all.sh` — external + single_pass + two representatives +
  comments only
- `tests/glm_wave75/registration_test.py` — new stdlib text/probe gate
- `docs/fleet/W75_ACCEPTED_CHECK_REGISTRATION.md` — this document
- `docs/fleet/status/w75-preflight-build-registration.md`,
  `docs/fleet/outbox/w75-preflight-build-registration.md`
- `build/w75-registration/` — per-run gate evidence (gitignored)
