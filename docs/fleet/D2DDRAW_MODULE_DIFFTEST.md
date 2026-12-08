# D2DDRAW_MODULE_DIFFTEST — D2DDraw.dll as the difftest corpus's fourteenth module

Lane glm2-d2ddraw-difftest (wave-44 bench): the module-agnostic differential
harness pointed at D2DDraw.dll — the DirectDraw wrapper module (surface
management, blit, display-mode helpers), the corpus's 12th distinct PE
(after Game.exe, DSETUP, Storm, D2Game, D2Common, D2Win, D2Client, D2CMP,
D2Gdi, D2Net, Fog): **54 new rows** (`d2ddraw-w1`); real PE reflinked under
`build/glm2-d2ddraw-difftest/sandbox/` (sha256 `718754ff75cd81f5…` == priv, 81,976 B).

**1.14d provenance.** `priv/game/1.14d/` ships no D2DDraw.dll (no MANIFEST
row) and both 1.14d patch installers carry zero D2DDraw patch.lst targets
(tools/intake.py scan: classic 1153 + LoD 215 lines, 0 bad) — a 1.14d
install runs the base-install 1.14b PC-100x bytes verified here (the
carryover finding, now twelve DLLs wide with Fog).

**Selection (frozen pre-run; the d2win/fog recipe with ONE structural
collapse).** D2DDraw.dll 1.14b: image base 0x6f8e0000, ordinal base 10000,
exactly **ONE export slot** — ordinal 10000 → VA `0x6f8e1000`, a 2-insn
census leaf, zero named exports (the classic `GetProcAddress(module,
10000)` video-driver dispatch surface; the PE entry point `0x6f8e5249` is
a SEPARATE 73-insn body). The proven ordinal strata therefore reduce to
the complete eligible export surface (1 row); census 193 functions / 27
thunks / 42 leaves; 14 float-hinted bodies excluded everywhere (the
d2cmp/d2net no-float rule), zero computed jumps, 2 census bodies over the
400-insn bound. Strata (54 unique bodies): ordinal = 1; leaf = ALL 38
remaining census leaves ≤400 insns; nonleaf = 15 banded (picks the PE
entry point). Prepared: 54 / 27,415 ops / 39 distinct ops; 34 BRANCHIND
(34 resolved); 114 imports.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **49 (90.7%)** |
| UNTRIAGED-LIVENESS (named) | 5 |
| RECORD-ARTIFACT | 0 |
| INCONCLUSIVE | 0 |
| DIVERGED | **0** |
| UNSUPPORTED-OPS | 0 |

Per stratum: ordinal **1/1** (the export surface), leaf 34/38, nonleaf
14/15; mean pass coverage 66.0%, op-type coverage 39/39 distinct ops,
43/54 run a seed to function end; the PE entry/dispatch body `0x6f8e5249`
verifies; reruns `ddw1-run2/-run3` == run 1 on all 54 verdicts AND
per-seed outcomes. **The five non-pass rows** are ALL the budget-edge
dead-flag class (LIFTER.md §11, 1-2 seeds each): leaves `0x6f8e3a40`,
`0x6f8e8ac0`, `0x6f8e98b0`, `0x6f8e9970`, plus nonleaf `0x6f8ea95a`;
`0x6f8e98b0` seed 1 also carries a lifted flag record after the `cmp` @
`0x6f8e98b1` UNSAT for its own operand images (FLAG_POLICY.md class, seed
level). Doubled probe (40 seed pairs, 8 seeds x prefix 40001): zero
fail/flags/lift-trap anywhere; record seeds keep naming the SAME
per-row producers (`sub` @ `0x6f8e3a42`, `cmp` @ `0x6f8e98b1`); one
`0x6f8ea95a` seed hits the prefix-boundary inconclusive (log truncation,
not divergence). Zero DIVERGED, zero row-level record-artifacts.

## Delta vs the canonical combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical 25-family table (CANONICAL_CORPUS_REPORT.md) | 2678 | 2565 | 47 | 36 | 27 | 2 | 1 | 0 |
| fog-w1 (landed post-canonical) | +96 | +83 | 0 | +11 | +1 | 0 | +1 | 0 |
| combined before | 2774 | 2648 | 47 | 47 | 28 | 2 | 2 | 0 |
| d2ddraw-w1 (this lane) | +54 | +49 | 0 | +5 | 0 | 0 | 0 | 0 |
| combined after | **2828** | 2697 | 47 | 52 | 28 | 2 | 2 | 0 |

The two DIVERGED stay the classified pair (storm ord 492, d2common ord
10621). Reproduce: `build/glm2-d2ddraw-difftest/` — census (project
`d2ddraw114b-b44`), `select_d2ddraw.py` -> filtered export, `scale.py prepare --name d2ddraw`,
`run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`
(runs 1-3), `scale.py report`; isolated stub-policy bodies; gates green (`make poc test runtime`, repo_guard).
