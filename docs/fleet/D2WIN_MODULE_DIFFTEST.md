# D2WIN_MODULE_DIFFTEST — D2Win.dll as the difftest corpus's seventh module

Lane glm2-d2win-difftest (wave-44 bench #48): the module-agnostic
differential harness pointed at D2Win.dll — the windowing/UI-control
module (panel/button/ListBox helpers) — beyond Game.exe (530), DSETUP.dll
(40), Storm.dll (179), D2Game.dll (114) and D2Common.dll (280): **70 new
rows** (`d2win-w1`), a first D2Win stratum; real PE reflinked under
`build/glm2-d2win-difftest/sandbox/` (sha256 `5db1c83b1f57dbfc…` ==
priv).

**1.14d provenance.** `priv/game/1.14d/` ships no D2Win.dll (no MANIFEST
row) and both 1.14d patch installers carry zero D2Win patch.lst targets
(tools/intake.py scan: classic 1153 + LoD 215 lines, 0 bad) — a 1.14d
install runs the base-install 1.14b PC-100x bytes verified here (the
base-install carryover finding, now four DLLs wide).

**Selection (frozen pre-run; the d2common-w1 recipe, no priors).**
D2Win.dll 1.14b: image base 0x6f900000, ordinal base 10000, 206 export
slots — ALL code-bearing, zero named exports, zero empty slots; 202
unique code VAs (4 surplus rows are intra-table aliases); ordinals
10056/10059 point at VAs lacking a Ghidra function entry (the storm
ord-561 / d2common 16-row class); 1 thunk ordinal, 2 over the 400-insn
bound, zero computed jumps. Census 546 functions / 87 thunks / 74
leaves. Strata (70 unique bodies): ord_leaf = ALL 23 census-leaf
ordinals; ord_call = 15 banded non-leaf ordinals; small/medium/nonleaf
= 12+12 leaves ≤48/≤200 + 8 non-leaves ≤200. Prepared: 70 / 23,831 ops
/ 39 distinct ops; 7 BRANCHIND resolved; 203 imports. ## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **66 (94.3%)** |
| UNTRIAGED-LIVENESS (named) | 3 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 1 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **23/23**, nonleaf **8/8**, small 11/12, medium
11/12, ord_call 13/15; mean pass coverage 66.9%, op-type coverage
39/39 distinct ops, 49/70 run a seed to function end. Reruns
`d2u1-run2/-run3` == run 1 on all 70 verdicts AND per-seed outcomes.
**The four non-pass rows.** RECORD-ARTIFACT `0x6f90c380` (ord 10124):
seeds 0/1 carry a lifted flag record after the `add` @ `0x6f90c3b5`
UNSAT for its own operand images (PF/SF claims), stream identical —
the FLAG_POLICY.md class; seeds 2/3 pass. UNTRIAGED-LIVENESS
(budget-edge dead-flag images, LIFTER.md §11): `_strncpy 0x6f914570`
(seed 0, PF/SF/ZF prefix), `0x6f90f5d0` (ord 10168; seeds 0/2 — its
seeds 1/3 are the deterministic HL-003 oracle `fault-esp @ 0x6f90f760`,
named for the record), `_memset 0x6f9172d0` (seeds 0-2, a 24-insn
prefix). Probe (32 seed-pairs, `--seeds 8 --prefix 40001`): no seed
exits its class; every probe record-artifact names the SAME `add`
producer. Zero DIVERGED anywhere. Cross-module note: the two UNTRIAGED
rows are exactly D2Win's MSVCRT `_strncpy`/`_memset` — the static-CRT
body class whose `_strncpy` d2common-w1 also saw budget-edge.

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 17-family table (CANONICAL_CORPUS_REPORT.md) | 958 | 892 | 22 | 31 | 11 | 1 | 1 | 0 |
| d2common-w1 (landed post-canonical) | +280 | +273 | 0 | +4 | +2 | +1 (explained) | 0 | 0 |
| combined before | 1238 | 1165 | 22 | 35 | 13 | 2 (classified) | 1 | 0 |
| d2win-w1 (this lane) | +70 | +66 | 0 | +3 | +1 | 0 | 0 | 0 |
| combined after | **1308** | 1231 | 22 | 38 | 14 | 2 | 1 | 0 |
Reproduce: `build/glm2-d2win-difftest/` — census (project
`d2win114b-b44`), `select_d2win.py` -> filtered export, `scale.py
prepare --name d2win`, `run.py --funcs all --seeds 4 --jobs 3
--cache-dir "" --prefix 20001` (runs 1-3), `scale.py report`.
Limitations: isolated bodies under the harness stub policy; a first
stratum of a 546-function module. Gates: `make poc test runtime`,
`python3 tools/repo_guard.py tree` green.
