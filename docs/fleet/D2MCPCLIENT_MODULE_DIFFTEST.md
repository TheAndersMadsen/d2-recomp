# D2MCPCLIENT_MODULE_DIFFTEST — D2MCPClient.dll as the difftest corpus's eighteenth PE

Lane glm2-d2mcpclient-difftest (wave-44 bench, NEW family): the module-agnostic differential
harness pointed at D2MCPClient.dll — the Battle.net game-client protocol helper module, the
eighteenth PE: **79 new rows** (`d2mcpclient-w1`); real PE reflinked under
`build/glm2-d2mcpclient-difftest/sandbox/` (sha256 `7d759347…` == priv, 49,212 B).

**1.14d provenance.** `priv/game/1.14d/` ships no D2MCPClient.dll (no MANIFEST row) and both
1.14d patch installers carry zero D2MCPClient patch.lst targets (tools/intake.py scan:
classic 1153 + LoD 215 lines, 0 bad) — a 1.14d install runs the base-install 1.14b PC-100x
bytes verified here (the carryover finding, now sixteen DLLs wide).

**Selection (frozen pre-run; the d2win-w1/fog-w1 recipe, no priors).** D2MCPClient.dll 1.14b:
image base 0x6fa50000, ordinal base 10000, 63 export slots, ordinals 10000-10062 — ALL
code-bearing, zero named exports (the D2Win shape), zero empty slots, zero aliases (63 unique
code VAs); zero census-missing ordinals, float-hinted rows, computed jumps, or over-400 bodies
— the ENTIRE export surface is eligible (38 census-leaf + 25 non-leaf). Census 180 functions /
18 thunks / 59 leaves (Ghidra project `d2mcpclient114b-b44`). Strata (79 unique bodies):
ord_leaf = ALL 38 census-leaf ordinals; ord_call = 15 of the 25 banded non-leaf ordinals
(pool 10 = the named widen2 pool); small 12; medium 6 (pool exhausted); nonleaf 8. Prepared:
79 / 15,407 ops / 36 distinct ops; zero BRANCHIND; 74 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **69 (87.3%)** |
| UNTRIAGED-LIVENESS (named) | 3 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 1 |
| DIVERGED (classified, named) | **6** |

Per stratum: ord_leaf **38/38**, ord_call 11/15, small 12/12, medium 5/6, nonleaf 3/8; mean
pass coverage 84.2% (46 rows at 100%), op coverage 36/36 distinct ops in VERIFIED rows, zero
unsupported ops, 64/79 run a seed to function end; reruns `d2m1-run2/-run3` == run 1 on all
79 verdicts AND per-seed outcomes. **Budget-edge rows** (LIFTER.md §11 dead-flag prefixes,
stream identical): `_strncpy 0x6fa55b00` (seeds 0/1/3), `_memset 0x6fa55df0` (seeds 0/3 —
the static-CRT class), `FUN_6fa54bd0` (seeds 0/1, seed 2 = the FLAG_POLICY record class);
**the one record-artifact row** `FUN_6fa51df0` (seed 0, a lifted flag record UNSAT for its
own operand images, FLAG_POLICY.md).

**The six DIVERGED rows are one named ORACLE-side artifact class (`EMU-REP-FLAG-LEAK`)**:
each first divergence is a `jb` at the MSVC inline block-copy tail `cmp edx,0xffff / rep
movsb / jb` (all six sites byte-identical: 81 FA / F3 A4 / 72) — the
harness's Unicorn oracle leaks a CF/AF-clearing write across a `rep movsb` iteration
(CF=1→0, AF=1→0; PF/SF/ZF preserved — pinned by replaying the saved oracle traces,
`replay_oracle_trace.py`), while Intel SDM Vol 2A defines REP MOVS as flag-preserving, so the
SDM-faithful lifted TU keeps the cmp's CF=1 (every tail count < 0xffff) and takes the branch:
`0x6fa51ef0` s1/3, `0x6fa52320` s0, `0x6fa525a0` s2, `0x6fa52670` s0-3, `0x6fa527f0` s1,
`0x6fa52b20` s0/1/2 (pinned in provenance.json and the suite); every downstream image
difference is that one branch flip's fallout. Doubled-budget probe (10 rows × 8
seeds, prefix 40001): every non-pass row keeps its run1 class.

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 27-family table | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| + seven landed post-refresh-3 families | +401 | +369 | 0 | +25 | +6 | +1 | 0 | 0 |
| combined before | 3239 | 3076 | 47 | 77 | 34 | 3 | 2 | 0 |
| d2mcpclient-w1 (this lane) | +79 | +69 | 0 | +3 | +1 | +6 (classified) | 0 | 0 |
| combined after | **3318** | 3145 | 47 | 80 | 35 | 9 | 2 | 0 |

Zero unexplained DIVERGED: the 9 corpus D rows are the historical classified pair (storm ord
492, d2common ord 10621) + fog-widen2's classified dead-flag row + this lane's six named
oracle-artifact rows (zero lifted-semantics divergence). Reproduce — census,
`select_d2mcpclient.py` -> filtered export, `scale.py prepare --name d2mcpclient`,
`run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001` (runs 1-3),
`scale.py report`, `replay_oracle_trace.py`, all under `build/glm2-d2mcpclient-difftest/`.
Limitations: isolated bodies under the harness stub policy; a first stratum of a
180-function module. Gates: `make poc test runtime`, `python3 tools/repo_guard.py tree` green.
