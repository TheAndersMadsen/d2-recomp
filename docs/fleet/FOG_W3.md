# FOG_W3 — Fog.dll family closure

Lane glm2-fog-w3 (wave-44; same-recipe succession to
[FOG_MODULE_DIFFTEST.md](FOG_MODULE_DIFFTEST.md) `fog-w1` 96 rows +
[FOG_WIDEN2.md](FOG_WIDEN2.md) `fog-widen2` 54 rows): the three pools
widen2's NEXT named, exhausted — **109 new rows** (`fog-w3`), Fog
module corpus 150 → **259**, family CLOSED: every unique code ordinal
VA carries a differential row except a named 5-VA residue. Sandbox
reflink (sha256 `896f09a25a4f…` == priv); frozen w1 census REUSED.

**Selection (frozen pre-run; w1 filters, chained excludes).** The
brief's "103 non-leaf ordinal rows" is pre-widen2 arithmetic; the
exact frozen-census walk gives **102** — `0x6ff6f670` was already
taken by widen2's nonleaf2 census-body pick. Strata: `ord_call3` =
ALL 102 remaining non-leaf ordinal rows (exhausted, not banded);
`float4` = ALL 4 float-hinted ordinal rows (10019/10083/10084/10198);
`missing3` = ords 10134/10207/10214 — export VAs with no census
function (the storm ord-561 class), re-created in project fog114b-b44
via tools/ghidra/seed_functions.py BEFORE export (created 3, failed
0); plus `ord_over400` = ord 10190 (564 insns, the w1-named bound
body), a named budget raise (d2common-widen3 recipe). **Gate (pre-run; widen3 recipe):** the re-created ord 10207
(`0x6ff698f0`, 2,024 insns) exports 4 BRANCHIND with **2 UNRESOLVED**
0-target jumptable records (pc `0x6ff6a00f`/`0x6ff6a236`) — a lifter
trap class — gated out, named; 110 frozen → 109 run (residue: 4
census-thunk ordinal aliases, by-design exclusion, + this skip).
Prepared 109 fns / 15,733 ops / 44 distinct ops; fp80 wrapper lifter (float fns
`x87=fp80-standalone`, others binary64).

## Result (runs 1-3, seeds 0-3, jobs 3, `--prefix 20001`)

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **107 (98.2%)** |
| UNTRIAGED-LIVENESS (named) | 1 |
| RECORD-ARTIFACT (FLAG_POLICY, named) | 1 |
| DIVERGED / INCONCLUSIVE / UNSUPPORTED-OPS | 0 / 0 / 0 |

Per stratum: ord_call3 101/102, float4 3/4, missing3 **2/2** (the
re-created bodies verify), ord_over400 1/1 (26.1% coverage — honest).
Mean pass coverage 80.7% (53 rows at 100%); 100/109 run a seed to function end;
op coverage 42/44 in VERIFIED rows (FLOAT_DIV/FLOAT_SUB
live solely in the RA row, whose passing seeds run them
byte-identically). Reruns `fog3-run2/-run3` == run 1 on all 109
verdicts AND per-seed outcomes. **The 2 non-pass rows, all named.**
RA `0x6ff61b40` (ord 10198, float4): seed 0's lifted `and` record @
`0x6ff61b43` UNSAT for its own CF/OF/PF images (FLAG_POLICY.md);
seeds 1-3 pass byte-identical incl. all 71 float ops under exact
fp80 — **zero float-arithmetic divergence** (three modules wide). UL
`0x6ff6fc80` (ord 10206): seed 0 = the same record class (`xor` @
`0x6ff6fc91`), seed 3 = budget-edge dead-flag prefix (LIFTER.md §11).
Probe (2 × 8 seeds × 40001 = 16 pairs): zero fail/flags/lift-trap
seeds; `0x6ff61b40` 5 pass / 3 UL; `0x6ff6fc80` 5 pass / 2 RA / 1 UL.

## Delta vs the combined corpus

| scope | rows | V | VD | UL | RA | D | INC | UO |
|---|---|---|---|---|---|---|---|---|
| canonical refresh-3 (27 families / 11 PEs) | 2838 | 2707 | 47 | 52 | 28 | 2 | 2 | 0 |
| twelve landed post-refresh-3 families | +813 | +750 | 0 | +42 | +9 | +8 (all classified) | 0 | +4 |
| combined before | 3651 | 3457 | 47 | 94 | 37 | 10 | 2 | 4 |
| fog-w3 (this lane) | +109 | +107 | 0 | +1 | +1 | 0 | 0 | 0 |
| combined after | **3760** | 3564 | 47 | 95 | 38 | 10 | 2 | 4 |

The twelve (813): d2sound-w1 86, d2gfx-w1 71, d2glide-w1 41, d2ddraw-w1 54, bnclient-w1 54,
fog-widen2 54, d2direct3d-w1 41, d2launch-w1 41, d2multi-w1 41, d2mcpclient-w1 79, d2lang-w1 79,
d2sound-widen2 172; +8 D named-mechanism; +4 UO = d2sound-widen2's documented fp80 gap;
zero new semantic divergence.
Reproduce: `build/glm2-fog-w3/` — `select_fog_w3.py` → seed_run
(fog114b-b44) → filtered `export_pcode.py` → gate → `scale.py prepare --name fog`
→ `run.py --lifter pcodelift_fp80.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001`
(runs 1-3) → probe → report; shared tools byte-unchanged.