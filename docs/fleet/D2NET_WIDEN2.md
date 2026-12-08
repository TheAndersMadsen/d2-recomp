# D2NET_WIDEN2 — D2Net.dll census closure (the twelfth family's second round)

Lane glm2-d2net-widen2 (wave-44 bench, glm2-d2net-difftest successor):
D2Net is small enough for exhaustive closure, so round 2 takes EVERY
census body w1 left unselected — same recipe, same frozen toolchain;
sandbox reflink `build/glm2-d2net-widen2/` (sha256 `b2bf278c4f13d457…`
== priv, 53,302 B, 1.14b PC-100x).

## Selection (frozen pre-run; zero new tooling)

w1 verified 100% of the export surface (ord_call 35/35) plus 28
census-stratum bodies — 63 rows; the untouched surface is entirely
non-ordinal. w2 selects ALL of it: `remaining = every non-thunk census
body not in the frozen w1 strata`, no eligibility filter (the 2
float-hinted bodies ride the default path; 275-insn max): `leaf_rest`
ALL 3 remaining leaves (w1 sampled 20 of 23) + `nonleaf_rest` ALL 70
remaining non-leaves (the mission's "75" is w1's nonleaf pool count =
its 8 samples + band-excluded bodies; the census walk reconciles the
exact remainder to 70; 37 thunks excluded by the frozen recipe as jmp
stubs — every module lane's convention). Census reused READ-ONLY
from `build/glm2-d2net-difftest/` (sha-asserted); fresh filtered export
from NEW persistent project `d2net114b-w2b` (no shared locks): 73 fns /
18,372 ops / 36 distinct ops / 34 BRANCHIND (32 resolved).

## Result

| category | rows |
|---|---|
| VERIFIED-IDENTICAL | **71 (97.3%)** |
| UNTRIAGED-LIVENESS (named) | 2 |
| RECORD-ARTIFACT | 0 |
| DIVERGED | 0 |
| UNSUPPORTED-OPS | 0 |

Per stratum: **nonleaf_rest 70/70 — the entire non-leaf remainder
verified**, leaf_rest 1/3. Op-type coverage 100% (36/36 distinct ops
in VERIFIED rows; module union with w1 = 38); mean pass coverage 67.2%
(24 rows at 100%; every passing row runs a seed to function end).
The 2 non-pass rows are the standard budget-edge dead-flag class
(LIFTER.md §11, no trace divergence) and they are the SAME BODY TWICE:
`0x6fc327c0` / `0x6fc34250`, the duplicated 664-byte CRT jump-table
dispatcher pair (identical streams, 82 differing bytes all in
displacement/jump-table fields); each body's completed seeds verify
identical. Probe (16 seed-pairs, `--seeds 8 --prefix 40001`): NO seed
exits the dead-flag class into any semantic class. Reruns run2/run3 ==
run1 on all 73 verdicts AND per-seed outcomes. Hard rows, all VERIFIED
4/4: both float-hinted bodies (zero actual FP p-code ops — the census
hint was conservative), the 2-UNRESOLVED-BRANCHIND row `0x6fc34008`,
both CALLOTHER (LOCK-spinlock) rows, the DLL entry point, and the
static-CRT `__exit`/`_malloc`/`__global_unwind2`/`__local_unwind2`
family; biggest verified row `0x6fc349e2` (809 B, 1,844 ops).

## Delta vs the canonical corpus

| scope | rows | VERIFIED | VD | UL | RA | DIV | INC | U-OPS |
|---|---|---|---|---|---|---|---|---|
| canonical (40 families) | 3760 | 3564 | 48 | 93 | 38 | 11 | 2 | 4 |
| d2net-w2 (this lane) | +73 | +71 | 0 | +2 | 0 | 0 | 0 | 0 |
| combined after | **3833** | 3635 | 48 | 95 | 38 | 11 | 2 | 4 |

D2Net module corpus 63 → **136 rows — 136/136 non-thunk census bodies:
the module census is CLOSED** (d2sound-widen2 precedent; w2 disjoint
from w1, asserted by the suite); family count 40 → 41 pending the
canonical-refresh fold-in (owner-style edit, not this lane's).
Reproduce: `build/glm2-d2net-widen2/` — `select_d2net_w2.py`,
`d2n2_pcode.json` (project `d2net114b-w2b`), `scale.py prepare --name
d2net`, `run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix
20001` (runs 1-3), `d2n2-probe-seeds8`, `scale.py report`; isolated
bodies under the harness stub policy. Gates: suite (16) + harness (23)
+ `make poc test runtime` + `repo_guard`.
