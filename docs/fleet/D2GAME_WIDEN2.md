# D2GAME_WIDEN2 — the D2Game.dll corpus past the first stratum

Lane glm2-d2game-widen2 (wave-44 bench #34): extends D2GAME_MODULE_DIFFTEST.md's
`d2game-w1` D2Game.dll stratum (57 rows) with **57 NEW rows**
(`d2game-widen2`), disjoint from every landed entry — same recipe,
frozen meta reused byte-identical, zero new tooling (sandbox reflink
`build/glm2-d2game-widen2/sandbox/D2Game.dll`, sha256 `a9f8f9c014a7…`
== priv; frozen census `870c9c2d…` + meta `33b48ed5…` from w1; seeds
0–3, jobs 3, no cache, `--prefix 20001`).

**Selection (frozen pre-run; 6 strata).** Gates as w1 verbatim
(non-thunk, no computed jump; code-bearing slots only), priors = ALL 57
w1 entries; plus a float-hinted band (the gameexe-widen2
`--float-count` pattern; w1 excluded all 16 float bodies). Strata (57):
`ord_rest` = ALL 24 remaining eligible ordinals (53 code-bearing, 49
census-eligible, 25 landed); `nonleaf_mid` = 12 banded non-leaves
201–400 (pool 108); `leaf_mid` = ALL 3 leaves 201–400 (pool exhausted);
`nonleaf_deep` = 12 banded non-leaves 401–800 (pool 34); float 3+3
banded ≤400 (pools 4/11). Prepared: 57 functions / 58,422 ops / 49
distinct ops; 52 resolved BRANCHIND records (the switch class w1
verified); the 4 `computed_jump` functions stay excluded.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **52 (91.2%)** |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 2 |
| UNTRIAGED-LIVENESS (budget-edge, named) | 2 |
| INCONCLUSIVE (HL-003, budget-edge) | 1 |
| DIVERGED / UNSUPPORTED-OPS / FAIL | **0** / 0 / 0 |

Per stratum: `ord_rest` 20/24, `nonleaf_mid` **12/12**, `leaf_mid` 2/3,
`nonleaf_deep` **12/12**, float **6/6** — the first float rows in the
module corpus. Coverage: 40.8% mean pass, 100% op-type (49/49 distinct
ops in VERIFIED rows); 37/57 run a seed to function end. Reruns
`d2w2-run2/-run3` == run 1 on verdicts AND per-seed outcomes.

**The five non-pass rows, named.** RECORD-ARTIFACT (FLAG_POLICY.md
class — UNSAT flag records for their own operand images, stream
identical both sides): `0x6fc695e0` (ord 10053; UNSAT `shr` record
after `0x6fc695fb` CF/PF/ZF, `xor` after `0x6fc695f3` OF) and
`0x6fc696d0` (ord 10054; UNSAT `xor` after `0x6fc696e2` OF, `shr`
after `0x6fc696ea` PF/ZF). UNTRIAGED-LIVENESS (budget-edge prefix
dead-flag class, LIFTER.md §11): `0x6fc69ef0` (ord 10017; seed 3,
CF/OF/PF/SF/ZF, three seeds complete) and `0x6fd252f0` (leaf_mid;
seeds 1+3 on a 17,147-insn emu-limited prefix, five seeds pass).
INCONCLUSIVE (HL-003): `0x6fc680b0` (ord 10003; unequal write/call log
lengths at the prefix boundary on every seed). The 8-seed /
`--prefix 40001` probe keeps all five verdicts (zero flips; 40
seed-pairs: 18 pass / 8 RA / 6 UL / 8 INC).

## Delta vs the combined corpus

| scope | rows | VERIFIED | UNTRI | RA | INC | DIV | U-OPS |
|---|---|---|---|---|---|---|---|
| combined corpus before (d2game-w1 roll-up) | 727 | 666 | 45 | 2 | 0 | 10 | 4 |
| d2game-widen2 (this lane) | +57 | +52 | +2 | +2 | +1 | +0 | +0 |
| combined roll-up after | **784** | 718 | 47 | 4 | 1 | 10 | 4 |

Reproduce: `build/glm2-d2game-widen2/` — sandbox reflink, sha-pinned
frozen census/meta, `select_d2game_widen2.py` -> frozen strata,
`scale.py prepare --name d2game`, `run.py --funcs all --seeds 4 --jobs
3 --cache-dir "" --prefix 20001` (runs 1-3), `--only-failed … --seeds 8
--prefix 40001` (probe), `scale.py report`. Internally consistent x3 on
lifter/runtime `a1eff3f044d9` (w1: `14898042087b`; pcodelift.py sha
identical `fc227259df26c768`). Limitations: isolated bodies under the
harness stub policy; the five non-pass rows are named bounded-prefix
evidence; 114 of ~2,848 census functions — not a whole-module claim
(1.14d provenance reuse proven in D2GAME_MODULE_DIFFTEST.md).
