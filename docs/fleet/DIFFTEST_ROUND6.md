# DIFFTEST_ROUND6 — difftest round 6: 626-row corpus, zero unexplained DIVERGED

Round 6 (glm2-difftest-round6, wave-44 succession to round 5): +96 NEW
Game.exe 1.14d census bodies onto the round-5 corpus (530 → **626
rows**), the identical proven recipe: seeds 0–3, jobs 3, no cache,
`--prefix 20001`, `--funcs leaf:all,nonleaf:all`, SKIP=0. Driven from a
**sandbox copy** of the real Game.exe (`cp --reflink=always` →
`build/glm2-difftest-round6/sandbox/`, sha256 `631066c1649c…` == priv's;
priv/ read-only, no boot, no git writes). Wrapper `3006113ef605…`
(round-4/5-identical), snapshot `c5632f10a423`. Selection: frozen
census `7f42b4c2596a` (13,048 fns), chained `--exclude` over ALL SEVEN
priors (530 rows, widen1∩float overlap 22 → **508 unique priors**), 4
export batches of 24 → 96 fns / 88 leaves / 25,857 ops / 371 slots.
Float `--count 32 --float-count 32 --max-insns 600`: pool **TRUE zero**
(1,661 post-exclude) → 32 controls. Small `--count 24 --max-insns 48`
(pool 1,576); medium `--count 32 --max-insns 200` (pool 1,605); non-leaf
`--count 0 --nonleaf 6 --nonleaf-float 2` (pool 139): 6 stubbed-call
bodies + 2 FLOAT-HINTED `0x00477760`, `0x0069c9ab`.

## Result (merged: fp80 primary + same-lifter fallback re-test)

Per stratum (rows / VERIFIED / UNTRIAGED / DIVERGED): float 32/29/3,
small 24/23/1, medium **32/32/0**, non-leaf **8/8/0** — **round-6 total
96 rows / 92 VERIFIED (95.8%) / 4 untriaged / 0 DIVERGED** (SKIP 0;
wall 5.4 s, cov mean 61.7%). **Both non-leaf float-hinted rows PASS**
(rounds 4–6 nonleaf-float: 2/2/2). The 4 non-pass rows are all
**untriaged-liveness**, the round-5 budget-edge class (20,001-insn
prefixes agreeing except liveness-elided dead-flag images; each passes
≥2 of 4 seeds): `0x0042b660`, `0x004be0b0`, `0x00607e20`, `0x006b1dc0`.
Rerun `widen6-run3-rerun`: verdicts identical. Round-5 control
`widen5-r6-run1` (frozen 96 re-run today): identical to frozen `widen5-run2-fallback` (89/7/0).

## Carryover probe (round-5 closure lever, widen4 recipe `--seeds 8 --prefix 40001`)

**0 of 7 closed at the row level** (each row keeps ≥1 limit-bound seed;
a row verdict is its worst seed). Per row, seeds pass/8, remaining
non-pass seeds: `0x00410c40` 7/1-limit; `0x0042be10` 5/2-limit + 1
RECORD-ARTIFACT (stale record after `sub @0x42be13`, FLAG_POLICY
class); `0x0042c6a0` 7/1-limit; `0x005452c0` 6/2-limit (cov 100%);
`0x006072f0` 6/2-limit; `0x00607680` 7/1-limit; `0x006b1e30` 6/2-limit.
Material strengthening, zero divergence: **44/56 seeds pass outright**
(was 19/28); every remaining non-pass seed is a classified non-divergence
(budget-bound prefix agreement / stale record).
## Cumulative corpus (frozen verdict sets + this round)

| section | rows | VERIFIED | UNTRIAGED | RECORD-ART | DIVERGED | UNSUP-OPS |
|---|---|---|---|---|---|---|
| gameexe114d (corpus 24) | 24 | 21 | 3 | 0 | 0 | 0 |
| gameexe114dfloat | 26 | 22 | 3 | 0 | 1 | 0 |
| gameexe114d-widen (round 1) | 96 | 84 | 6 | 0 | 2 | 4 |
| gameexe114d-widen2 (round 2) | 96 | 89 | 4 | 0 | 3 | 0 |
| gameexe114d-widen3 (round 3) | 96 | 88 | 5 | 0 | 3 | 0 |
| gameexe114d-widen4 (round 4) | 96 | 86 | 9 | 1 | 0 | 0 |
| gameexe114d-widen5 (round 5) | 96 | 89 | 7 | 0 | 0 | 0 |
| gameexe114d-widen6 (this round) | 96 | 92 | 4 | 0 | 0 | 0 |
| **total** | **626** | **571 (91.2%)** | **41** | **1** | **9** | **4** |

Delta vs round 5: **+96 rows, +92 newly verified, +4 untriaged, 0 new
DIVERGED**; 90.4% → 91.2%. The 9 frozen DIVERGED rows stay classified
exactly as in DIFFTEST_ROUND5.md (7 record-artifact class, 1 fixed
upstream DT-010, 1 named fistp STORE root cause). Roll-up double-counts
the 22 widen1∩float overlaps. `tests/glm_wave2/difftest_round6_test.py`
(15 fast tests): stratification math, the 508-prior union, batch
partition, wrapper routing + artifact checks (seven-prior disjointness,
stratum shapes, verdicts 92/4/0, rerun stability, widen5 control,
carryover probe never-diverges, 626-row roll-up,
zero-unexplained-DIVERGED as an executable check); 604 of 13,048
gameexe fns covered (not boot evidence). Process note: an initial pass
ran the default `leaf:500` selector (88 rows), caught by the row-count
check and fully re-run with the recipe's `leaf:all,nonleaf:all`.
