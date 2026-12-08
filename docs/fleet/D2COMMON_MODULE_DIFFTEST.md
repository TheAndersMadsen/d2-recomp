# D2COMMON_MODULE_DIFFTEST — D2Common.dll as the difftest corpus's fifth module

Lane glm2-d2common-difftest (wave-44 bench #38): the module-agnostic
differential harness pointed at D2Common.dll — the shared game-logic
library — beyond Game.exe (530), DSETUP.dll (40), Storm.dll (179) and
D2Game.dll (114): **280 new rows** (`d2common-w1`), a first D2Common
stratum; real PE reflinked under `build/glm2-d2common-difftest/sandbox/`
(sha256 `646f0dc49a50…` == priv).

**1.14d provenance.** `priv/game/1.14d/` ships no D2Common.dll (no
MANIFEST row) and both 1.14d patch installers carry zero D2Common
patch.lst targets (tools/intake.py scan: 1153 + 215 lines, 0 bad) — a
1.14d install runs the base-install 1.14b PC-100x bytes verified here.

**Selection (frozen pre-run; the d2game-w1 recipe, no priors).**
D2Common.dll 1.14b: image base 0x6fd60000, ordinal base 10000, 1246
export slots — **ALL code-bearing, zero named exports, zero empty
slots**; 1230 unique code VAs (12 aliased under 16 surplus ordinal
rows); 16 ordinal VAs lack a Ghidra function entry. Census 2,069
functions / 57 thunks / 380 leaves. Strata (280 unique bodies):
ord_leaf = ALL 245 census-leaf ordinal rows (233 unique — 12 re-pick 9
aliased VAs); ord_call = 15 banded non-leaf ordinals; small/medium/
nonleaf = 12+12 leaves ≤48/≤200 + 8 non-leaves ≤200 (no float, no
computed jump). Prepared: 280 / 45,264 ops / 39 distinct ops; 8
BRANCHIND resolved; 131 imports validated.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **273 (97.5%)** |
| UNTRIAGED-LIVENESS (named) | 4 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 2 |
| DIVERGED — explained | 1 |
| UNSUPPORTED-OPS | 0 |

Per stratum: ord_leaf **233/233**, small **12/12**, nonleaf **8/8**,
ord_call 11/15, medium 9/12; mean pass coverage 82.8%, op-type coverage
39/39 distinct ops, 239/280 run a seed to function end. UNTRIAGED
(budget-edge dead-flag, 1 seed each): `0x6fda26b0` ord 10302, `_strncpy
0x6fdd63a0`, `0x6fd9f2c0`, `0x6fd79c10` ord 10011. RECORD-ARTIFACT
(FLAG_POLICY.md class): `0x6fdc8ed0` UNSAT `sub` record after its own
entry; `0x6fd6a210` ord 11089, UNSAT `add` after `0x6fd6a21c`.

**The one DIVERGED row, explained.** `0x6fd75d10` (ord 10621): seed 1
differs ONLY in the CF image after the `test` @ `0x6fd75d3d` (trace
47/47 equal, zero pc/GPR/write/call differences; the suspect op is the
test's own dead `CF = COPY #0x0`, elided per LIFTER.md §11 — the stale
image descends from the `shl` records at `0x6fd75d35`). 48-seed
reduction: **29 pass, 13 policy-proven UNSAT records at the SAME `shl`
producer, 2 flag-image fails at the adjacent `test`, 4 HL-003
inconclusive** — the storm ord-492 stale lifted flag-record class: a
flag-record emit defect, not a function-semantics divergence. Reruns
`d2c1-run2/-run3` == run 1; the doubled-budget probe exits no class.

## Delta vs the all-track roll-up

| scope | rows | VERIFIED | UNTRI | RA | INC | DIV | U-OPS |
|---|---|---|---|---|---|---|---|
| roll-up (game 530 + dsetup 40 + storm 179 + d2game 114) | 863 | 792 | 51 | 5 | 1 | 10 (classified) | 4 |
| d2common-w1 (this lane) | +280 | +273 | +4 | +2 | 0 | +1 (explained) | 0 |
| roll-up after | **1143** | 1065 | 55 | 7 | 1 | 11 | 4 |

Reproduce: `build/glm2-d2common-difftest/` — census (project
`d2common114b-b44`), `select_d2common.py` -> filtered export,
`scale.py prepare --name d2common`, `run.py --funcs all --seeds 4 --jobs
3 --cache-dir "" --prefix 20001` (runs 1-3), `scale.py report`.
Limitations: isolated bodies under the harness stub policy; a first
stratum of a 2,069-function module; ordinal names NOT from the binary.
`make poc test runtime`, `python3 tools/repo_guard.py tree` green.
