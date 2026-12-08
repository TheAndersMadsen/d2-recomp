# status — glm2-d2launch-widen1 (wave 44, bench)

Lane: the D2Launch family's first widen round — corpus `d2launch-w2`
moves the corpus from the w1 export surface (41 rows) into the
CENSUS-BODY pool, non-leaf pool first, with zero w1 overlap (chained
exclude over ALL 41 w1 entries, suite-asserted). First D2Launch corpus
run on the bumped fp80 lifter. LANDED.

1. **Corpus `d2launch-w2`: 169 new rows** (3 float_cen + 14 cen_leaf +
   152 cen_nonleaf ≤200) on the real D2Launch.dll 1.14b PC-100x
   (reflink sandbox, sha256 `292ed20df036d6bb…` == priv). Selection
   frozen pre-run over w1's reused frozen census; a fresh census from
   the persistent Ghidra project `d2launch114b-b44` is byte-identical
   (`d2lw2_census.json`). **Leaf census CLOSES 40/40** with w1; non-
   thunk rows 210/233 (thunks out by design); named remainder 23 =
   15×201..400 band + 7×over-400 + 1 computed-jump (the NEXT widen's
   pool). Prepared 169 / 37,046 ops / 40 distinct / 251 imports.
2. **Lifter: the fp80 transcendental succession bump** — live
   tools/recomp/pcodelift.py sha256 `086f5d1eac51614b…` (2026-10-09,
   fda19f0/c0be0f7e; docs/reversing/FP80.md), cited in
   `provenance.json` alongside the lane-local `pcodelift_fp80.py`
   wrapper (sha `3006113e…` as snapshotted by run.py; runtime hash
   `74ee73d9fb69`). Float stratum 3/3 PASS; **zero FLOAT_\* p-code ops
   module-wide** (w1+w2) — the census float hint is
   mnemonic-conservative, the float question CLOSES conclusive (the
   D2Gdi pattern). CALLOTHER rows (LOCK/UNLOCK + one unknown-userop
   hook) verify too.
3. **Verdicts: 159 VERIFIED-IDENTICAL (94.1%) / 9 UNTRIAGED-LIVENESS /
   1 RECORD-ARTIFACT / 0 unexplained DIVERGED / 0 lift-trap / 0
   UNSUPPORTED-OPS.** Mean pass coverage 65.6% (48 rows at 100%), op
   coverage 40/40, 147/169 run a seed to end. The 10 non-pass rows are
   all zero-trace-divergence budget-edge (LIFTER.md §11 / FLAG_POLICY
   classes); the RA row `0x6fa71ec0` s3 (`shr` record after
   `0x6fa71f1c` UNSAT for its own operand images, stream identical).
   Reruns `d2lw2-run2/-run3` == run1 on all 169 verdicts AND per-seed
   outcomes.
4. **The probe's ONE raw `fail` is a placement artifact, witnessed.**
   `0x6fa85a32` seed 1 (`test → SF` after `0x6fa85a45`) fails ONLY at
   prefix 40001; 20001 (run1), 20002, and 80001 all classify the seed
   UNTRIAGED-LIVENESS with the pc stream identical throughout (witness
   runs `probe-p20002`/`probe-p80001`) — w1's placement class at the
   inverted cut. The `0x6fa84c20` s1 `inconclusive` (boundary log
   lengths; UL at 20001+80001) and the record-window moves
   (`0x6fa74ff0` s0 RA→UL, `0x6fa88d14` s0 UL→RA) are the same
   cut-edge family; all four moving seeds are suite-pinned
   (`PROBE_MOVES`), everything else byte-stable across budgets.
5. **1.14d provenance re-proven live** (tools/intake.py patch.lst
   parse): classic 1153 + LoD 215 lines, 0 bad, zero D2Launch targets;
   MANIFEST lists no D2Launch.dll — a 1.14d install runs the
   base-install 1.14b bytes verified here.

## Corpus after the lane

| scope | rows | V | VD | UNTRI | RA | D | INC | U |
|---|---|---|---|---|---|---|---|---|
| canonical (refresh-6 era) | 4468 | 4236 | 48 | 128 | 38 | 16 | 2 | 0 |
| d2launch-w2 (this lane) | +169 | +159 | 0 | +9 | +1 | 0 | 0 | 0 |
| **combined after** | **4637** | 4395 | 48 | 137 | 39 | 16 | 2 | 0 |

D2Launch family 41 → 210. Full tables:
`build/glm2-d2launch-widen1/d2lw2_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2launch_widen1_test.py` → 24 tests OK,
  **0 skips** (selection recipe, census facts, byte-identical census,
  lifter-sha pin, w1 disjointness, verdict table, per-seed pins,
  float closure, op coverage, rerun x2, probe + placement witnesses,
  delta)
- fresh corpus runs 1-3 identical recipe (prefix 20001, seeds 4, jobs
  3, cache off) + probe-seeds8 @40001 + two placement-witness probes
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; shared tools untouched
(scale/run/compare/pcodelift/export_pcode read-only; the fp80 wrapper
is a lane-local copy under build/glm2-d2launch-widen1/). Artifacts
under build/glm2-d2launch-widen1/ (gitignored; sandbox is a reflink).
