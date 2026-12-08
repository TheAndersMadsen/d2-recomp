# status — glm2-d2game-widen3 (wave 44)

Lane: third D2Game.dll differential stratum, chained onto BOTH landed
corpora (d2game-w1 + d2game-widen2, 114 rows) — the next D2Game slice
on the road to the in-world execution modules. LANDED.

1. **The ordinal frontier is closed with evidence**: 49/49
   census-eligible code-bearing export ordinals are landed (25 w1 +
   24 widen2); the 4 remaining slots are named (3 no-census-body
   targets 0x6fc69ce0/0x6fc6fe90/0x6fc657c0 + 1 thunk 0x6fce5a00).
   This lane is census bodies only.
2. **Corpus `d2game-widen3`: 63 new rows**, disjoint from ALL landed
   D2Game entries (test-enforced: 114 priors + the 5 widen2-tree
   gated rows). Seven frozen strata: banded leaf ≤200 / non-leaf
   ≤200 / 201–400 / 401–800 (12 each) + wholesale exhaustion strata —
   ALL 5 non-leaves 801+ and ALL 10 remaining float bodies (the
   module's 16-body float census is now exhausted: widen2 6 + this
   lane 10). Sandbox reflink sha256 `a9f8f9c014a7…` == priv; frozen
   census `870c9c2d…` + meta `33b48ed5…` reused byte-identical.
3. **Verdicts: 59 VERIFIED-IDENTICAL (93.7%) / 4 UNTRIAGED-LIVENESS /
   0 RECORD-ARTIFACT / 0 INCONCLUSIVE / 0 DIVERGED / 0 FAIL.** The
   801+ band verified 5/5 (deepest census bodies in the module);
   nonleaf_small 12/12 and nonleaf_deep_rest 12/12. Op-type coverage
   100% (47/47 distinct ops in VERIFIED rows); mean pass coverage
   38.3%; 42/63 run a seed to function end. Rerun d2w3-run2 ==
   run 1 exactly (verdicts AND per-seed outcomes).
4. **The four non-pass rows are named and pinned**: all the
   LIFTER.md §11 budget-edge prefix dead-flag class — stream/
   registers/memory/calls identical, only elided dead-flag images
   differ (`0x6fcb4840`, `0x6fd206c0` `_strncpy`, `0x6fd2884b`,
   `0x6fcabb70`), each with per-seed flag-image pins and at least one
   fully clean seed. Honestly left classified, not forced green.

## Corpus after the lane

Combined roll-up 5,924 → **5,987 rows** (5,702 VERIFIED-IDENTICAL;
UL 167 / RA 37 / INC 3 / 0 DIVERGED at the mission's categorization);
D2Game module corpus 114 → **177 rows** (166 V-ID). Full tables:
`build/glm2-d2game-widen3/d2w3_tables.md`; write-up:
`docs/fleet/D2GAME_WIDEN3.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2game_widen3_test.py` → 19 tests OK
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no shared-tool edits (scale.py/run.py/pcodelift.py/
export_pcode.py read-only), priv/ read-only; run artifacts under
build/glm2-d2game-widen3/ (gitignored, unique per-run dirs).
