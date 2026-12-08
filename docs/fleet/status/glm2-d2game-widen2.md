# status — glm2-d2game-widen2 (wave 44, bench #34)

Lane: extend the D2Game.dll differential corpus beyond the first
stratum (d2game-module-difftest's `d2game-w1`, 57 rows) with the next
ordinal/function blocks, same recipe, frozen meta reused, zero new
tooling. LANDED.

1. **Corpus `d2game-widen2`: 57 new rows**, disjoint from ALL 57
   landed d2game-w1 entries (test-enforced). Six strata, frozen
   pre-run: `ord_rest` = ALL 24 remaining eligible code-bearing
   ordinals; `nonleaf_mid` = 12 banded non-leaves 201–400 insns;
   `leaf_mid` = ALL 3 leaves 201–400; `nonleaf_deep` = 12 banded
   non-leaves 401–800; float-hinted bands 3 leaf + 3 non-leaf (the
   gameexe-widen2 `--float-count` pattern — the module's first float
   rows). Sandbox reflink sha256 `a9f8f9c014a7…` == priv; frozen
   census `870c9c2d…` + frozen meta `33b48ed5…` reused byte-identical.
2. **Verdicts: 52 VERIFIED-IDENTICAL (91.2%) / 2 RECORD-ARTIFACT
   (FLAG_POLICY-classified, named sites) / 2 UNTRIAGED-LIVENESS
   (budget-edge, named) / 1 INCONCLUSIVE (HL-003, budget-edge) /
   0 DIVERGED / 0 UNSUPPORTED-OPS / 0 FAIL.** Op-type coverage 100%
   (49/49 distinct ops in VERIFIED rows); mean pass coverage 40.8%.
   Reruns run2/run3 reproduce run1 exactly (verdicts AND per-seed
   outcomes).
3. **The five non-pass rows are named and pinned** (exact UNSAT
   producer sites for the two flag-record rows; seed-level dead-flag
   classes for the two budget-edge liveness rows; HL-003 prefix-boundary
   cause for the inconclusive row). An 8-seed / `--prefix 40001` probe
   keeps all five verdicts stable (zero flips) — honestly left
   classified, not forced green.

## Corpus after the lane

Combined roll-up 727 → **784 rows** (718 VERIFIED / 47
UNTRIAGED-LIVENESS / 4 RECORD-ARTIFACT / 1 INCONCLUSIVE / 10 classified
DIVERGED / 4 UNSUPPORTED-OPS); D2Game module corpus 57 → **114 rows**
(107 VERIFIED). Full tables:
`build/glm2-d2game-widen2/d2w2_tables.md`; write-up:
`docs/fleet/D2GAME_WIDEN2.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2game_widen2_test.py` → 18 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2game-widen2/ (gitignored, unique per-run dirs).
