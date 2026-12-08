# W70 build metadata — runner attribution + single-pass for the accepted
# wave-62 lanes; census expectation repair; doc-link formatting repair

2026-10-08 — w70-build-metadata. Routine fleet maintenance. No production C,
no CI edits, no Makefile edits, no compilers, no runtime fault fixtures, no
boots, no git writes, no nested agents, no schedules, no aggregate. Only the
owned files at the bottom were written; all other modified files in the
shared worktree belong to concurrent agents.

Read docs/FLEET.md, docs/fleet/README.md,
docs/fleet/outbox/w66-focused-registration.md (its two check_all.sh
proposals are served here, plus its reported pre-existing breakages).

## 1. Runner: representatives + single-pass for the wave-62 lanes

`tools/check_all.sh` gains exactly the two `representatives` entries w66
proposed, and `test-primary-host` / `test-apple-resource-transfer` join
`single_pass` alongside `test-cooperative-exit`:

```python
single_pass = {'test-cooperative-exit', 'test-primary-host',
               'test-apple-resource-transfer'}
representatives['test-primary-host'] = \
    'tests/astra_wave62/primary_host_test.c'
representatives['test-apple-resource-transfer'] = \
    'tests/astra_wave62/resource_transfer_test.c'
```

Grounding (why single-pass applies): the Makefile wave-66 block states each
recipe "runs its own GCC AND Clang (+ ASan/UBSan) matrix serially ... CC is
deliberately ignored" (Makefile:1222-1234; docs/fleet/W66_FOCUSED_REGISTRATION.md
"Dependencies and compiler-matrix behavior"). The runner's default suite is
one pass per CC (gcc, then clang; check_all.sh:452-461 original numbering),
so before this change each self-matrixing lane executed twice per default
run — the redundant self-matrix execution the classification exists to
prevent, identical to the wave-38 cooperative-exit gate precedent.

Defaults impact, precisely (no CI or Makefile edit; ci.yml and every recipe
byte untouched):

- Default target list: unchanged — `bash tools/check_all.sh --list` is
  byte-identical before/after (build/w70-build-metadata/runner-defaults-{before,after}.txt;
  both lanes were already auto-discovered as public `test-*` rules, standing
  convention).
- Execution count: a default full run now executes each of the two recipes
  exactly once (first CC pass, labelled gcc) instead of twice (once per CC
  pass). Their internal gcc+clang+sanitizer matrices are unchanged and still
  run serially inside the single invocation.
- Explicit runs: `--target <lane>` with multiple `--cc` values likewise runs
  the lane once, on the first CC pass only (same rule as
  `test-cooperative-exit`).
- Row attribution: `representatives` moves the two targets' summary rows
  from the Makefile owner to the roster owner of their fixture source.
  Probed with the runner's own ownership parser
  (build/w70-build-metadata/attribution_probe.py): `owners_for('Makefile')`
  = `w42-build-integration` (old fallback), while both fixture paths
  currently resolve to `orchestrator/unassigned` because no roster in the
  runner's `wave_files` (FLEET_WAVE11..FLEET_WAVE42) claims
  `tests/astra_wave62/` — honest "no rostered owner", better than
  attributing the lanes to a build owner that did not author them; it
  upgrades automatically if a roster claiming those paths is added to
  `wave_files` (proposal below).
- Nothing else changes: `external`, `covered`, drift reports, `poc`, `test`,
  `runtime`, `host`, `cine`, `repo-guard`, and all other lanes are untouched.

## 2. Census expectation: 13 → 15, grounded in the curated table

Verified the reported pre-existing failure first:

```text
$ python3 tests/astra_wave37/test_registration_census.py
FAIL: test_wave37_manual_candidates_report_actual_gaps
AssertionError: 15 != 13
```

Root cause: the wave-40 build owner curated two more entries into
`tools/check_test_registration.py` (its "wave 42 census extension" block,
served from the w40-focused-registration census handoff):
`tests/astra_wave38/test_cooperative_exit.py` (lane `test-cooperative-exit`)
and `tests/astra_wave38/cine_surface_owner_test.c` (lanes
`test-cine-surface-owner{,-sanitize}`). Both classify REGISTERED with
ci=yes; the live default census is 18 candidates / 15 REGISTERED /
3 known MANUAL_ONLY gaps / gap_count 3 (checker not edited).

