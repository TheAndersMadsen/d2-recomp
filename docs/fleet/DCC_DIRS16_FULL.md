# DCC dirs=16 FULL sweep — exhaustive pixel tier over the unit-rotation stratum

Lane: wave 44 `glm2-dcc-dirs16-full` (succeeds `glm2-dcc-dirs16`'s
18-file stratified sample, DCC_DIRS16.md): the same dual-decoder
protocol over ALL census-OK dirs=16 DCCs — the cap, lifted.

## Method

1. Population: `build/glm2-asset-sweep/state.json` records, `fmt=dcc`,
   `v=OK`, dirs EXACTLY 16 in the census detail (strict parse, not a
   substring accident), on disk, sha-deduped first-archive-owns:
   **14,405 files / 386,701,348 bytes, 0 missing, 0 sha drift.**
2. Cap lift: the sample lane's `stratify()` (TARGET_FILES=18) is never
   called — `build/glm2-dcc-dirs16-full/run_dirs16_full.py` imports
   `tests/glm_wave2/dcc_dirs16_test.py` UNCHANGED and runs every file
   through `lane.verify_sample`: frame counts C == Python == 16*fpd ==
   census, blob BYTE-identical, per-frame dims + FNV-1a, streams_exact
   == 1, sub-stream reads == declared, endpad in [0, 8), census match.
3. Parallel + resumable: ProcessPoolExecutor, one gcc+clang-compiled
   harness per worker in its own run dir (no races); `state.json`
   keyed by path — prior AGREE rows whose sha256 matches resume-skip.
4. Tests: `tests/glm_wave2/dcc_dirs16_full_test.py` — population math,
   cap lifting, resume semantics (synthetics) + the authored fixture
   through the driver's verify path; real run = opt-in, SKIP w/o census.

## Results (run 2026-10-08, fresh, 10 workers)

**14,405 files / 2,843,360 frames / agreement 14,405/14,405 = 100.000%
/ 0 disagreements / 0 unresolved / 0 census-sha drift.** All v6; every
frame dual-decoder byte-identical. Worst trailing pad 7 bits.

Per-fpd rollup (agree == files on every row; fpd 22/26/29–39 absent):

| fpd | files | frames | | fpd | files | frames |
|---|---|---|---|---|---|---|
| 1 | 34 | 544 | | 14 | 554 | 124,096 |
| 2 | 3 | 96 | | 15 | 1,099 | 263,760 |
| 3 | 238 | 11,424 | | 16 | 1,950 | 499,200 |
| 4 | 71 | 4,544 | | 17 | 362 | 98,464 |
| 5 | 548 | 43,840 | | 18 | 412 | 118,656 |
| 6 | 462 | 44,352 | | 19 | 665 | 202,160 |
| 7 | 298 | 33,376 | | 20 | 826 | 264,320 |
| 8 | 3,985 | 510,080 | | 21 | 102 | 34,272 |
| 9 | 128 | 18,432 | | 23 | 291 | 107,088 |
| 10 | 599 | 95,840 | | 24 | 122 | 46,848 |
| 11 | 46 | 8,096 | | 25 | 2 | 800 |
| 12 | 1,407 | 270,144 | | 27 | 2 | 864 |
| 13 | 197 | 40,976 | | 28 | 1 | 448 |
| | | | | 40 | 1 | 640 |

Size bands: <8K 1,792/222,544; 8–32K 8,922/1,695,408; 32–128K
3,624/906,640; >=128K 67/18,768 (files/frames) — all 100.000%.
Archives: d2data 41, d2char 9,438, d2exp 4,926 — all 100.000%.

## Budget

Cap 15 min; actual fresh sweep 188.3s verify wall, 10 workers
(~15,100 frames/s dual-decoded; plan/hash 0.3s). Resume rerun:
14,405/14,405 state-skips, headline reproduced, < 1s verify. State
holds hashes/counts, never game bytes.

## Honesty notes

- 100% = cross-implementation byte-identity + stream invariants, NOT
  visual confirmation; shared-misreading risk is addressed by
  dcc_test.c paper fixtures, the spot-check's hand golden, and the
  authored 16-direction fixture. Census counts not re-derived (0 drift
  over 14,405 re-hashes).
- A mid-run headline bug (30 resume-skipped AGREE rows miscounted as
  disagreements) was REPORTING only: zero DISAGREE lines in the run
  log; aggregation now derives from per-file rows, re-proven fresh.
- The sweep ran gcc (every worker harness also clang-clean); the
  sample lane's rerun + clang determinism legs cover that axis.

## Reproduce

    python3 build/glm2-dcc-dirs16-full/run_dirs16_full.py --fresh  # ~3 min
    python3 tests/glm_wave2/dcc_dirs16_full_test.py -v  # real run opt-in
    # needs build/glm2-asset-sweep/state.json; else SKIP. Per-file
    # sha/fnv/endpad: build/glm2-dcc-dirs16-full/{report,state}.json
