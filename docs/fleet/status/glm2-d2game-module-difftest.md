# status — glm2-d2game-module-difftest (wave 44, bench #32)

Lane: point the module-agnostic difftest harness at a THIRD module —
D2Game.dll, the gameplay-logic module — beyond the Game.exe corpus and
the Storm.dll selection (storm-module-difftest precedent; its selection
recipe is reused). LANDED.

1. **Corpus `d2game-w1`: 57 new rows** on the real D2Game.dll 1.14b
   PC-100x (sandbox reflink, sha256 `a9f8f9c014a7…` == priv). Five
   strata, frozen pre-run, no priors (first D2Game selection):
   ord_leaf = ALL 10 census-leaf code-bearing ordinals; ord_call = 15
   banded non-leaf ordinals; small 12 / medium 12 leaves; nonleaf 8.
   Census: 2,848 functions / 53 code-bearing ordinals / zero named
   exports (ordinal base 10001, image base 0x6fc60000) / 883 import
   slots validated.
2. **Verdicts: 55 VERIFIED-IDENTICAL (96.5%) / 2 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 DIVERGED / 0 UNSUPPORTED-OPS.**
   Op-type coverage 100% (39/39 distinct ops in VERIFIED rows). Mean
   pass coverage 58.0%. Reruns run2/run3 reproduce run1 exactly (57/57
   verdicts AND per-seed outcomes).
3. **The two non-pass rows are named and pinned.** `0x6fcbaaa0`
   (ordinal stratum): seed 1 folds a FLAG_POLICY-proven UNSAT `test`
   record after `0x6fcbaaa6` (stale dead-write image, identical
   observable stream), seed 3 is the standard prefix dead-flag class;
   `0x6fce5940` (medium stratum): seed 2 prefix dead-flag class
   (PF/SF/ZF), three seeds complete clean. Both are the budget-edge
   liveness-elision classes documented in DIFFTEST_SCALE.md /
   FLAG_POLICY.md — no function-semantics divergence anywhere.
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   D2Game.dll and both 1.14d patch installers' patch.lst (1153 + 215
   lines, 0 bad) carry ZERO D2Game targets — a 1.14d install runs the
   base-install D2Game.dll, the exact bytes verified here. (Extends the
   storm lane's base-install finding to the gameplay module.)

## Corpus after the lane

Combined roll-up 670 → **727 rows** (666 VERIFIED / 45 UNTRIAGED-LIVENESS
/ 2 RECORD-ARTIFACT / 10 classified DIVERGED / 4 UNSUPPORTED-OPS);
D2Game module corpus 0 → **57 rows**. Full tables:
`build/glm2-d2game-module-difftest/d2w1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2game_difftest_test.py` → 16 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2game-module-difftest/ (gitignored, unique per-run dirs).
