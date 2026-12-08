# outbox — glm2-d2launch-widen2 (wave 44, bench)

FILES:
- tests/glm_wave2/d2launch_widen2_test.py (owned, NEW — 24 fast
  tests, 0 skips: the widen2 recipe on synthetic census data (entire-
  remainder partition, the CJ BRANCHIND-resolution gate BOTH ways,
  closure arithmetic), real module facts (sandbox sha == priv, fresh
  census byte-identical, the 23-VA remainder pinned), 1.14d
  provenance pinned + live, the live lifter MUST-be-086f5d1e pin,
  corpus artifacts SKIP-not-fail: selection shapes + zero overlap
  with ALL 210 landed, prepared jsonl == selection, the gap body's
  UNRESOLVED jumptable vs the corpus's 8 resolved ones (53 targets),
  verdict table 21/1/0/0, per-stratum verdicts, UL seed pins,
  op coverage 37/37, rerun x2, probe @40001 + @80001 witness,
  canonical delta + closure 232/233)
- docs/fleet/D2LAUNCH_WIDEN2.md (owned, NEW, 68 lines)
- docs/fleet/status/glm2-d2launch-widen2.md (owned, NEW)
- this outbox (owned, NEW)
- untracked evidence under build/glm2-d2launch-widen2/ (gitignored):
  reflink sandbox (sha256 `292ed20df036d6bb…` == priv), provenance
  scan + provenance.json (census/selection/pcode/prepare/runs/probe
  + lifter identity), d2lw3_census.json (fresh, byte-identical to
  the frozen w1/widen1 census), select_d2launch_w3.py + strata
  d2lw3_*.txt (incl. cj_gap) + selection.json + all_entries.txt,
  d2lw3_pcode.json (ALL 23 — the BRANCHIND evidence) +
  d2lw3_pcode_corpus.json (the 22 picked), prepared d2launchw3/,
  d2lw3-run{1,2,3}/ + run logs, probe-seeds8/ + probe-p80001/ +
  probe logs, pcodelift_fp80.py (lane-local wrapper copy; the REAL
  tools/recomp/pcodelift.py untouched)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py/intake.py all read-only (harness regression stays
  green inside `make poc test`)

VERIFY:
- python3 tests/glm_wave2/d2launch_widen2_test.py
  -> Ran 24 tests in ~0.5s — OK, **0 skipped**
- corpus verdict table (run1, frozen recipe `--prefix 20001 --seeds 4
  --jobs 3 --cache-dir ""`, fp80 wrapper, lifter 086f5d1e):
  | d2launchw3 | 21 V | 1 UL | 0 RA | 22 |
  VERIFIED-IDENTICAL 21 (95.5%) / UNTRIAGED-LIVENESS 1 /
  RECORD-ARTIFACT 0 / unexplained DIVERGED 0 / lift-trap 0 /
  UNSUPPORTED-OPS 0; per stratum band 14/15, over-400 7/7; op
  coverage 37/37 over VERIFIED rows; mean pass coverage 38.6%;
  15/22 run a seed to end; the module's LARGEST census body
  `0x6fa86734` (906 insns / 5,050 ops) verifies outright
- the ONE non-pass row `0x6fa7cfc0` (seeds 2+3): agrees 17,502
  instructions except elided dead-flag images (LIFTER.md §11 /
  FLAG_POLICY class), pc stream identical throughout — zero trace
  divergence
- reruns x2: d2lw3-run2 and d2lw3-run3 == run1 on all 22 verdicts
  AND per-seed outcomes AND why-strings (suite `test_rerun_stable_x2`)
- probe (1 non-pass row x 8 seeds x prefix 40001) + witness @80001:
  seeds 0/1/4/5/7 pass outright; seeds 2/3/6 stay UNTRIAGED-LIVENESS
  (35,002/35,002/35,716-insn agreement, same dead-flag class);
  IDENTICAL classification at both cuts; no fail/RA/flags/lift-trap
  anywhere
- THE NAMED GAP: `0x6fa71ba0` (47 ops) excluded — its single
  BRANCHIND @`0x6fa71bde` has NO resolved targets in the export
  (jumptables targets=[] resolved=false): no witnessable flow.
  Module non-thunk census closes **232/233**; D2Launch family
  210 -> 232
- delta: canonical 4637 (refresh-7) + d2launch-w3 22 = **4659**
  (+21 V / +1 UNTRI / +0 RA / +0 D)
- lifter provenance: live tools/recomp/pcodelift.py sha256
  `086f5d1eac51614b…` (fp80 transcendental succession, 2026-10-09)
  asserted against the on-disk file by the suite; `provenance.json`
  cites it + the wrapper (`3006113e…`) + runtime hash
  `af1cd1bf1699` (moved from widen1's `74ee73d9fb69`: other runtime
  sources landed since — wrapper pin unchanged); zero FLOAT_*
  p-code ops in the corpus (float question stays closed)
- 1.14d provenance: priv/game/1.14d MANIFEST lists no D2Launch.dll;
  patch.lst scan re-run live (1153 + 215 lines, 0 bad, 0 d2launch
  targets) — the sandbox's 1.14b D2Launch.dll IS the D2Launch.dll a
  1.14d install runs
- make poc test runtime -> exit 0
- python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar met: the FULL remainder taken — 22 new
D2Launch rows (>= 20 asked), the entire 23-body named pool, zero
overlap with ALL 210 landed entries; verdict table above; delta
4637 -> 4659; rerun stable x2; ZERO unexplained DIVERGED (the single
UL row is the witnessed zero-trace-divergence dead-flag class, budget-
stable at 20001/40001/80001). The one shortfall is honest and named,
per the mission's fallback: `0x6fa71ba0`'s BRANCHIND does not resolve
(no witnessable flow) — 232/233 with the gap named, not hidden.

PROPOSALS:
1. canonical-corpus refresh owners: fold d2launch-w3 (4637 + 22 =
   4659; category fold +21 V / +1 UNTRI) at the next refresh; the
   delta table above is ready to reconcile against.
2. deadflag-comparator-rule owners (landed): `0x6fa7cfc0` seeds
   2/3/6 join the upgrade-pass candidates (the probe shows 5/8
   seeds pass outright at 40001 — exactly the budget-edge shape the
   verified policy closes).
3. Ghidra/RE owners (no action taken by this lane): `0x6fa71ba0`
   would close the final body if its jump table were ever resolved
   (manual switch-analysis or a targeted GuidedJumps pass on
   `0x6fa71bde` in the persistent project); the corpus export
   `d2lw3_pcode.json` already carries the body for a zero-cost retry.
4. boot lane (observation): the 22 bodies verified here ARE the
   launcher's process-management core — the over-400 stratum
   (7/7 VERIFIED) covers BOOT.md's launcher-stage logic surface.

NEXT: none for D2Launch — the module's non-thunk census is CLOSED at
232/233 (family 232 rows; w1 export surface + w2 pool + w3 remainder;
the CJ gap permanent unless a jump-table resolution lands). The
difftest module graph's remaining un-closed families can be listed
from CANONICAL refresh state; a d2launch gap-closure micro-lane
(Ghidra switch resolution on `0x6fa71bde` + 1-body corpus) is the
only conceivable successor and is optional.
