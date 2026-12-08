# status — glm2-d2game-widen4 (wave 44)

Lane: fourth D2Game.dll differential stratum, chained onto EVERY
landed D2Game entry (d2game-w1 + widen2 + widen3, 177 rows) — the
in-world-weighted slice (world entry reached on the boot). LANDED.

1. **Non-leaf-majority slice**: 48/60 rows are non-leaf bodies (the
   in-world execution path runs non-leaf code). Strata: nonleaf_small
   24 (banded ≤200), nonleaf_mid 14 (banded 201–400), nonleaf_deep_all
   ALL 10 remaining 401–800 (**the band closes EXHAUSTED by this
   lane**), leaf_small 12 controls. Census bodies only — the ordinal
   dimension closed 49/49 by widen3, the 16-body float census
   exhausted by widen2+widen3. Sandbox reflink sha256 `a9f8f9c014a7…`
   == priv; frozen census `870c9c2d…` + meta `33b48ed5…` reused
   byte-identical.
2. **Corpus `d2game-widen4`: 60 new rows**, disjoint from ALL landed
   D2Game entries (test-enforced: 181 unique landed entries across w1
   + widen2 + widen3 + the 5 widen2-tree gated rows). Prepared 60 fns
   / 51,870 ops / 39 distinct ops; 10 BRANCHIND, all resolved.
3. **Verdicts: 58 VERIFIED-IDENTICAL (96.7%) / 2 UNTRIAGED-LIVENESS /
   0 RECORD-ARTIFACT / 0 INCONCLUSIVE / 0 DIVERGED / 0 FAIL** — the
   best pass rate of the four D2Game strata. Per stratum: leaf_small
   12/12, nonleaf_small 23/24, nonleaf_mid 13/14, nonleaf_deep_all
   10/10. Op-type coverage 100% (39/39 distinct ops in VERIFIED rows);
   mean pass coverage 35.4%; 48/60 run a seed to function end. Rerun
   d2w4-run2 == run 1 exactly (verdicts AND per-seed outcomes).
4. **The two non-pass rows are named and pinned**: both the
   LIFTER.md §11 budget-edge prefix dead-flag class — stream/
   registers/memory/calls identical, only elided CF/OF/PF/SF/ZF
   images differ (`0x6fce0170` nonleaf_mid seed 2; `0x6fc7a440`
   nonleaf_small seeds 0+3), each keeping fully clean seeds. Both are
   NON-LEAF bodies. Honestly left classified, not forced green.

## Corpus after the lane

Canonical roll-up 6,099 → **6,159 rows** (V 5,871 / VD 70 / OR 8 /
UL 176 / RA 31 / INC 3 / 0 DIVERGED); D2Game module corpus 177 →
**237 rows** (224 V-ID). Full tables:
`build/glm2-d2game-widen4/d2w4_tables.md`; write-up:
`docs/fleet/D2GAME_WIDEN4.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2game_widen4_test.py` → 20 tests OK
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no shared-tool edits (scale.py/run.py/pcodelift.py/
export_pcode.py read-only), priv/ read-only; run artifacts under
build/glm2-d2game-widen4/ (gitignored, unique per-run dirs).
