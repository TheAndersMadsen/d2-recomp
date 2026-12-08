# D2GAME_WIDEN4 — the D2Game corpus goes in-world-weighted

Lane glm2-d2game-widen4 (wave-44): extends D2Game.dll's landed corpora
(`d2game-w1` + `d2game-widen2` + `d2game-widen3`, 177 rows) with
**60 NEW rows** (`d2game-widen4`), disjoint from EVERY landed entry —
priors chained over ALL THREE all_entries files plus the five gated
rows in the widen2 tree; frozen census `870c9c2d…` + meta `33b48ed5…`;
sandbox reflink sha256 `a9f8f9c014a7…` == priv; seeds 0–3, jobs 3,
`--prefix 20001`.

**Selection (frozen pre-run; 4 strata, 60 rows, non-leaf-majority).**
The ordinal dimension is exhausted (49/49, closed by widen3) and the
16-body float census is exhausted (widen2 6 + widen3 10) — census
bodies only, and this lane weights the slice toward NON-LEAF pools:
the boot now reaches world entry and executes D2Game code in-world,
and the in-world execution path runs non-leaf code. Pools after
chained exclusion of all 181 landed entries (leaves ≤200 125,
non-leaves ≤200 1,668, 201–400 84, 401–800 10): `nonleaf_small` 24
banded ≤200 (the deepest in-world-value band, weighted heaviest),
`nonleaf_mid` 14 banded 201–400, `nonleaf_deep_all` ALL 10 remaining
401–800 (**the band closes EXHAUSTED by this lane**), `leaf_small` 12
banded ≤200 controls. 48/60 rows are non-leaf. Prepared: 60 fns /
51,870 ops / 39 distinct ops; 10 BRANCHIND, all resolved. Gates as
w1/widen2/widen3 verbatim (non-thunk, no computed jump, no float hint).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **58 (96.7%)** |
| UNTRIAGED-LIVENESS (§11 budget-edge, named) | 2 |
| RECORD-ARTIFACT / INCONCLUSIVE | 0 / 0 |
| DIVERGED / UNSUPPORTED-OPS / FAIL | **0** / 0 / 0 |

Per stratum: leaf_small **12/12**, nonleaf_small 23/24, nonleaf_mid
13/14, nonleaf_deep_all **10/10** (every remaining 401–800 census body
verified — the band is closed). Coverage: 35.4% mean pass, 100%
op-type (39/39 ops in VERIFIED rows); 48/60 run a seed to function
end; 237/240 seed outcomes clean; rerun `d2w4-run2` == run 1 (verdicts
AND per-seed outcomes).

**The two non-pass rows, named.** Both are the budget-edge prefix
dead-flag class (LIFTER.md §11) — pc stream, registers, memory and
calls identical throughout the emu-limited prefix; only elided
dead-flag images (CF/OF/PF/SF/ZF) differ, each constant until
re-convergence: `0x6fce0170` (nonleaf_mid, 322 insns; seed 2 after
18,184 agreeing instructions, 3 clean seeds kept) and `0x6fc7a440`
(nonleaf_small, 189 insns; seeds 0+3 after 19,998, 2 clean seeds
kept). Both are NON-LEAF bodies — the class the in-world path
executes. Every row keeps fully clean seeds — classified, not forced.

## Delta vs the canonical corpus

| scope | rows | VERIFIED | VD | OR | UL | RA | INC | DIV |
|---|---|---|---|---|---|---|---|---|
| canonical before (refresh-37) | 6,099 | 5,813 | 70 | 8 | 174 | 31 | 3 | 0 |
| d2game-widen4 (this lane) | +60 | +58 | +0 | +0 | +2 | +0 | +0 | +0 |
| canonical roll-up after | **6,159** | 5,871 | 70 | 8 | 176 | 31 | 3 | 0 |

D2Game module corpus: 177 → **237 rows** (224 V-ID), of ~2,848 census
functions. Remaining unlanded pools (leaves ≤200 113, non-leaves ≤200
1,644, 201–400 70) feed the next lane — or better, aim it at the
call-sites the in-world boot exercises (post-create gameplay seams).
Reproduce: `build/glm2-d2game-widen4/` — `select_d2game_widen4.py`,
`scale.py prepare --name d2game`, `run.py --funcs all --seeds 4
--seed-base 0 --jobs 3 --cache-dir "" --prefix 20001` (runs 1–2);
p-code over persistent project `d2game114b-b44`; x2 on lifter/runtime
`6dd67a113643` (pcodelift `9fbe9f75…`). Limitations: isolated bodies
under the harness stub policy; the two non-pass rows are named
bounded-prefix evidence; 237 of ~2,848 census functions, not
whole-module.