Fix in `tests/astra_wave37/test_registration_census.py` (not a blanket 15):
a new `W40_REGISTERED` list names the two curated paths, the REGISTERED
count becomes `len(LEGACY_REGISTERED) + len(W39_REGISTERED) +
len(W40_REGISTERED)` (12+1+2), a new `W40_LANES` pin asserts each entry's
exact lane set, ci-coverage and withheld fallback command (new test
`test_wave40_curated_entries_registered_via_their_lanes`), and the module
docstring mentions the wave-40 curated entries. A future lane loss now
degrades to the curated MANUAL_ONLY gap with the published command, which
this suite still asserts honestly (exit 2, gap_count 3, no UNREGISTERED).

## 3. Doc-link repair: glm2-dt1-v41.md:29

Verified the reported pre-existing breakage
(`tools/check_doc_links.py`: `docs/fleet/outbox/glm2-dt1-v41.md:29:
([u32 len]) — undefined reference id`, exit 2 — the byte-layout literal was
mistaken for a Markdown reference link). Minimal formatting-only fix:
backtick the literal token — `` `[u32 len][RLE][3 pad]` `` — an inline code
span, which the checker strips before link detection. No prose changed.

## Known interaction (files I do not own — proposals filed)

`tests/glm_wave66/registration_test.py:211-212` pins the *pre-adoption*
state (`assert target not in runner` for both lane names) and therefore now
fails at exactly that assertion; every other check in that gate passes
(accepted-bytes census, wiring probes, ordinary defaults, LIVE_DRIFT=[]).
w66's own outbox proposed this runner change, so the pin is superseded by
design; its owner must update the parity check to the new convention
(names present as representatives + single_pass, still absent from
`external`/`covered`, still auto-discovered in `--list`). Requested in
docs/fleet/outbox/w70-build-metadata.md.

## Verification (exact commands + real output)

```text
$ bash -n tools/check_all.sh                      -> OK
$ python3 -m py_compile tests/astra_wave37/test_registration_census.py -> OK
$ python3 tests/astra_wave37/test_registration_census.py
Ran 9 tests in 0.316s  OK                       (was 8 tests, 1 failure)
$ python3 tools/check_doc_links.py
broken: 0 ... check_doc_links: clean — no broken repository links (0 broken)
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
$ bash tools/check_all.sh --list   (before vs after)
DEFAULTS IDENTICAL
$ python3 build/w70-build-metadata/attribution_probe.py
single_pass = ['test-apple-resource-transfer', 'test-cooperative-exit',
               'test-primary-host']
... row owner: was(Makefile fallback)=['w42-build-integration']
    now(tests/astra_wave62/primary_host_test.c)=['orchestrator/unassigned']
... first CC pass=True, second CC pass=False
PROBE OK
$ nice -n 10 python3 -B tests/glm_wave66/registration_test.py
AssertionError: test-primary-host   (line 212 pre-adoption pin; see above)
$ python3 tests/test_test_registration.py          -> Ran 20 tests OK
$ python3 tests/astra_wave25/test_ci_lane_contract.py -> Ran 16 tests OK
$ python3 tests/astra_wave35/test_ci_media_lanes.py   -> Ran 28 tests OK
$ python3 tests/test_doc_links.py                  -> Ran 27 tests OK
```

## Non-claims

No aggregate pass is claimed or implied: only the listed text/probe checks
ran. The two recipes' real compiler/sanitizer matrices were NOT executed
(their accepted-matrix evidence stays with w63/w65 + the orchestrator);
`make poc test runtime` was not run (compilers out of scope for this task);
runtime-sanitize, boots, game assets and Apple activation untouched.

## FILES (this task)

- `tools/check_all.sh` — single_pass + two representatives + comments only
- `tests/astra_wave37/test_registration_census.py` — W40_REGISTERED/W40_LANES,
  count grounded, new pin test, docstring note
- `docs/fleet/outbox/glm2-dt1-v41.md` — line 29 code-span formatting only
- `docs/fleet/W70_BUILD_METADATA.md` — this document
- `docs/fleet/status/w70-build-metadata.md`,
  `docs/fleet/outbox/w70-build-metadata.md`
- `build/w70-build-metadata/` — probe + before/after evidence (gitignored)
