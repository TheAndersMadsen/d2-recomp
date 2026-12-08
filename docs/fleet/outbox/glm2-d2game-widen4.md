# outbox — glm2-d2game-widen4 (wave 44)

FILES:
- tests/glm_wave2/d2game_widen4_test.py (owned, new; 20 fast tests:
  widen4 selection recipe on synthetic fixtures incl. chained priors
  over ALL THREE landed corpora + non-leaf-majority strata + wholesale
  401-800 band + no-ordinal/no-float invariants + determinism, real
  sandbox sha == priv + frozen census/meta sha pins, corpus artifacts
  with SKIP-not-fail: selection shapes 60 = 12+24+14+10, non-leaf
  majority 48/60, disjointness from ALL landed D2Game rows (181 unique
  priors + 5 gated), prepared jsonl == selection, verdict table 58/2
  at `--prefix 20001` seeds 4 seed-base 0, zero-unexplained-nonpass
  invariant, §11 seed-level pins for the 2 budget-edge liveness rows,
  401-800 band 10/10 (pool exhausted), nonleaf bands 46/48, op-type
  coverage over VERIFIED rows, rerun stability x2, 6,099 -> 6,159
  delta)
- docs/fleet/D2GAME_WIDEN4.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2game-widen4.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2game-widen4/: sandbox reflink
  D2Game.dll (sha256 `a9f8f9c014a7…` == priv), frozen census
  `870c9c2d…` + meta `33b48ed5…` copied sha-identical from the
  w1/w2/w3 trees, select_d2game_widen4.py + d2w4_*.txt strata +
  all_entries.txt + selection.json, d2w4_pcode.json (persistent
  project d2game114b-b44), prepared d2game/, d2w4-run{1,2}/,
  d2w4_tables.md, gate/run logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane

VERIFY:
- python3 tests/glm_wave2/d2game_widen4_test.py
  -> Ran 20 tests in 0.3s — OK
- make poc test runtime -> exit 0 (poc OK; test 24 tests OK;
  runtime 35/35 module PASSes)
- python3 tools/repo_guard.py tree
  -> clean — no Blizzard binaries/assets tracked (0 violations)

CORPUS (d2w4-run1, seeds 0-3, jobs 3, cache off, prefix 20001; 60 rows):
- verdicts: 58 VERIFIED-IDENTICAL (96.7%) / 2 UNTRIAGED-LIVENESS /
  0 RECORD-ARTIFACT / 0 INCONCLUSIVE / 0 DIVERGED / 0
  UNSUPPORTED-OPS / 0 FAIL — best pass rate of the four D2Game strata
- per stratum: leaf_small 12/12, nonleaf_small 23/24, nonleaf_mid
  13/14, nonleaf_deep_all 10/10 (401-800 band EXHAUSTED by this lane)
- non-leaf majority: 48/60 rows (the in-world execution priority;
  both non-pass rows are themselves non-leaf bodies)
- coverage: mean pass 35.4%; op-type 100% (39/39 distinct ops in
  VERIFIED rows); 48/60 run a seed to function end; 237/240 seed
  outcomes clean
- x2: d2w4-run2 == run1 on verdicts AND per-seed outcomes (60/60)
- census dimensions: ordinals closed 49/49 (widen3), float exhausted
  16/16 (widen2+widen3); after this lane the 401-800 band is closed
  too; remaining pools: leaves <=200 113, non-leaves <=200 1,644,
  201-400 70

DELTA vs canonical: 6,099 -> 6,159 rows (+60: +58 V, +2 UL, +0 VD,
+0 OR, +0 RA, +0 INC, +0 DIVERGED); D2Game module corpus 177 -> 237
(224 V-ID).

STATUS: done — 60 new rows (>= 24 required), zero unexplained
DIVERGED, both non-pass rows named (LIFTER.md §11 budget-edge prefix
dead-flag class, per-seed flag pins, >=1 clean seed each), x2 stable.

PROPOSALS: none outside my ownership. (Higher-value next-lane note,
from this lane's data: the §11 budget-edge prefix class keeps
recurring on longer bodies at prefix 20001 — a dead-flag-image-aware
prefix compare would likely convert future UL rows to V wholesale;
LIFTER.md §11 already names the mechanism.)

NEXT: d2game-widen5 on the remaining census pools (leaves <=200 113,
non-leaves <=200 1,644, 201-400 70) — or, higher value per row, aim
the slice at the call-sites the in-world boot exercises (post-create
gameplay seams: inventory/save paths per impl-ingame2's positive
probes), so corpus rows land on execution-reachable bodies.
