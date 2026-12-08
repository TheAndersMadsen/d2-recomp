# status — glm2-d2common-widen2 (wave 44, bench #43)

Lane: widen D2Common.dll difftest coverage round 2 — the wide non-leaf
ordinal band + the float-hinted stratum (successor to glm2-d2common-
difftest, terminal). LANDED.

1. **Corpus `d2common-w2`: 977 new rows** on the real D2Common.dll 1.14b
   PC-100x (sandbox reflink, sha256 `646f0dc49a50…` == priv). Two
   strata, frozen pre-run on w1's frozen census, disjoint from all 280
   w1 entries: `ord_nonleaf` = ALL 957 unique remaining non-leaf
   ordinals ≤400 insns, no computed jump, no float hint (exhaustive —
   the w1 ord_call pool 979 minus its 15 banded picks; 961 ordinal rows
   collapse to 957 unique bodies, 3 aliased VAs pinned); `float` = ALL
   20 float-hinted census bodies (4 leaves + 16 non-leaves; none an
   export ordinal). Out of scope: 16 census-missing ordinals, 6
   ordinals >400 insns.
2. **Verdicts: 964 VERIFIED-IDENTICAL (98.7%) / 11 UNTRIAGED-LIVENESS
   (named) / 2 RECORD-ARTIFACT (named) / 0 DIVERGED (any class) / 0
   UNSUPPORTED-OPS.** Wall 69 s (export+prepare was the fixed cost, as
   the predecessor scoped). Reruns run2/run3 reproduce run1 exactly
   (977/977 verdicts AND per-seed outcomes); doubled-budget probe on
   all 13 non-pass rows (`--seeds 8 --prefix 40001`, 104 seed-runs):
   zero seeds exit to a semantic-divergence class. Default dead-flag
   policy throughout — zero VERIFIED-DEADFLAG upgrades.
3. **Float stratum 19/20**: 10 of 20 hinted rows carry real float
   p-code, all 10 pass under exact fp80 with ZERO arithmetic divergences
   (the gameexe float-corpus result, now cross-module); `__ftol` passes
   100%; the one non-pass is budget-edge liveness (`0x6fddd2bc`). Op
   coverage 52/52 distinct ops in VERIFIED rows (13 op kinds new vs w1 —
   the float set); 28/28 BRANCHIND resolved. Honest coverage note: mean
   61.9% / 785/977 to function end (w1's leaf-heavy stratum: 82.8% /
   239/280) — these are the heavy bodies.
4. **Every non-pass row classified and named.** RECORD-ARTIFACT
   (FLAG_POLICY.md stale-record class): `0x6fdd4940` (`shr`
   @`0x6fdd497e`, seeds 1–3), `0x6fd9d8a0` (`xor` @`0x6fd9d8af`, seed
   1) — lifted flag records UNSAT for their own operand images. The 11
   UNTRIAGED-LIVENESS rows are the standard budget-edge dead-flag
   class (list in D2COMMON_WIDEN2.md).

## Corpus after the lane

Module milestone (test-pinned): with w1 + w2, **1208 of the 1214
census-backed export ordinal VAs are verified** — the only uncovered
ones are the 6 >400-insn VAs; 16 more VAs lack a Ghidra function entry
(census-missing, out of scope).

Combined-corpus denominator (w1 roll-up) 1143 → **2120** (+977).
Canonical note: bench #39's canonical roll-up (958 unique rows / 17
families) landed mid-flight but predates d2common-w1; with both
D2Common strata the unique universe is 958 + 280 + 977 = **2215 rows
over 19 families** (canonical refresh = that lane owner's call). Full
tables: `build/glm2-d2common-widen2/d2w2_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2common_widen2_test.py` → 17 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2common-widen2/ (gitignored, unique per-run dirs). Shared
tools (scale.py/run.py/compare.py/pcodelift.py/export_pcode.py)
read-only all lane; tool state identical to w1's recorded hashes.
