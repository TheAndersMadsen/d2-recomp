# DCC remainder sweep — dirs≠1 stratum (wave 44, glm2-dcc-remainder)

Status: **COMPLETE (wave 44, finished by glm2-dcc-tail; re-audited at
wave 45 HEAD 1e0de94 by w45-dcc_tail — pending 0, see the audit section
below).** The first
slice (1,244 files / 142,856 frames, 100.000%) hit its budget stop by
design; the T3 server restart then truncated the lane's `state.json` to
0 bytes mid-resume, so the finishing lane re-ran the driver over the
FULL remainder fresh — one uninterrupted run, no budget stop, covering
the earlier slice too. Machinery: reuse pattern of `build/glm2-dcc-sweep/
sweep.py` + `tests/glm_wave2/dcc_spotcheck_test.py` (shipped
runtime/src/dcc.c vs tools/celview.py's independent Python decoder).
The worker's test (`tests/glm_wave2/dcc_remainder_test.py`) covers the
set algebra; the sweep driver + sha-keyed state live under
`build/glm2-dcc-remainder/` (gitignored, resumable).

## Set algebra (measured)

| Stratum | Files |
|---|---|
| Census-OK DCCs (total) | 21,487 |
| dirs=1 (covered by earlier tiers' sampling + full sweep) | 2,878 excluded |
| dirs=16 (covered by DCC_DIRS16.md stratified tier) | 14,405 excluded |
| **dirs≠1,≠16 remainder** | **4,204** (167.9 MB) |

## Results (complete — run 2026-10-08, fresh full-remainder, gcc)

**4,204 files / 387,876 frames / agreement 4,204/4,204 = 100.000% / 0
disagreements / 0 unresolved / 0 census-sha drift / 0 pending.**
Byte-identical full pixel blobs (spot-check protocol unchanged): frame
counts (C == Python == dirs*fpd == census), per-frame dims + FNV-1a,
streams_exact == 1, sub-stream read == declared, endpad C == Python in
[0,8), census detail cross-check.

| dirs | files | frames | agree |
|---|---|---|---|
| 4  | 54   | 3,212   | 54   |
| 8  | 4,102 | 374,872 | 4,102 |
| 32 | 48   | 9,792   | 48   |
| **total** | **4,204** | **387,876** | **4,204** |

Budget: 447.9 s wall of the 840 s cap (53%; Python-oracle decode
431.3 s of it — ~2.57 µs/B over 167.9 MB, vs 2.30 µs/B predicted).
Resume proof: rerun state-skips all 4,204 in <0.1 s, identical
headline. Raw logs: `build/glm2-dcc-remainder/sweep-tail1.log` (fresh)
+ `sweep-tail2-resume.log` (state-skip rerun); per-file rows in
`state.json` (sha256/fnv/frames only, never game bytes).

### DCC pixel-verification roll-up (all tiers, pairwise sha-disjoint)

| tier | stratum | files | frames | agree |
|---|---|---|---|---|
| DCC_FULL_SWEEP | dirs=1 (+2 dirs=16 patch), exhaustive | 679 | 6,456 | 679 |
| DCC_DIRS16 | dirs=16, stratified sample 18/14,405 | 18 | 3,552 | 18 |
| **this lane** | dirs∈{4,8,32}, **exhaustive** | **4,204** | **387,876** | **4,204** |
| **total** | | **4,901** | **397,884** | **4,901** |

Verified disjointness: all 679 FULL_SWEEP sha256s occur in the 21,487
ASSET_SWEEP_FULL population (excluded from the remainder by the dirs
filter, 0 in the remainder); DIRS16's 18 samples overlap the 679 by 0;
the remainder is disjoint from both by the dirs filter (set algebra
above, test-enforced).

## Honesty

- The completed run is exhaustive over the dirs∈{4,8,32} stratum — no
  order/sampling bias remains in THIS tier (the earlier 1,244-file
  front-slice caveat is moot: the fresh re-run covered all 4,204,
  heavy tail included, with the truncated 0-byte state carrying no
  stale verdicts).
- Zero disagreements observed anywhere in DCC dual-decoder evidence
  (16-sample tier, 679-file exhaustive, 18-file dirs16, 4,204-file
  remainder): nothing to reduce — no C bug, Python-oracle bug, spec
  ambiguity, or damaged-source attribution arose in this stratum.
- Cross-implementation + invariant evidence, NOT human visual
  confirmation; shared-misreading risk is what dcc_test.c paper
  fixtures, the spot-check's hand golden, and the authored dirs=8
  fixture (tests/glm_wave2/dcc_remainder_test.py) address. Equality is
  byte-level over the full blob, not hash-only; gcc ran the sweep,
  clang agreement is the suite's own machinery leg.
- The dirs=16 stratum remains a 0.12% stratified sample — the only DCC
  stratum without exhaustive pixel coverage.

## Follow-up

DONE: the 2,960-file tail (and the full remainder) is verified; the
machinery + this doc are the record. The one open fold-in is
DCC_FULL_SWEEP.md's coverage story (not owned by this lane) —
proposed wording: the dirs∈{4,8,32} stratum is exhaustively
pixel-verified per this doc, leaving dirs=16 as the only sampled DCC
stratum; roll-up 4,901 files / 397,884 frames, 100.000%.

## Wave 45 audit (w45-dcc_tail, HEAD 1e0de94, 2026-10-08)

Resume-first inspection: the tail was already complete, so nothing was
re-decoded. Evidence, all reproducible:

- **Resume proof at this HEAD**: `nice -n 10 python3
  build/glm2-dcc-remainder/run_remainder.py --budget-s 120` state-skips
  all 4,204 rows (0.0 s decode wall) and reproduces the headline
  exactly: 4,204 files / 387,876 frames / 100.000%, pending 0,
  budget_stop false, sha drift 0. The new report.json differs from the
  frozen wave 44 snapshot (kept at
  `build/w45-dcc_tail/report-w44-fresh.json`) ONLY in the per-run
  `run`/`harness` path fields; every verdict number is identical.
  Log: `build/w45-dcc_tail/resume-w45.log`.
- **No decoder staleness**: `runtime/src/dcc.c` last changed
  d160436 (2026-10-07 09:17), i.e. BEFORE the wave 44 sweep
  (2026-10-08 06:16) — the persisted verdicts were produced by the
  same shipped decoder this wave audits.
- **Live census re-derivation** (tracked code, independent of the
  prunable `build/` driver): population 21,487, excluded
  {1: 2,878, 16: 14,405}, remainder 4,204 — and the live remainder
  path set EQUALS the state key set exactly (no gaps, no extras).
- **Bounded live probe (default-on, 3 files ≈ 2.8 KB)**: the smallest
  remainder file per dirs value through the full dual-decoder protocol
  at this HEAD, decode coverage and pixel equivalence as separate
  layers; gcc AND clang blobs byte-identical to the Python oracle, and
  the live rows match the persisted wave 44 rows (sha256/box0/
  endpad_max/fnv_all). Live agreement evidence covers exactly these 3
  files; the full-corpus claim remains the wave 44 state's.
- New audit suite: `tests/glm_wave45/dcc_tail_test.py` (4 tests,
  SKIP-never-FAIL when census/extract evidence is absent); it fails
  loudly on census/state drift instead of passing stale numbers.

Run: `python3 tests/glm_wave45/dcc_tail_test.py` → OK, 4 tests, ~1.3 s.
