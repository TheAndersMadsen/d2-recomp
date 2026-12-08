# D2LAUNCH_WIDEN1 — the D2Launch corpus enters the census-body pool

Lane glm2-d2launch-widen1 (wave-44 bench): same-family successor to the
landed seventeenth-module corpus
([D2LAUNCH_MODULE_DIFFTEST.md](D2LAUNCH_MODULE_DIFFTEST.md), `d2launch-w1`,
41 rows — the entire 1-export export surface). First widen round, corpus
`d2launch-w2` (family-round convention): **169 new rows**, non-leaf pool
first. The chained `--exclude` over ALL 41 w1 entries (zero overlap,
suite-asserted) leaves 192 non-thunk census bodies; this lane takes the
169 the standing recipe bounds cover, and the module's **leaf census
CLOSES at 40/40** with w1. Real PE reflinked under
`build/glm2-d2launch-widen1/sandbox/` (sha256 `292ed20df036d6bb…` == priv);
1.14d carryover re-proven live (MANIFEST no D2Launch.dll; both patch
installers zero D2Launch targets).
**Selection (frozen pre-run; exhaustive remainder strata over w1's
frozen census; a fresh census from persistent project `d2launch114b-b44`
is byte-identical):** float_cen = ALL 3 remaining float-hinted bodies —
w1's no-float rule excluded them; the 2026-10-09 fp80 lifter bump
(pcodelift `086f5d1eac51614b…`, CALLOTHER f2xm1/log2 oracle-scoped,
docs/reversing/FP80.md) lifts them via the established
`pcodelift_fp80.py` wrapper; cen_leaf = ALL 14 remaining non-float leaves;
cen_nonleaf = ALL 152 remaining non-float non-CJ ≤200-insn non-leaves.
Named out-of-scope remainder (23): 15 in the 201..400 band, 7 over-400, 1
computed-jump; 111 thunks out by design. Prepared: 169 / 37,046 ops / 40
distinct ops / 251 imports; **zero FLOAT_\* p-code ops module-wide**.

## Result (seeds 0–3, jobs 3, `--prefix 20001`; fp80 wrapper, lifter 086f5d1e)

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **159 (94.1%)** |
| UNTRIAGED-LIVENESS (named, zero trace divergence) | 9 |
| RECORD-ARTIFACT (function-level) | 1 |
| DIVERGED / UNSUPPORTED-OPS | **0 / 0** |

Per stratum: float_cen **3/3** (the float question CLOSES conclusive, the
D2Gdi pattern; `0x6fa8b18a` at 100% coverage), cen_leaf 13/14, cen_nonleaf
143/152. Mean pass coverage 65.6% (48 rows at 100%), op coverage 40/40,
147/169 run a seed to end. **The 10 non-pass rows** are all
zero-trace-divergence budget-edge (LIFTER.md §11 / FLAG_POLICY): 9 UL
(`0x6fa71b70` all 4 seeds; `0x6fa88d14` a full-window UL; `0x6fa74ff0`
3 UL + 1 RA seed; `0x6fa86595`, `0x6fa865c6`, `0x6fa84c20`, `0x6fa85a32`,
`0x6fa87a90`) + 1 RA (`0x6fa71ec0` s3, `shr` record after `0x6fa71f1c`
UNSAT for its own operand images, stream identical). Reruns run2/run3 == run1 on all 169
verdicts AND per-seed outcomes. Doubled-budget probe (80 pairs @ 40001):
zero lift-trap/driver-error/flags; 52 pass outright. The ONE raw probe
`fail` is a **placement artifact, witnessed**: `0x6fa85a32` s1 (`test →
SF` after `0x6fa85a45`) exists ONLY at the 40001 cut — 20001/20002/80001
all classify the seed UNTRIAGED-LIVENESS, pc stream identical
(`probe-p20002`/`probe-p80001` witnesses; w1's placement class, inverted
cut). The `0x6fa84c20` s1 `inconclusive` and record-window moves
(`0x6fa74ff0` s0, `0x6fa88d14` s0) are the same cut-edge family —
suite-pinned.

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UNTRI | RA | D | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (refresh-6 era) | 4468 | 4236 | 48 | 128 | 38 | 16 | 2 | 0 |
| d2launch-w2 (this lane) | +169 | +159 | 0 | +9 | +1 | 0 | 0 | 0 |
| combined after | **4637** | 4395 | 48 | 137 | 39 | 16 | 2 | 0 |

D2Launch family 41 → **210** (non-thunk rows 210/233; leaf census CLOSED;
thunks out-of-scope by design). Reproduce: `build/glm2-d2launch-widen1/` —
`select_d2launch_w2.py` + frozen `selection.json`, `d2lw2_pcode.json`
(persistent project `d2launch114b-b44`), `scale.py prepare --name
d2launchw2`, runs 1-3 + `probe-seeds8` + placement witnesses,
`d2lw2_tables.md`; deadflag policy at its historical default (harness
succession shas in `provenance.json`). Gates: suite (24 tests, 0 skips) +
`make poc test runtime` + `repo_guard.py tree` green.
