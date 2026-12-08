# D2COMMON_WIDEN2 — the wide non-leaf ordinal band + the float stratum

Lane glm2-d2common-widen2 (wave-44 bench #43), successor to
[D2COMMON_MODULE_DIFFTEST.md](D2COMMON_MODULE_DIFFTEST.md) (`d2common-w1`,
280 rows): **977 new rows** (`d2common-w2`) — the entire remaining
non-leaf ordinal surface ≤400 insns plus ALL float-hinted census bodies,
same sandbox reflink (sha256 `646f0dc49a50…` == priv). Selection FROZEN
pre-run on w1's frozen census, no new tooling: `ord_nonleaf` = ALL 957
unique code-bearing non-leaf ordinals ≤400 insns, no computed jump, no
float hint — the w1 ord_call pool (979) minus its 15 banded picks;
exhausted, not banded (961 rows collapse to 957: VAs `0x6fdc4f40`×2,
`0x6fdc4f90`×3, `0x6fdc8140`×2). `float` = ALL 20 float-hinted census
bodies (4 leaves + 16 non-leaves; NONE an export ordinal — pinned).
Total 977 unique bodies, disjoint from all 280 w1 entries (asserted);
out of scope: 16 census-missing ordinals, 6 ordinals >400 insns.
Export+prepare: one Ghidra run (wall 15 s): 977 fns / 197,134 ops /
**52 distinct ops** (w1: 39 — the float set is new) / 28 BRANCHIND all
resolved / 131 import slots.

## Result (seeds 0–3, jobs 3, `--prefix 20001`; fp80 wrapper lifter)

**VERIFIED-IDENTICAL 964 (98.7%) / UNTRIAGED-LIVENESS 11 (named) /
RECORD-ARTIFACT 2 (FLAG_POLICY, named) / DIVERGED 0 (any class) /
UNSUPPORTED-OPS 0.** Wall 69 s (rows are cheap; export+prepare is the
fixed cost, as scoped); reruns `d2w2-run2/-run3` == run 1 on all 977
verdicts AND per-seed outcomes. **Float stratum 19/20** — the hint is a
mnemonic heuristic: 10 of 20 rows carry real float p-code (the FLOAT_*
arithmetic/compare set + INT2FLOAT/FLOAT2FLOAT/TRUNC/ROUND), all 10
pass under exact fp80 — **zero arithmetic divergences** (the gameexe
corpus result, now cross-module); `__ftol 0x6fdd64f0` passes 100%. The
one float non-pass is budget-edge liveness (`0x6fddd2bc`, seed 0).
Pass coverage mean 61.9% (179 at 100%; 785/977 run a seed to function
end) — honestly below w1's leaf-heavy 82.8%: these are the heavy
bodies.

**The 13 non-pass rows, all classified.** RECORD-ARTIFACT (2;
FLAG_POLICY.md stale-record class — lifted flag record UNSAT for its own
operand images, stream otherwise identical): `0x6fdd4940` (`shr`
@`0x6fdd497e`, seeds 1–3), `0x6fd9d8a0` (`xor` @`0x6fd9d8af`, seed 1).
UNTRIAGED-LIVENESS (11; budget-edge dead-flag elision): `0x6fdb1520
0x6fdb8100 0x6fd9f5c0 0x6fdb8cf0 0x6fdca7a0 0x6fd64240 0x6fdc7f70
0x6fddd2bc 0x6fdafc50 0x6fd9d7c0 0x6fdca990`. Doubled-budget probe on
all 13 (`--seeds 8 --prefix 40001`, 104 seed-runs): 69 pass / 15
record-artifact / 20 untriaged — **zero seeds exit to a
semantic-divergence class**, seeds 0–3 windows stay in-class; default
dead-flag policy throughout, zero VERIFIED-DEADFLAG upgrades.

## Delta

Combined corpus before (w1 roll-up: game 530 + dsetup 40 + storm 179 +
d2game 114 + d2common 280) **1143 → +977 (this lane) → 2120**.
Canonical note: bench #39's canonical denominator (**958 unique rows /
17 families**) landed mid-flight but predates d2common-w1 (no d2common
family in its table); with both D2Common strata the unique universe is
958 + 280 + 977 = **2215 rows over 19 families** (refresh is that lane
owner's call). Reproduce: `build/glm2-d2common-widen2/` —
`select_widen2.py`, `d2w2_pcode.json`, `scale.py prepare --name
d2common-w2`, wrapper `pcodelift_fp80.py` (regenerated from
gameexe_float_corpus_test.py), `run.py --funcs all --seeds 4 --jobs 3
--cache-dir "" --prefix 20001` (runs 1–3), `probe-seeds8/`,
`scale.py report` -> `d2w2_tables.md`. Tool state == w1's (run.py
`20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`, pcodelift.py
`fc227259…`; wrapper snapshot `3006113e…`, lifter/runtime
`f2afd8c9eddf`). Gates green. Limitations: isolated non-leaf bodies
under the harness stub policy (callees stubbed identically both sides);
ordinal names are the census FUN_ names.
