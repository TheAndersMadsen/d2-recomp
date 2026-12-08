# DIFFTEST_ROUND5 — difftest round 5: 530-row corpus, zero unexplained DIVERGED

Round 5 (lane glm2-difftest-round5, wave-44 succession to widen4): +96
NEW Game.exe 1.14d census bodies onto the round-4 corpus (434 → **530
rows**), same harness, seeds 0–3, jobs 3, no cache, `--prefix 20001`,
SKIP=0. Driven from a **sandbox copy** of the real 1.14d Game.exe
(`cp --reflink=always` → `build/glm2-difftest-round5/sandbox/`, sha256
`631066c1649c…` == priv's; priv/ read-only, no boot, no git writes).
Wrapper `3006113ef605…` (round-4-identical), snapshot `c5632f10a423`.

## Stratified selection (frozen census `7f42b4c2596a`, 13,048 fns)

Chained `--exclude` over ALL SIX priors (434 rows, widen1∩float overlap
22 → **412 unique priors**); 4 export batches of 24; prepared 96 fns /
88 leaves / 28,291 ops / 371 slots.

| stratum | select flags | shape |
|---|---|---|
| float | `--count 32 --float-count 32 --max-insns 600` | float pool **TRUE zero** (45 hinted leaves, all in priors) → 32 controls |
| small | `--count 24 --max-insns 48` | 24 leaves, 2–48 insns (pool 1,643) |
| medium | `--count 32 --max-insns 200` | 32 leaves ≤200 insns (pool 1,690) |
| non-leaf | `--count 0 --nonleaf 6 --nonleaf-float 2` | 6 stubbed-call bodies + **2 FLOAT-HINTED** (pool 139): `0x00473090`, `0x0068e7c1` |

## Result (merged: fp80 primary + binary64 fallback)

Per stratum (rows / VERIFIED / UNTRIAGED-LIVENESS / DIVERGED): float
32/29/3/0 (all controls — the pool is TRUE zero); small 24/23/1/0;
medium 32/29/3/0; non-leaf 8/8/0 — **round-5 total 96 rows / 89
VERIFIED (92.7%) / 7 untriaged / 0 DIVERGED** (SKIP 0; wall 6.5 s, cov
mean 59.8%; fallback merge: no recovery). **Both non-leaf float-hinted
rows PASS** (9 and 30 float ops; `0x0068e7c1` is CALLIND, no --stub
pins). The 7 non-pass rows are all **untriaged-liveness**: budget-bound
20,001-instruction seed prefixes agreeing except liveness-elided
dead-flag images — `0x00410c40`, `0x0042be10`, `0x0042c6a0`,
`0x005452c0`, `0x006072f0`, `0x00607680`, `0x006b1e30`, each passing ≥2
of 4 seeds. Rerun `widen5-run3-rerun`: verdicts identical; widen4
control `widen4-r5-run1` (frozen 96 re-run today): identical to frozen
`widen4-run2-fallback` (86/1/9).

## Cumulative corpus (frozen verdict sets + this round)

| section | rows | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | RECORD-ARTIFACT | DIVERGED | UNSUPPORTED-OPS |
|---|---|---|---|---|---|---|
| gameexe114d (corpus 24) | 24 | 21 | 3 | 0 | 0 | 0 |
| gameexe114dfloat | 26 | 22 | 3 | 0 | 1 | 0 |
| gameexe114d-widen (round 1) | 96 | 84 | 6 | 0 | 2 | 4 |
| gameexe114d-widen2 (round 2) | 96 | 89 | 4 | 0 | 3 | 0 |
| gameexe114d-widen3 (round 3) | 96 | 88 | 5 | 0 | 3 | 0 |
| gameexe114d-widen4 (round 4) | 96 | 86 | 9 | 1 | 0 | 0 |
| gameexe114d-widen5 (this round) | 96 | 89 | 7 | 0 | 0 | 0 |
| **total** | **530** | **479 (90.4%)** | **37** | **1** | **9** | **4** |

Delta vs round 4: **+96 rows, +89 newly verified, +7 untriaged, 0 new
DIVERGED**; 89.9% → 90.4% verified (RECORD-ARTIFACT now displays —
flag-policy PROPOSAL 1 landed). The 9 frozen DIVERGED rows stay
classified: **7 record-artifact class** (widen1 `0x004b7180`; widen2
`0x00674920`/`0x00512930`/`0x006082e0`; widen3 `0x0047f8c0`/
`0x004f7850`/`0x00607480` — UNSAT lifted flag records, FLAG_POLICY.md),
**1 fixed upstream** (widen1 `0x00604fe0` DT-010, passes under the
fresh fp80 wrapper), **1 named root cause** (float `0x0069d0be`, real
fistp STORE divergence at `0x69d0cf`; flipped to verified by
fist-recognizer). Roll-up double-counts the 22 widen1∩float overlaps.

## Tests + honesty

`tests/glm_wave2/difftest_round5_test.py` (14 fast tests): stratification
math, the 412-prior union, batch partition, wrapper routing + artifact
checks (six-prior disjointness, stratum shapes, verdicts 89/7/0, rerun
stability, widen4 control, 530-row roll-up, zero-unexplained-DIVERGED as
an executable check); 508 of 13,048 gameexe fns covered (not boot
evidence).