# status — glm2-d2common-difftest (wave 44, bench #38)

Lane: point the module-agnostic difftest harness at a FIFTH module —
D2Common.dll, the shared game-logic library — beyond Game.exe, DSETUP.dll,
Storm.dll and D2Game.dll (the storm/d2game selection recipe is reused).
LANDED.

1. **Corpus `d2common-w1`: 280 new rows** on the real D2Common.dll 1.14b
   PC-100x (sandbox reflink, sha256 `646f0dc49a50…` == priv) — the
   corpus's biggest single-module selection. Five strata, frozen
   pre-run, no priors (first D2Common selection): ord_leaf = ALL 245
   census-leaf code-bearing ordinal rows (233 unique bodies — 12 rows
   re-pick 9 intra-table aliased VAs); ord_call = 15 banded non-leaf
   ordinals; small 12 / medium 12 leaves; nonleaf 8. Export facts:
   ordinal base 10000, 1246 slots ALL code-bearing, zero named exports,
   zero empty slots, 1230 unique code VAs; census 2,069 functions / 57
   thunks / 380 leaves; 131 import slots validated; 8/8 BRANCHIND
   resolved.
2. **Verdicts: 273 VERIFIED-IDENTICAL (97.5%) / 4 UNTRIAGED-LIVENESS
   (named) / 2 RECORD-ARTIFACT (named) / 1 DIVERGED (explained) / 0
   UNSUPPORTED-OPS.** Per stratum: ord_leaf 233/233, small 12/12,
   nonleaf 8/8, ord_call 11/15, medium 9/12. Op-type coverage 100%
   (39/39 distinct ops in VERIFIED rows). Mean pass coverage 82.8%.
   Reruns run2/run3 reproduce run1 exactly (280/280 verdicts AND
   per-seed outcomes); the 56 seed-pair doubled-budget probe
   (`--seeds 8 --prefix 40001`) exits no classified class.
3. **Every non-pass row is classified.** The 4 UNTRIAGED-LIVENESS rows
   (`0x6fda26b0` ord 10302, `_strncpy 0x6fdd63a0`, `0x6fd9f2c0`,
   `0x6fd79c10` ord 10011) are the standard budget-edge dead-flag
   class, one seed each. The 2 RECORD-ARTIFACT rows (`0x6fdc8ed0`,
   `0x6fd6a210` ord 11089) are FLAG_POLICY.md stale-record class. The
   single DIVERGED row `0x6fd75d10` (ord 10621) carries a 48-seed
   reduction: 29 pass / 13 policy-proven UNSAT records at ONE `shl`
   producer (`0x6fd75d35`) / 2 flag-image-only fails at the adjacent
   `test` (`0x6fd75d3d`) / 4 HL-003 — the storm ord-492 stale lifted
   flag-record class; zero pc/register/write/call differences anywhere.
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   D2Common.dll and both 1.14d patch installers' patch.lst (1153 + 215
   lines, 0 bad) carry ZERO D2Common targets — a 1.14d install runs the
   base-install D2Common.dll, the exact bytes verified here (the
   storm/d2game base-install finding, now three DLLs wide).

## Corpus after the lane

All-track roll-up 863 → **1143 rows** (1065 VERIFIED / 55
UNTRIAGED-LIVENESS / 7 RECORD-ARTIFACT / 1 INCONCLUSIVE / 11 classified
DIVERGED / 4 UNSUPPORTED-OPS); D2Common module corpus 0 → **280 rows**.
Full tables: `build/glm2-d2common-difftest/d2c1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2common_difftest_test.py` → 18 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2common-difftest/ (gitignored, unique per-run dirs).
