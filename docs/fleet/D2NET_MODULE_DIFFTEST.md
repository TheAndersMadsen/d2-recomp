# D2NET_MODULE_DIFFTEST — D2Net.dll as the difftest corpus's eleventh module

Lane glm2-d2net-difftest (wave-44 bench #58): the module-agnostic
differential harness pointed at D2Net.dll — the network/protocol module
(packet helpers, connection structs) — beyond Game.exe, DSETUP, Storm,
D2Game, D2Common, D2Win, D2Client and D2CMP: **63 new rows**
(`d2net-w1`); real PE reflinked under `build/glm2-d2net-difftest/
sandbox/` (sha256 `b2bf278c4f13d457…` == priv, 53,302 B) — the
corpus's **9th PE**.
**1.14d provenance.** `priv/game/1.14d/` ships no D2Net.dll (no
MANIFEST row) and both 1.14d patch installers carry zero D2Net
patch.lst targets (tools/intake.py scan: classic 1153 + LoD 215 lines,
0 bad) — a 1.14d install runs the base-install 1.14b PC-100x bytes
verified here (the base-install carryover finding, seven DLLs wide).
**Selection (frozen pre-run; d2win-w1 recipe + one documented
adaptation).** D2Net.dll 1.14b: image base 0x6fc30000, ordinal base
10000, 37 slots — 36 code-bearing, ONE empty (ord 10009), zero named;
36 unique code VAs (zero aliases); zero census-missing, 1 thunk ordinal
(10024), zero computed-jump/float/over-400 ordinals. Census 173 fns /
37 thunks / 23 leaves. D2Net exports **zero census-leaf bodies** —
every exported function calls — so `ord_leaf` stays empty and `ord_call`
takes the FULL eligible non-leaf pool (**35**, vs the recipe's ≤15
band): the w1 selection IS the module's entire export surface. Census
strata: small 12, medium 8 (pool-limited), nonleaf 8. Prepared:
63 / 13,653 ops / 37 distinct ops; 2 BRANCHIND (1 resolved); 105 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **60 (95.2%)** |
| UNTRIAGED-LIVENESS (named) | 3 |
| RECORD-ARTIFACT | **0** |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: **ord_call 35/35 — the entire export surface verified**,
nonleaf 8/8, small 10/12, medium 7/8; mean pass coverage 76.3% (31 rows
at 100%), op coverage 37/37 distinct ops, 57/63 run a seed to function
end. Biggest verified row `0x6fc31b80` (ord 10030, 1,135 ops, switch
resolved); ord 10001's Ghidra-unresolved indirect branch verified 4/4.
**The state-heavy reputation did NOT materialize.** Zero fail / flags /
lift-trap / record-artifact in run 1 — the first module family with
ZERO record-artifact rows; connection-struct reads are deterministic
lazy pages under the stub policy. The 3 non-pass rows are the standard
budget-edge dead-flag class (LIFTER.md §11, no trace divergence):
`0x6fc34940` (small, seeds 1-3, 2,562-insn prefix), `_strncpy
0x6fc35870` (medium, seeds 1-2 — the static-CRT row now hitting 4
modules), `_memset 0x6fc35b60` (small, seeds 1-2, 24-insn prefix).
Probe (24 seed-pairs, `--seeds 8 --prefix 40001`): no seed exits its
class; one drifts UL→RA (s4, UNSAT `cmp` record at `0x6fc34941` —
adjacent bucket, placement not semantics). Reruns run2/run3 == run1 on
all verdicts AND per-seed outcomes.

## Delta vs the canonical combined corpus

| scope | rows | VERIFIED | VD | UL | RA | DIV | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (21 families) | 2349 | 2257 | 47 | 20 | 22 | 2 | 1 | 0 |
| d2cmp-w1 (landed post-canonical) | +67 | +57 | 0 | +6 | +4 | 0 | 0 | 0 |
| combined before | 2416 | 2314 | 47 | 26 | 26 | 2 | 1 | 0 |
| d2net-w1 (this lane) | +63 | +60 | 0 | +3 | 0 | 0 | 0 | 0 |
| combined after | **2479** | 2374 | 47 | 29 | 26 | 2 | 1 | 0 |

Reproduce: `build/glm2-d2net-difftest/` — census (project
`d2net114b-b44`), `select_d2net.py`, `scale.py prepare --name d2net`,
`run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`
(runs 1-3), `probe-seeds8`, `scale.py report`. Isolated bodies under
the harness stub policy; 63 of 173 functions, but 100% of the export
surface. Gates: suite (20) + `make poc test runtime` + `repo_guard`.
