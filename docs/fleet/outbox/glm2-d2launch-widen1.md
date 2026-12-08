# outbox — glm2-d2launch-widen1 (wave 44, bench)

FILES:
- tests/glm_wave2/d2launch_widen1_test.py (owned, NEW — 24 fast
  tests, 0 skips: the widen recipe on synthetic census data (chained
  w1 exclusion, non-leaf-pool-first strata, named remainder), real
  module facts (sandbox sha == priv, census 344/111/40, float hints,
  CJ, over-400), fresh-census-byte-identical pin, the live lifter
  MUST-be-086f5d1e pin, 1.14d provenance pinned + live, corpus
  artifacts SKIP-not-fail)
- docs/fleet/D2LAUNCH_WIDEN1.md (owned, NEW, 70 lines)
- docs/fleet/status/glm2-d2launch-widen1.md (owned, NEW)
- this outbox (owned, NEW)
- untracked evidence under build/glm2-d2launch-widen1/ (gitignored):
  reflink sandbox (sha256 `292ed20df036d6bb…` == priv), provenance
  scan + provenance.json (census/selection/pcode/prepare/runs/probe +
  lifter identity), d2lw2_census.json (fresh, byte-identical to w1's
  frozen census), select_d2launch_w2.py + strata d2lw2_*.txt +
  selection.json + all_entries.txt, d2lw2_pcode.json, prepared
  d2launchw2/, d2lw2-run{1,2,3}/ + run logs, probe-seeds8/ +
  probe-p20002/ + probe-p80001/ (placement witnesses) + probe logs,
  nonpass.txt, d2lw2_tables.md, pcodelift_fp80.py (lane-local wrapper
  copy; the REAL tools/recomp/pcodelift.py untouched)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py/intake.py all read-only (harness regression stays
  green inside `make poc test`)

VERIFY:
- python3 tests/glm_wave2/d2launch_widen1_test.py
  -> Ran 24 tests in ~0.4s — OK, **0 skipped**
- corpus verdict table (run1, frozen recipe `--prefix 20001 --seeds 4
  --jobs 3 --cache-dir ""`, fp80 wrapper):
  | d2launchw2 | 159 V | 9 UL | 1 RA | 169 |
  VERIFIED-IDENTICAL 159 (94.1%) / UNTRIAGED-LIVENESS 9 / RECORD-
  ARTIFACT 1 / unexplained DIVERGED 0 / lift-trap 0 / UNSUPPORTED-OPS
  0; mean pass coverage 65.6% (48 rows at 100%), op coverage 40/40,
  147/169 run a seed to end; float stratum 3/3 PASS
- reruns x2: d2lw2-run2 and d2lw2-run3 == run1 on all 169 verdicts
  AND per-seed outcomes (suite `test_rerun_stable_x2`)
- probe (10 non-pass rows x 8 seeds x prefix 40001 = 80 pairs): zero
  lift-trap/lift-error/driver-error/flags; 52 seeds pass outright;
  the ONE raw fail `0x6fa85a32` s1 exists ONLY at 40001 —
  probe-p20002 and probe-p80001 both classify it UNTRIAGED-LIVENESS
  (run1's 20001 too), pc stream identical throughout: budget-edge
  placement artifact, witnessed (w1's class, inverted cut); the
  0x6fa84c20 s1 inconclusive and the record-window moves
  (0x6fa74ff0 s0, 0x6fa88d14 s0) are the same cut-edge family; all
  four moving seeds pinned in the suite, all other seeds byte-stable
- delta: canonical 4468 (refresh-6 era) + d2launch-w2 169 =
  **4637** (+159 V / +9 UNTRI / +1 RA / +0 D); D2Launch family
  41 -> 210; leaf census 40/40 CLOSED; non-thunk rows 210/233
- lifter provenance: live tools/recomp/pcodelift.py sha256
  `086f5d1eac51614b…` (fp80 transcendental succession, 2026-10-09)
  asserted against the on-disk file by the suite;
  `provenance.json` cites it + the wrapper (`3006113e…`) + runtime
  hash `74ee73d9fb69`; zero FLOAT_* p-code ops module-wide (w1+w2),
  float question CLOSES conclusive
- 1.14d provenance: priv/game/1.14d MANIFEST lists no D2Launch.dll;
  patch.lst scan re-run live (1153 + 215 lines, 0 bad, 0 d2launch
  targets) — the sandbox's 1.14b D2Launch.dll IS the D2Launch.dll a
  1.14d install runs
- make poc test runtime -> exit 0
- python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar exceeded: 169 new D2Launch rows (>=48
required, ~64+ asked) — the census-body remainder's standing-bounds
pool, non-leaf pool first, zero w1 overlap; verdict table above; delta
4468 -> 4637; rerun stable x2; ZERO unexplained DIVERGED (the single
raw probe fail is the witnessed 40001-only placement artifact, raw
verdict kept pinned). Named gap, not hidden: 23 census bodies remain
unsampled (15 in the 201..400 band, 7 over-400, 1 computed-jump) —
the next widen's pool, plus 111 thunks out-of-scope by design.

PROPOSALS:
1. canonical-corpus refresh owners: fold d2launch-w2 (4468 + 169 =
   4637; category fold +159 V / +9 UNTRI / +1 RA) at the next
   refresh; the delta table above is ready to reconcile against.
2. deadflag-comparator-rule owners (landed): the suite's PROBE_MOVES
   pins + run1's UL rows are ready candidates for the opt-in verified
   policy's upgrade pass (deadflag-verify-all pattern); the raw
   40001-only fail of `0x6fa85a32` s1 would classify UL/verified at
   any non-40001 cut — a rule keyed on "fails at exactly one cut"
   would close it corpus-wide.
3. lifter owners (pcodelift.py): the FLAG_POLICY record-artifact
   seeds (`0x6fa71ec0` s3 `shr` @`0x6fa71f1c`; probe RA seeds on
   `0x6fa74ff0`/`0x6fa88d14`) join the same stale flag-record class
   already reported by FLAG_POLICY/astra-float-reduce; a lifter-side
   fix would close them corpus-wide. No comparator change made by
   this lane.
4. difftest harness (observation only): run1's `0x6fa87a90` UL seeds
   agree for only 24/32 instructions — a 1,403-op p-code-true leaf
   whose dead-flag interval opens at the function's first branch; the
   deadflag verified policy may upgrade it where the untriaged
   default cannot.

NEXT: `d2launch-widen2` — take the named 23-body remainder (the
201..400 band, the 7 over-400 bodies, the computed-jump `0x6fa71ba0`
if its BRANCHIND resolves) to close the module's non-thunk census at
233/233; zero new machinery (chained --exclude over w1+w2 = all 210
landed entries; same recipe; consider the deadflag verified policy
for the budget-edge rows). The launcher's process-management core
lives in exactly these big unsampled bodies — the boot lane's
launcher-stage questions (BOOT.md's "launcher run" stage) land there.
