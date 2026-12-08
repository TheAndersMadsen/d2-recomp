# FOG_MODULE_DIFFTEST — Fog.dll as the difftest corpus's thirteenth module

Lane glm2-fog-difftest (wave-44 bench #62 r2): the module-agnostic differential
harness pointed at Fog.dll — Blizzard's utility layer (file/registry/
mpq-adjacent helpers), the roster's thirteenth module family and the
corpus's 11th distinct PE — **96 new rows** (`fog-w1`), a first Fog stratum;
sandbox PE reflinked (sha256 `896f09a25a4fdcc3…` == priv, 176,180 B) under
`build/glm2-fog-difftest/`.
**1.14d provenance:** `priv/game/1.14d/` ships no Fog.dll (no MANIFEST row)
and both 1.14d patch installers carry zero Fog patch.lst targets
(tools/intake.py scan: classic 1153 + LoD 215 lines, 0 bad) — a 1.14d install
runs the base-install 1.14b PC-100x bytes verified here (carryover finding).

**Selection (frozen pre-run; d2win-w1 recipe + the d2cmp/d2net no-float
extension of the ordinal strata).** Fog.dll 1.14b: image base 0x6ff60000,
ordinal base 10000, 237 export slots, zero empty — 228 code-bearing (ords
10000-10227 contiguous) plus **9 named DATA exports** (ords 10228-10236,
.rdata globals; zero named CODE exports — the first family whose only names
are data); 211 unique code VAs (17 surplus rows are intra-table aliases); 3
census-missing ordinals (10134/10207/10214, the storm ord-561 class); 4
float-hinted ordinal rows excluded; zero computed jumps; 1 over the 400-insn
bound. Census 599 fns / 36 thunks / 125 leaves. Strata (96 unique bodies):
ord_leaf ALL 51 unique census-leaf ordinal VAs (68 leaf rows, aliases
re-pick); ord_call 15 banded non-leaf; small/medium/nonleaf 12+12+8; prepared
96 / 35,884 ops / 40 distinct ops, 3 BRANCHIND resolved.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **83 (86.5%)** |
| UNTRIAGED-LIVENESS (named) | 11 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 1 |
| INCONCLUSIVE (HL-003, named) | 1 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf 41/49, ord_call 13/15, small 11/12, medium 11/12,
nonleaf 7/8; mean pass coverage 71.3% (36 rows at 100%), op-type coverage
40/40 distinct ops, 69/96 run a seed to function end. Static-CRT
`__alldiv`/`__allrem`/`__aulldiv`/`__aullrem`/`_strrchr`/`_strlen`/`_strchr`
verified; the SAME `_strncpy`/`_memset` pair D2Win saw budget-edge is
budget-edge here. **The 13 non-pass rows.** RECORD-ARTIFACT `0x6ff62b60`
(ord 10149): seed 3's lifted `sub` record after the function's own entry is
UNSAT for its own operand images (CF/OF/PF), stream identical — the
FLAG_POLICY.md class; seeds 0-2 pass. INCONCLUSIVE `0x6ff6d130` (ord 10052):
all 4 seeds the deterministic HL-003 oracle `fault-esp @ 0x6ff6d629`. The 11
UNTRIAGED-LIVENESS rows are the budget-edge dead-flag class (LIFTER.md §11),
1-3 seeds each. Doubled-budget probe (104 seed pairs, 8 seeds x prefix 40001):
zero fail/flags/lift-trap; `0x6ff71880` (ord 10189) flips to the record class
— 7/8 UNSAT `sub` records at its OWN entry (the d2common `0x6fdc8ed0` shape).
Reruns `fog1-run2/-run3` == run 1 on all 96 verdicts AND per-seed outcomes.

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 21-family table (CANONICAL_CORPUS_REPORT.md) | 2349 | 2257 | 47 | 20 | 22 | 2 | 1 | 0 |
| d2cmp-w1 + d2net-w1 + d2gdi-w1 (landed post-canonical) | +172 | +156 | 0 | +12 | +4 | 0 | 0 | 0 |
| combined before | 2521 | 2413 | 47 | 32 | 26 | 2 | 1 | 0 |
| fog-w1 (this lane) | +96 | +83 | 0 | +11 | +1 | 0 | +1 | 0 |
| combined after | **2617** | 2496 | 47 | 43 | 27 | 2 | 2 | 0 |

The two DIVERGED stay the classified pair (storm ord 492, d2common ord 10621
— stale lifted flag-record emit class); d2common-w3 was in flight and is NOT
folded. Reproduce: `build/glm2-fog-difftest/` — census (project `fog114b-b44`),
`select_fog.py` -> filtered export, `scale.py prepare --name fog`, `run.py
--funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1-3),
`scale.py report`; isolated stub-policy bodies, first Fog stratum; gates
`make poc test runtime` exit 0, `repo_guard tree` clean.
