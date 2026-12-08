# w15-build — wave-15 build owner

Updated: 2026-10-07T17:35Z

Current: mission complete with honest failures recorded. Fixed the explicit
`LDLIBS_mixer := -pthread` requirement and added the omitted Winsock aggregate
lane (`test-winsock` in `RUNTIME_EXTRA_TARGETS`, so `make runtime` covers it);
registered two peer-requested lanes that arrived by outbox during the run
(`tests.test_third_party` in `test:`, new `test-memory-access{,-sanitize}`);
validated build rules (bash -n, `--list` discovery, `make -n` dry runs,
targeted link+run). Ran the one frozen GCC/Clang aggregate acceptance snapshot
(17:11Z, no probe/game): **69 PASS / 4 FAIL** — the 4 classified as one
live-tree pcodelift regression (w13-fp80-lifter's file, reported) and
apple-core cmake-missing (environment). Bounded frozen supplemental run
(17:26Z) proves the two post-snapshot lane registrations 5/5 PASS. Drift and
fixture state recorded; no full-green claim — the gate is NOT fully green on
the current tree and says so.

## Last verified results

- `tail -1 build/w15-build/gate-console.log` →
  `RESULT 69 passed, 4 failed/incomplete; .../20261007T171109Z-g1oiu3q4/summary.tsv`
  (GATE_EXIT=1). Tally: 69 PASS, 4 FAIL, 0 INCOMPLETE/skips.
- FAIL rows: test-recomp ×2 — `NameError: name 'liftd' is not defined` at
  pcodelift.py `emit_main_tu` (live uncommitted fp80 edit; owner
  w13-fp80-lifter; neither steward gate ran test-recomp, so 17:11Z is its first
  current-tree exposure); apple-core ×2 — `cmake: command not found` (exit
  127), environment gap, also outside the steward's 23/23 scope.
- Winsock now in the core aggregate: winsock link+run lines inside
  gcc/clang-runtime.log; `test-winsock-sanitize` PASS gcc 4.53s / clang 2.82s.
- Mixer link line ends `-pthread` in frozen logs; `runtime/mixer` PASS normal+
  sanitize, both compilers.
- runtime lane: 23 modules, 0 failures, normal+sanitize, both compilers; host
  5304 checks; fixtures 3/3 hashed, 0 fixture drift; repo-guard clean.
- Drift 17:11Z vs steward 16:42Z baseline: sources 604 unchanged / 69 changed /
  98 added / 0 removed. Supplemental 17:26Z: 597/76/148/0 — tree still moving;
  cite run hashes, not the live tree.
- Supplemental `build/w15-build/supplement/20261007T172612Z-6ajxkx32/`:
  RESULT 5 passed, 0 failed/incomplete (`memory_access: PASS (214 nontrapping
  queries)` gcc+clang normal+sanitize; `python3 -m unittest tests.test_third_party`
  → 21 tests OK, run standalone pre-registration).

## READY TO COMMIT

Tracked, my delta only (files also carry prior-wave inherited edits owned by
root integration, unchanged by me where noted):

- Makefile — my delta: `LDLIBS_mixer := -pthread`; `test-winsock` and
  `test-memory-access` in `RUNTIME_EXTRA_TARGETS`; `test-memory-access{,-sanitize}`
  lanes; `tests.test_third_party` line in `test:`. (Inherited steward/wave
  refactor in the same file predates me; do not attribute it to w15-build.)
- docs/BUILD.md — my delta: winsock-in-runtime paragraph + explicit-pthread
  note (rest of file is inherited steward content, untracked-new).
- docs/fleet/FLEET_STATUS.md — rewritten as wave-15 dashboard; wave-11 steward
  content preserved as history section.

Unchanged by me, still owned: platform/host/host.mk, .github/**,
tools/check_all.sh.

Verify commands:
- `grep -n "LDLIBS_mixer\|^RUNTIME_EXTRA_TARGETS" Makefile`
- `./tools/check_all.sh --list` → test-winsock absent (covered by runtime),
  test-winsock-sanitize present
- `tail -1 build/w15-build/gate-console.log`
- `python3 -c "import json;d=json.load(open('build/w15-build/snapshots/20261007T171109Z-g1oiu3q4/results.json'));rs=d['results'];print(sum(r['status']=='PASS' for r in rs),'/',len(rs),'PASS')"` → 69 / 73
- `python3 -m unittest tests.test_third_party` → 21 tests OK
- `python3 tools/repo_guard.py tree` → clean, 0 violations

Known blockers: full-green blocked on w13-fp80-lifter's pcodelift `liftd` fix
(test-recomp), and on a cmake-equipped runner for apple-core. No gameplay,
boot, Apple, determinism or Host/Join claims made or implied.
