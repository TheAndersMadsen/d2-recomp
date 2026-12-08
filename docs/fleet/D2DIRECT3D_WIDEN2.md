# D2DIRECT3D_WIDEN2 — the census-closing stratum: floats, non-leaves, over-400

Lane glm2-d2direct3d-widen2 (wave-44, successor to
[D2DIRECT3D_MODULE_DIFFTEST.md](D2DIRECT3D_MODULE_DIFFTEST.md)
`d2direct3d-w1`, 41 rows): **177 new rows** (`d2direct3d-w2`) — the
remaining eligible non-leaf band (124), ALL 24 float-hinted bodies (the
fp80 stratum), the 4 no-float over-400 bodies w1's bound held out, and
the 25 remaining no-float leaves — closing the ENTIRE census of
D2Direct3D.dll 1.14b (sha256 `cb1437e7aa435748…` == priv): **41 + 177 =
218 = every non-thunk census body**; 27 thunks out of scope by fleet
convention. Same reflink sandbox + frozen census as w1 (project
`d2direct3d114b-b44`), no new tooling. Selection FROZEN pre-run
(`select_widen2.py`, census facts only, no banding, disjoint from all
41 w1 entries — asserted): `cen_leaf` 25 / `nonleaf` 124 (incl. the
73-insn PE entry `0x6f8ab318`, w1's named widen2 pool) / `over400`
4 (`0x6f8a3b00` 448, `0x6f8a4120` 1050, `0x6f8a7d60` 429, `0x6f8b0047`
417) / `float` 24 (20 non-leaves + 4 leaves; the ONE float+over-400
body `0x6f8a2040`, 726 insns, assigned HERE so `over400` stays
no-float). One Ghidra export+prepare pass (wall 7 s): 177 fns /
66,328 ops / **49 distinct ops** (w1: 38 — the float set is new) /
42 BRANCHIND, 40 resolved — the 2 unresolved sites both sit in
mid-function `FUN_6f8af382`; NO seed reaches them and the row PASSES.
Float functions lift with `x87="fp80-standalone"` (exact software
fp80), others binary64 — the d2common-widen2 wrapper, snapshot
`3006113e…` byte-identical across lanes.

## Result (seeds 0–3, jobs 3, `--prefix 20001`; fp80 wrapper lifter)

**VERIFIED-IDENTICAL 171 (96.6%) / UNTRIAGED-LIVENESS 6 (named) /
RECORD-ARTIFACT 0 / DIVERGED 0 / UNSUPPORTED-OPS 0.** Per stratum:
cen_leaf 23/25, nonleaf 122/124, **over400 4/4** (the 1050-insn
`0x6f8a4120` among them), **float 22/24 — 15 of 24 rows carry real
float p-code (FLOAT_* arithmetic/compare set + INT2FLOAT/FLOAT2FLOAT),
and ZERO float-arithmetic divergence anywhere**: every non-pass seed
is the integer dead-flag class (the gameexe/d2common cross-module
result). Pass coverage mean 64.9% (57 rows at 100%); 141/177 run a
seed to function end; op coverage 49/49 in VERIFIED rows; LOCK/UNLOCK
paths (`0x6f8b0ca0`, `0x6f8b0d70`) verify. **The 6 non-pass rows, all
LIFTER.md §11 budget-edge dead-flag** (stream identical, zero trace
divergence): `0x6f8a19b0` (s3), `0x6f8a9bf0` (all 4 seeds),
`0x6f8a9ec0` (s2; FLOAT2FLOAT/INT2FLOAT on the agreeing stream — the
divergence is integer CF/PF/SF/ZF), `0x6f8ad2ad` (s3), `0x6f8aeb90`
(s0), `0x6f8aff80` (s1/s3). Reruns `d3w2-run2/-run3` == run 1 on all
177 verdicts AND per-seed outcomes; wall 13.6 s. Probe (6 rows ×
seeds 0–7 × prefix 40001, 48 pairs): **zero fail/flags/lift-trap
seeds** (27 pass / 18 UL / 3 record); run1 seeds keep outcomes except
ONE placement drift (`0x6f8aff80` s1 UL → record, adjacent buckets —
the d2cmp/d2gdi/d2gfx + w1 precedent); records name stable producers
(`xor` @`0x6f8aff8d` s1, `sub` @`0x6f8aff83` s6, `sub` @`0x6f8a9ec0` s7
— the FLAG_POLICY class).

## Delta vs the combined corpus

| scope | rows |
|---|---|
| canonical refresh-4 (38 families / 20 PEs) + d2multi-w1 + fog-w3 | 3760 |
| d2direct3d-w2 (this lane) | **+177** |
| combined after | **3937** |

D2Direct3D module corpus 41 → 218 — the census is CLOSED end-to-end,
the second module after D2sound. Reproduce: `build/glm2-d2direct3d-widen2/`
— `select_widen2.py` + strata txts + `selection.json`,
`d3w2_pcode.json`, `scale.py prepare`, wrapper `pcodelift_fp80.py`,
`run.py --funcs all --seeds 4 --jobs 3 --cache-dir "" --prefix 20001
--lifter pcodelift_fp80.py` (runs 1–3), `probe-seeds8/`,
`scale.py report` → `d3w2_tables.md`. Tool state == the frozen
wave-44 set (`20180a04…`/`bc4146d6…`/`3096995e…`, lifter/runtime
`f2afd8c9eddf`). Limits: isolated stub-policy bodies; FUN_6f8af382's
0-target BRANCHIND records witness unreached code (d2sound precedent)
— a Ghidra jump-ref gap, not a semantic claim. Gates green.
