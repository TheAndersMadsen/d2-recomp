# D2GAME_WIDEN3 — the D2Game.dll corpus past the ordinal frontier

Lane glm2-d2game-widen3 (wave-44): extends D2Game.dll's landed corpora
(`d2game-w1` + `d2game-widen2`, 57+57 rows) with **63 NEW rows**
(`d2game-widen3`), disjoint from every landed entry — priors chained
over BOTH all_entries files plus the five gated rows in the widen2
tree; frozen census `870c9c2d…` + meta `33b48ed5…`; sandbox reflink
sha256 `a9f8f9c014a7…` == priv; seeds 0–3, jobs 3, `--prefix 20001`.

**The ordinal frontier is closed.** Of D2Game.dll 1.14b's 53
code-bearing export ordinals, w1 landed 25 and widen2's `ord_rest` the
remaining 24 — **49/49 census-eligible ordinals are landed**; the 4
unlanded slots: ord 10015 `0x6fc69ce0`, 10041 `0x6fc6fe90`, 10047
`0x6fc657c0` (no census body) + ord 10035 `0x6fce5a00` (1-insn thunk).
The ordinal dimension is **exhausted** — census bodies only here.

**Selection (frozen pre-run; 7 strata, 63 rows).** Gates as w1/widen2
verbatim (non-thunk, no computed jump). Pools after chained exclusion
of all 119 priors: leaves ≤200 137, non-leaves ≤200 1,680, 201–400 96,
401–800 22, **801+ 5**, float 1+9. Strata: `leaf_small_rest`,
`nonleaf_small`, `nonleaf_mid_rest`, `nonleaf_deep_rest` = 12 each,
banded over the first four pools; ALL 5 non-leaves 801+
(`nonleaf_xdeep`, the deepest census band); ALL 10 remaining float
bodies (`float_rest` — **the 16-body float census is exhausted**).
Prepared: 63 fns / 75,668 ops / 47 distinct ops; 13 BRANCHIND, all
resolved.

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **59 (93.7%)** |
| UNTRIAGED-LIVENESS (§11 budget-edge, named) | 4 |
| RECORD-ARTIFACT / INCONCLUSIVE | 0 / 0 |
| DIVERGED / UNSUPPORTED-OPS / FAIL | **0** / 0 / 0 |

Per stratum: leaf_small_rest 10/12, nonleaf_small **12/12**,
nonleaf_mid_rest 11/12, nonleaf_deep_rest **12/12**, nonleaf_xdeep
**5/5** (every 801+-insn census body verified), float 9/10. Coverage:
38.3% mean pass, 100% op-type (47/47 ops in VERIFIED rows); 42/63 run
a seed to function end; rerun `d2w3-run2` == run 1 (verdicts AND
per-seed outcomes).

**The four non-pass rows, named.** All four are the budget-edge prefix
dead-flag class (LIFTER.md §11) — pc stream, registers, memory and
calls identical throughout the emu-limited prefix; only elided
dead-flag images differ: `0x6fcb4840` (seeds 0+2, CF/OF/PF/SF/ZF),
`0x6fd206c0` (`_strncpy`; seeds 0+1, full 20,001-insn prefix),
`0x6fd2884b` (float band; seeds 0+2), `0x6fcabb70` (seed 3 after
18,395 agreeing instructions) — OF/PF/SF/ZF-family images. Every row
keeps at least one fully clean seed — classified, not forced.

## Delta vs the combined corpus

| scope | rows | VERIFIED | UNTRI | RA | INC | DIV |
|---|---|---|---|---|---|---|
| combined canonical before (refresh-26) | 5,924 | 5,643 | 163 | 37 | 3 | 0 |
| d2game-widen3 (this lane) | +63 | +59 | +4 | +0 | +0 | +0 |
| combined roll-up after | **5,987** | 5,702 | 167 | 37 | 3 | 0 |

Reproduce: `build/glm2-d2game-widen3/` — `select_d2game_widen3.py`,
`scale.py prepare --name d2game`, `run.py --funcs all --seeds 4
--seed-base 0 --jobs 3 --cache-dir "" --prefix 20001` (runs 1–2),
`scale.py report`; p-code over persistent project `d2game114b-b44`;
x2 on lifter/runtime `6dd67a113643` (pcodelift `9fbe9f75…`).
Limitations: isolated bodies under the harness stub policy; the four
non-pass rows are named bounded-prefix evidence; 177 of ~2,848 census
functions, not a whole-module claim; remaining unlanded pools (leaves
≤200 125, non-leaves ≤200 1,668, 201–400 84, 401–800 10) feed the
next lane.
