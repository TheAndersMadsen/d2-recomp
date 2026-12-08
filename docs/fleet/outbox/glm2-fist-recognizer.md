# outbox — glm2-fist-recognizer (wave 44)

FILES:
- tools/recomp/pcodelift.py (edit right: FIST/fold area only — the fp80
  FIST recognizer gained the ROUND → stack-shuffle COPYs → TRUNC shape
  via `x87_fist_trunc_after` / `x87_fist_round_before` scans around the
  unchanged `x87_fist_pair` endpoint validator; folded shapes emit
  `d2r_x87_fist_x`, i.e. guest-RC FIST with the fp80.c
  integer-indefinite rule; two call sites updated, binary64 paths and
  all other recognizers byte-identical)
- tests/glm_wave2/fist_recognizer_test.py (new, owned: 15 compiled+run
  golden cases in both fp80 modes × gcc/clang — in-range fistp
  16/32/64, +2^1041 → 0x80000000 incl. the memory-store corpus twin,
  negative overflow → 0x80000000, RN/RD/RU/RZ guest-RC rounding with
  C1/PE, trap keepers for unproved shapes, FRNDINT/FISTTP/binary64
  regression anchors, scan unit checks)
- docs/fleet/status/glm2-fist-recognizer.md, this outbox (owned)
- (non-tracked) build/glm2-fist-recognizer/** — regenerated run wrapper,
  fist-run1 (fp80-standalone primary), fist-run2-fallback (merge),
  corpus_tables.md, golden_* fixture/compile dirs

VERIFY:
- python3 tests/glm_wave2/fist_recognizer_test.py
  -> 15 golden + 4 static cases; PASS fp80_gcc / fp80_clang /
     fp80-standalone_gcc / fp80-standalone_clang (all 15 fist golden
     cases PASS each), binary64 INT_ADD regression, trap keeper;
     6 pass, 0 fail
- python3 tools/recomp/difftest/test_difftest.py -> Ran 23 tests — OK
- python3 tests/glm_wave2/difftest_scale_test.py   -> Ran 6 tests — OK
- python3 tests/glm_wave2/difftest_recover_test.py -> Ran 12 tests — OK
- python3 tests/glm_wave2/gameexe_corpus_test.py   -> Ran 12 tests — OK
- python3 tests/glm_wave2/gameexe_float_corpus_test.py -> Ran 12 — OK
- python3 tests/glm_wave2/float_lift_test.py -> 6 groups pass (83 cases)
- make poc test runtime -> green
- python3 tools/repo_guard.py tree -> clean (0 violations)
- corpus rerun (established flow, unique dirs):
  run1 (fp80-standalone primary): 22 pass / 3 untriaged-liveness /
  1 fail / **0 lift-trap** — the four FIST rows lift and pass outright;
  run2 (--only-failed --merge, stock lifter): 1 fail → pass.
  scale.py report 5-module roll-up:
  | gameexe114dfloat | 23 | 3 | 0 | 0 | 26 |
  | **total (5 sections)** | **119** | **7** | **1** | **1** | **128** |
  before (published): 118 / 7 / 1 DIVERGED / 1 / 1 — the DIVERGED row
  `FUN_0069d0be` (fistp of +2^1041: oracle 0x80000000 vs binary64 fold
  0xFFFFFFFF) is now VERIFIED-IDENTICAL (63% coverage); zero new
  divergences, zero comparator edits. The "≈122–123" estimate in the
  prior outbox double-counted: the 3 other FIST rows were already
  verified via the binary64 fallback and merely moved to the primary
  run; the honest net delta is +1 (118 → 119).

STATUS: done. The fp80 lifted path now exercises fp80-faithful FIST
semantics for the real Ghidra body shape (ROUND → pop shuffle → TRUNC),
including the integer-indefinite rule (out-of-range → 0x8000/0x80000000/
0x8000000000000000 + sticky IE per width, invalid conversions suppress
newly generated PE/C1 — the fp80.c policy, pure integer software, never
the host FPU). Both known float-corpus reductions addressed: FUN_0069d0be
fixed by the recognizer (verified against the oracle above);
FUN_00604fe0 (fnstsw sticky/TOP) is runtime `d2r_x87_sw_exact` semantics
— the emit-side path already reads it, nothing further lifter-side.

PROPOSALS:
1. docs/reversing/GAMEEXE_FLOAT_CORPUS.md (float-corpus lane): update
   finding 3 / roll-up — the DIVERGED row is fixed (section now
   23/3/0; total 119/128); primary/fallback split changes to
   fp80-standalone 22 outright + 1 fallback (fnstsw row only).
2. docs/reversing/DIFFTEST_FLOAT.md (float-lift lane): the op table's
   FIST row should say the recognizer accepts ROUND → stack-shuffle →
   TRUNC (not only the adjacent shape); trap note
   `fp80-unrecognized-FIST-dataflow` remains for unproved shapes.
3. runtime fp80 lane (carried from glm2-gameexe-float-corpus):
   `d2r_x87_sw_exact` (d2r/cpu.h static inline) sticky/TOP composition
   diverges from reference fnstsw on FUN_00604fe0 (EAX 0x…3000 vs
   0x…3002 = DE set; 0x2900 vs 0x2920) — the last non-passing float row.
4. gameexe-corpus lane: when the canonical 24-fn corpus is next
   regenerated, the `--float-count`/`--exclude` selection plus this
   lifter would likely also verify its float-hinted rejects.

NEXT: (a) runtime lane fixes `d2r_x87_sw_exact` → the 26-fn float corpus
verifies 24 outright + 0 fallback (119 → 119, but primary-only);
(b) widen the float corpus with `--exclude` chaining (~2,000 leaves);
(c) FISTTP stack-rotation shapes (dataflow beyond direct ST0) are the
remaining fp80 conversion frontier.
