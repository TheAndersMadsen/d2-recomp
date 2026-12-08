# status — glm2-fist-recognizer (wave 44)

Lane: implement the x87 FIST/FISTP shape recognizer + integer-indefinite
rule in the lifter (the float-corpus lane's PROPOSAL 1) so the lifted fp80
path exercises fp80-faithful integer-store semantics instead of the
binary64 ROUND→TRUNC fold.

State: done.

- `tools/recomp/pcodelift.py` (owned, surgical — FIST/fold area only): the
  fp80-mode FIST recognizer now accepts the real Ghidra FISTP body shape
  ROUND (frndint) → stack-shuffle COPYs (the pop: ST1→ST0 … ST7→ST6) →
  TRUNC via two new scans (`x87_fist_trunc_after` /
  `x87_fist_round_before`) that allow only COPYs between the endpoints of
  one instruction; `x87_fist_pair` still validates the endpoint pair
  (private 10-byte unique temporary, encoded width, no other use/write of
  the temporary anywhere, image-backed FIST bytes). Folded shapes emit
  `d2r_x87_fist_x` (guest-RC rounding + integer store in one step, the
  fp80.c integer-indefinite rule: out-of-range/NaN/inf → 0x8000 /
  0x80000000 / 0x8000_0000_0000_0000 per width + sticky IE, invalid
  conversions suppress newly generated PE/C1). Unproved shapes still trap
  `fp80-unrecognized-FIST-dataflow`; the adjacent ROUND→TRUNC shape,
  plain FRNDINT (`d2r_x87_rndint_x`) and the direct FISTTP template are
  unchanged. binary64 (default) emission untouched.
- fnstsw exact status word: already self-contained in the lifter's emit
  (fp80 mode reads FPUSW through `d2r_x87_sw_exact`, a static inline from
  d2r/cpu.h — no fp80.o needed); nothing further was implementable
  lifter-side, the remaining FUN_00604fe0 divergence is the semantics of
  that inline (sticky/TOP composition) — PROPOSAL, runtime is not mine.
- Golden suite `tests/glm_wave2/fist_recognizer_test.py` (owned, new):
  15 compiled+run golden cases (both fp80 modes × gcc/clang at
  -Wall -Wextra -Werror) through the real pipeline with image-backed FIST
  encodings: in-range fistp dword/word/qword, +2^1041 → 0x80000000
  (register and memory-store variants, the corpus reduction), negative
  overflow → 0x80000000, word overflow → 0x8000, qword overflow,
  guest-RC rounding modes (RN ties-to-even, RD, RU, RZ) with C1/PE
  sticky checks, plus static trap keepers (INT_AND between endpoints,
  COPY overwriting the temporary, width mismatch), a COPY-separated fold
  tolerance case, FRNDINT/FISTTP/binary64 regressions and scan unit
  checks. 6/6 check groups pass.
- Corpus acceptance: reran the 26-function gameexe114dfloat module with
  the established flow (same prepared jsonl/meta/inputs, regenerated
  wrapper, seeds 0–3, jobs ≤ 3) under build/glm2-fist-recognizer/:
  primary fp80-standalone run 22 pass / 3 untriaged / **0 lift-traps**
  (was 4 FIST lift-traps), fallback merge re-tested the one fnstsw row
  (fail → pass, stock lifter). 5-section roll-up (scale.py report):
  gameexe114dfloat **23 VERIFIED-IDENTICAL / 3 UNTRIAGED-LIVENESS / 0
  DIVERGED**; total **128 fns / 119 verified (92.97%)** — before:
  118 verified with 1 DIVERGED. `FUN_0069d0be` flipped DIVERGED →
  VERIFIED-IDENTICAL (63% oracle coverage). Zero new divergences, zero
  comparator edits. Note: the outbox estimate "≈122–123" counted the 3
  fallback-recovered FIST rows as new — they simply moved from
  fallback-verified to primary-verified; the honest net delta is +1.
- Gates: test_difftest (23), difftest_scale_test (6),
  difftest_recover_test (12), gameexe_corpus_test (12),
  gameexe_float_corpus_test (12), float_lift_test (6 groups),
  fist_recognizer_test (6 groups) — all OK; `make poc test runtime`
  green; `python3 tools/repo_guard.py tree` clean. No git writes, no
  boot, priv/ read-only, Blizzard bytes only under gitignored build/
  (all rerun artifacts under build/glm2-fist-recognizer/; the float
  lane's published artifacts untouched).
