# D2GLIDE_MODULE_DIFFTEST — D2Glide.dll as the difftest corpus's fourteenth module

Lane glm2-d2glide-difftest (wave-44 bench): the module-agnostic differential
harness pointed at D2Glide.dll — the 3dfx Glide passthrough renderer — the
roster's fourteenth module family and the corpus's **12th distinct PE** —
**41 new rows** (`d2glide-w1`), a first D2Glide stratum; sandbox PE reflinked
(sha256 `042d82ffb52d6da6…` == priv, 94,264 B) under `build/glm2-d2glide-difftest/`.
**1.14d provenance:** `priv/game/1.14d/` ships no D2Glide.dll (no MANIFEST row)
and both 1.14d patch installers carry zero D2Glide patch.lst targets
(tools/intake.py scan: classic 1153 + LoD 215 lines, 0 bad) — a 1.14d install
runs the base-install 1.14b PC-100x bytes verified here (carryover finding,
now ten modules wide).

**The module shape (new extreme for the family recipe).** D2Glide.dll 1.14b:
image base 0x6f870000, ordinal base 10000, **exactly ONE export slot**
(ord 10000 → `0x6f871000`, a 2-insn census leaf), zero named exports/aliases/
census-missing/float/computed/over-400 ordinals — the smallest ordinal
surface seen (D2Gdi had 4). Behind that shell the DLL statically links the
3dfx Glide 3.x runtime: Ghidra FunctionID names **36 gr*/gu* bodies**
(grSstWinOpen, guGammaCorrectionRGB, …). Census 276 functions / 59 thunks /
53 non-thunk leaves; 27 float-hinted bodies excluded (no-float w1 rule).

**Selection (frozen pre-run; d2gdi-w1 exhaustive-ordinal recipe, sizing note
pushed further).** Strata (41 unique bodies): ord_leaf = the 1 ordinal
(exhaustive); ord_call empty; small 12 / medium 12 census leaves; **nonleaf
raised 8 → 16** — a 1-ordinal module clears the ≥40-row bar only with deeper
census strata (1+0+12+12+16). Prepared 41 / 17,272 ops / 37 distinct ops,
0 BRANCHIND, 143 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **38 (92.7%)** |
| UNTRIAGED-LIVENESS (named) | 3 |
| RECORD-ARTIFACT (FLAG_POLICY) | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf 1/1, small 11/12, medium 11/12, nonleaf 15/16; mean
pass coverage 65.5% (10 rows at 100%), op coverage 37/37 distinct ops; 31/41
run a seed to function end. Static-CRT `_strlen`/`_strchr` verified; the SAME
`_strncpy`/`_memset` pair D2Win and Fog saw budget-edge is budget-edge here
(third module wide). **The 3 non-pass rows** (budget-edge dead-flag class,
LIFTER.md §11, stream identical): `_strncpy 0x6f87d2a0` (medium; seeds 1/2,
OF/PF/SF/ZF then +CF), `_memset 0x6f87c810` (small; seed 0 a 37-insn window,
seed 3 a 24-insn window), `0x6f8771d0` (nonleaf; seed 0, CF/SF/ZF). Reruns
`d2gl1-run2/-run3` == run 1 on all 41 verdicts AND per-seed outcomes.
Doubled-budget probe (24 pairs, 8 seeds × prefix 40001): zero flags/lift-trap
— but ONE honest finding: `_strncpy` seed 1 exits its class, a **PF-image
divergence right after `0x6f87d2c6`** (insn 15, the POPCOUNT parity op) that
the pinned-20001 comparator classifies as elided-dead; pc/registers/memory
identical up to that point; probe deterministic ×2. `_memset` gains 2 UL
seeds (4/5).

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 25-family table (CANONICAL_CORPUS_REPORT.md, refresh-2) | 2678 | 2565 | 47 | 36 | 27 | 2 | 1 | 0 |
| d2client-widen2 + fog-w1 (landed post-canonical) | +160 | +142 | 0 | +16 | +1 | 0 | +1 | 0 |
| combined before | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| d2glide-w1 (this lane) | +41 | +38 | 0 | +3 | 0 | 0 | 0 | 0 |
| combined after | **2879** | 2745 | 47 | 55 | 28 | 2 | 2 | 0 |

The 2 DIVERGED stay the classified pair; canonical-refresh-3 was in flight
and is NOT folded. Reproduce in `build/glm2-d2glide-difftest/`: census
(project `d2glide114b-b44`) -> `select_d2glide.py` -> `scale.py prepare
--name d2glide` -> `run.py --funcs all --seeds 4 --jobs 3 --cache-dir ""
--prefix 20001` (runs 1-3) -> `scale.py report`; probe `--seeds 8 --prefix 40001`.
