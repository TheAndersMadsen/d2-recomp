# D2DIRECT3D_MODULE_DIFFTEST — D2Direct3D.dll as the difftest corpus's seventeenth module

Lane glm2-d2direct3d-difftest (wave-44 bench, RELAUNCH r2): the module-agnostic
differential harness pointed at D2Direct3D.dll — the Direct3D renderer module
(the fourth render-wrapper family after D2Gdi/D2DDraw/D2Glide) — the
SEVENTEENTH family and the corpus's **17th distinct PE**: **41 new rows**
(`d2direct3d-w1`); real PE reflinked under `build/glm2-d2direct3d-difftest/
sandbox/` (sha256 `cb1437e7aa435748…` == priv, 110,651 B).
**1.14d provenance.** `priv/game/1.14d/` ships no D2Direct3D.dll (no MANIFEST
row); both 1.14d patch installers carry zero D2Direct3D patch.lst targets
(tools/intake.py scan: classic 1153 + LoD 215 lines, 0 bad) — a 1.14d install
runs the 1.14b PC-100x base-install bytes verified here (carryover finding).
**Module shape.** D2Direct3D.dll 1.14b: image base 0x6f8a0000, ordinal base
10000, **exactly ONE export slot** — ordinal 10000 → `0x6f8a1000`, a 2-insn
census leaf (the `GetProcAddress(module, 10000)` video-driver dispatch shape
of D2DDraw/D2Glide), zero named exports/aliases/empty/census-missing/float/
computed/over-400 ordinals. Census 245 functions / 27 thunks / 54 non-thunk
leaves; 24 float-hinted bodies excluded (the d2cmp/d2net no-float rule), zero
computed jumps, 5 over-400 bodies; the 73-insn PE entry `0x6f8ab318` is
census-backed but NOT band-picked (widen2 pool).
**Selection (frozen pre-run; the d2glide-w1 one-ordinal recipe, sizing note
kept).** Strata (41 unique bodies): ord_leaf = the 1 ordinal (exhaustive);
ord_call empty; small 12 / medium 12 census leaves; nonleaf raised 8 → 16,
clearing the ≥40-row bar exactly as D2Glide did (1+0+12+12+16). Prepared
41 / 16,819 ops / 38 distinct ops, 2 BRANCHIND (both resolved), 114 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **36 (87.8%)** |
| UNTRIAGED-LIVENESS (named) | 5 |
| RECORD-ARTIFACT | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **1/1 — the module's complete eligible export surface
verified** (the dispatch body `0x6f8a1000`), small 10/12, medium 9/12,
nonleaf **16/16**; mean pass coverage 57.1% (10 rows at 100%), op-type
coverage 38/38 distinct ops in VERIFIED rows, 29/41 run a seed to function
end. Static-CRT `_memset`/`_strlen`/`_strchr` verify; **`_strncpy` is
budget-edge — the SAME static-CRT body D2Win/Fog/D2Glide/D2Client saw
budget-edge, now five modules wide.** **The five non-pass rows** are ALL the
budget-edge dead-flag class (LIFTER.md §11, stream identical, zero trace
divergence): `_strncpy 0x6f8afa10` (medium; s1/s3), `0x6f8a6690` (medium; s0),
`0x6f8a9420` (medium; s0/s2), `0x6f8a3390` (small; s3), `0x6f8ab210` (small;
ALL 4 seeds, a 2562-insn stream class); reruns `d3r1-run2/-run3` == run 1 on
all 41 verdicts AND per-seed outcomes. **Doubled-budget probe** (40 pairs,
8 seeds × prefix 40001): zero fail/flags/lift-trap anywhere; run1 seeds keep
their outcomes except TWO adjacent-bucket placement drifts (`0x6f8a3390`/
`_strncpy` seeds flip UL → record, the d2cmp/d2gdi/d2gfx precedent), each
naming a stable producer (`test` @ `0x6f8a33a8`; `shr` @ `0x6f8afa2d`).
## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 27-family table (CANONICAL_CORPUS_REPORT.md, refresh-3) | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| d2sound-w1 + d2gfx-w1 + d2ddraw-w1 + d2glide-w1 + bnclient-w1 (landed post-refresh-3, unfolded) | +306 | +289 | 0 | +15 | +2 | 0 | 0 | 0 |
| combined before | 3144 | 2996 | 47 | 67 | 30 | 2 | 2 | 0 |
| d2direct3d-w1 (this lane) | +41 | +36 | 0 | +5 | 0 | 0 | 0 | 0 |
| combined after | **3185** | 3032 | 47 | 72 | 30 | 2 | 2 | 0 |

The two DIVERGED stay the classified pair (storm ord 492, d2common ord
10621). Reproduce: `build/glm2-d2direct3d-difftest/` — census (project
`d2direct3d114b-b44`), `select_d2direct3d.py` → filtered export, `scale.py
prepare --name d2direct3d`, `run.py --funcs all --seeds 4 --jobs 3
--cache-dir "" --prefix 20001` (runs 1-3), `probe-seeds8`, `scale.py report`.
Isolated stub-policy bodies — a first stratum, 41 of 218 non-thunk bodies
(19%), the ordinal surface being the module's REAL export surface in full.
Gates: `make poc test runtime`, `python3 tools/repo_guard.py tree` green.
