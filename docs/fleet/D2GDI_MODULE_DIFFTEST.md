# D2GDI_MODULE_DIFFTEST — D2Gdi.dll as the difftest corpus's twelfth module

Lane glm2-d2gdi-difftest (wave-44 bench #60): the module-agnostic
differential harness pointed at D2Gdi.dll — the graphics-abstraction
module (palette/surface/clip helpers, directly adjacent to the landed
render vertical) — beyond Game.exe, DSETUP.dll (40), Storm (179),
D2Game (114), D2Common (1257), D2Win (70), D2Client (64), D2CMP (67):
**42 new rows** (`d2gdi-w1`), a first D2Gdi stratum; real PE reflinked
under `build/glm2-d2gdi-difftest/sandbox/` (sha256 `8a63072935d74b4a…`
== priv, 53,302 B). D2Gdi is the corpus's **9th PE**.
**1.14d provenance.** `priv/game/1.14d/` ships no D2Gdi.dll (no
MANIFEST row) and both 1.14d patch installers carry zero D2Gdi
patch.lst targets (tools/intake.py scan: classic 1153 + LoD 215 lines,
0 bad) — a 1.14d install runs the base-install 1.14b PC-100x bytes
verified here (the base-install carryover finding, now seven DLLs wide).
**Selection (frozen pre-run; the d2win/d2cmp recipe + one documented
sizing note).** D2Gdi.dll 1.14b: image base 0x6f890000, ordinal base
10000, exactly **4 export slots** — ALL code-bearing, zero named, zero
empty, zero aliases; ALL 4 ordinals census-backed (zero census-missing,
zero float-hinted, zero computed jumps, none over 400 insns). Census
132 functions / 18 thunks / 30 leaves. Strata (42 unique bodies):
ord_leaf = ALL 2 census-leaf ordinals; ord_call = ALL 2 remaining
ordinals — **the module's COMPLETE export surface, exhaustively**;
small/medium 12+12 leaves ≤48/≤200; nonleaf = 14 (RAISED from the
family's 8: a 4-ordinal module clears the lane's ≥40-row evidence bar
only with a deeper nonleaf stratum). Prepared: 42 / 14,842 ops / 40
distinct ops; 2 BRANCHIND both resolved; 95 imports validated.

## Result
| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **39 (92.9%)** |
| UNTRIAGED-LIVENESS (named) | 3 |
| RECORD-ARTIFACT (function-level) | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **2/2**, ord_call **2/2** (export surface 4/4),
nonleaf **14/14**, small 11/12, medium 10/12; mean pass coverage 57.8%
(8 rows at 100%), op-type coverage 40/40 distinct ops, 32/42 run a
seed to function end. Biggest verified: `FUN_6f891c00` (1,286 ops).
**The three non-pass rows** (budget-edge classes; zero trace
divergence anywhere): `0x6f896240` (small, 24-insn prefix dead-flag
class, seeds 0/2/3 — LIFTER.md §11; seed 1 passes), `0x6f895020`
(medium, 86 ops: seeds 0/2/3 record-artifact, ALL naming the SAME
`cmp` @ `0x6f895021` producer; seed 1 runs a 2,562-insn agreeing
prefix), `0x6f895f50` (medium, 604 ops: seed 2 record-artifact
`shr` @ `0x6f895f6d`, seed 3 prefix class; seeds 0/1 pass).
Reruns `d2g1-run2/-run3` == run 1 on all 42 verdicts AND per-seed
outcomes. Probe (24 seed-pairs, `--seeds 8 --prefix 40001`): zero
seeds land on a semantic-divergence class; every record seed keeps its
run1 producer site; one seed (`0x6f895f50` s2) drifts record-artifact
→ untriaged-liveness — placement between adjacent classified buckets,
not semantics (the d2cmp precedent). Zero DIVERGED anywhere.
## Delta vs the canonical combined corpus
| scope | rows | V | VD | UNTRI | RA | DIV | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (21 families) | 2349 | 2257 | 22 | 51 | 16 | 2 | 1 | 0 |
| d2cmp-w1 (landed post-canonical) | +67 | +57 | 0 | +6 | +4 | 0 | 0 | 0 |
| combined before | 2416 | 2314 | 22 | 57 | 20 | 2 | 1 | 0 |
| d2gdi-w1 (this lane) | +42 | +39 | 0 | +3 | 0 | 0 | 0 | 0 |
| combined after | **2458** | 2353 | 22 | 60 | 20 | 2 | 1 | 0 |

Reproduce: `build/glm2-d2gdi-difftest/` — census (project
`d2gdi114b-b44`), `select_d2gdi.py`, `scale.py prepare --name d2gdi`,
`run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`
(runs 1-3), `probe-seeds8`, `scale.py report`. Isolated bodies under
the stub policy; a first stratum — 42/114 non-thunk bodies (29%), not
a whole-module claim. Gates: suite (18 tests) + `make poc test runtime`
+ `python3 tools/repo_guard.py tree` green.
