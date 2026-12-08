# outbox — glm2-d2game-widen3 (wave 44)

FILES:
- tests/glm_wave2/d2game_widen3_test.py (owned, new; 19 fast tests:
  widen3 selection recipe on synthetic fixtures incl. chained priors
  over BOTH landed corpora + exhaustion strata + determinism, real
  sandbox sha == priv + frozen census/meta sha pins, corpus artifacts
  with SKIP-not-fail: selection shapes 63 = 12+12+12+12+5+1+9,
  disjointness from ALL landed D2Game rows (114 priors + 5 gated),
  prepared jsonl == selection, verdict table 59/4 at `--prefix 20001`
  seeds 4 seed-base 0, zero-unexplained-nonpass invariant, §11
  seed-level pins for the 4 budget-edge liveness rows, 801+ band 5/5,
  float census exhausted 10 rows (9 V + 1 named UL), op-type coverage
  over VERIFIED rows, rerun stability x2, 5,924 -> 5,987 delta)
- docs/fleet/D2GAME_WIDEN3.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2game-widen3.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2game-widen3/: sandbox reflink
  D2Game.dll (sha256 `a9f8f9c014a7…` == priv), frozen census
  `870c9c2d…` + meta `33b48ed5…` copied sha-identical from the w1/w2
  trees, select_d2game_widen3.py + d2w3_*.txt strata + all_entries.txt
  + selection.json, d2w3_pcode.json (persistent project
  d2game114b-b44), prepared d2game/, d2w3-run{1,2}/, d2w3_tables.md,
  gate/run logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane

VERIFY:
- python3 tests/glm_wave2/d2game_widen3_test.py
  -> Ran 19 tests in 0.4s — OK
- make poc test runtime -> exit 0 (poc OK; test 24 tests OK;
  runtime 35/35 module PASSes). Note: one intermediate run failed in
  runtime/kernel32_rsrc_adapters — a FOREIGN module another agent was
  actively editing (runtime/src/kernel32_rsrc_adapters.c had uncommitted
  changes mid-run); it went green on their fix (5,805 checks, 0 failed)
  and the final combined gate exits 0. Not my lane's file; untouched.
- python3 tools/repo_guard.py tree
  -> clean — no Blizzard binaries/assets tracked (0 violations)

CORPUS (d2w3-run1, seeds 0-3, jobs 3, cache off, prefix 20001; 63 rows):
- verdicts: 59 VERIFIED-IDENTICAL (93.7%) / 4 UNTRIAGED-LIVENESS /
  0 RECORD-ARTIFACT / 0 INCONCLUSIVE / 0 DIVERGED / 0 UNSUPPORTED-OPS /
  0 FAIL
- per stratum: leaf_small_rest 10/12, nonleaf_small 12/12,
  nonleaf_mid_rest 11/12, nonleaf_deep_rest 12/12, nonleaf_xdeep 5/5,
  float_leaf_rest 1/1, float_nonleaf_rest 8/9
- coverage: mean pass 38.3%; op-type 100% (47/47 distinct ops in
  VERIFIED rows); 42/63 run a seed to function end
- x2: d2w3-run2 == run1 on verdicts AND per-seed outcomes (63/63)
- ordinal frontier: 49/49 census-eligible export ordinals now landed
  (25 w1 + 24 widen2); the 4 unlanded slots named (3 no-census-body +
  1 thunk) — future D2Game lanes are census-bodies-only
- float census: exhausted (16/16 = widen2 6 + widen3 10)

DELTA vs canonical: 5,924 -> 5,987 rows (+63: +59 V, +4 UL, +0 RA,
+0 INC, +0 DIVERGED); D2Game module corpus 114 -> 177 (166 V-ID).

STATUS: done — 63 new rows (>= 24 required), zero unexplained
DIVERGED, all four non-pass rows named (LIFTER.md §11 budget-edge
prefix dead-flag class, per-seed flag pins, >=1 clean seed each).

PROPOSALS: none outside my ownership. (Observation only: the lane
overlapped active edits to runtime/src/kernel32_rsrc_adapters.c; the
shared `make runtime` gate went red mid-edit and green after the
owning agent's fix — fleet etiquette held, no action needed.)

NEXT: d2game-widen4 on the remaining census pools (leaves <=200 125,
non-leaves <=200 1,668, 201-400 84, 401-800 10) — or, higher value per
row, aim the next D2Game slice at the call-sites the in-world boot now
exercises (post-create gameplay seams), so corpus rows land on
execution-reachable bodies.
