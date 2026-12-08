# status — glm2-sw-exact (wave 44)

Lane: runtime fp80 lane succession (terminal) — make `d2r_x87_sw_exact`
match the reference fnstsw so the float corpus's last non-passing row
(`FUN_00604fe0`, sticky/TOP composition, DT-010 class) verifies in the
fp80 primary path. Acceptance was a float corpus rerun.

State: done.

- Root cause reproduced with an instrumented harness over the corpus's
  own lifted TU + seeds (build/glm2-sw-exact/repro/): the lifted bits were
  SPURIOUS, not missing (comparator columns read backwards in the prior
  docs): seed 0 EAX 0x9c663002 vs reference 0x9c663000 (DE set by fp80's
  subnormal m64 FLD widen), seed 3 0x2920 vs 0x2900 (PE set by an inexact
  faddp). An oracle probe matrix (Unicorn 2.1.4, the corpus ground truth)
  shows the reference fnstsw surfaces no DE/PE/OE/UE and no IE on any op
  it implements; divide-by-zero alone sets ZE; C0..C3/TOP are tracked.
- Fix (runtime/src/fp80.c, runtime/include/d2r/fp80.h — owned): the
  arithmetic/load/store/compare/sqrt/round/fscale bridges promote only
  IE and ZE into the sticky EXC ledger (reference-scoped surface); FIST/
  TRUNC keep the full IA-32 ledger (fist_recognizer gate pins PE/IE/C1);
  primitives (d2r_fp80_*) keep the full flag set, all 419 baseline +
  511 policy checks green; fp80.c gained `d2r_x87_status`, the long-
  declared composition body (behavior-identical to the cpu.h inline,
  pinned equal). Value semantics untouched.
- New suite runtime/src/fp80_test.c (50 status-word checks; auto-built by
  `make runtime`, gcc/clang -Wall -Wextra -Werror clean) — corpus words,
  ledger rules, IA-32 primitive rules, TOP push/pop, ES/B masking.
- Corpus rerun (documented flow, own dirs build/glm2-sw-exact/sw-run1):
  23/26 pass outright; float-op rows 12/12 verified (FUN_00604fe0 4/4
  seeds, was the one fail); fallback no-op; roll-up 119/128 verified,
  0 DIVERGED, zero new divergences, zero comparator edits. Full evidence:
  docs/fleet/SW_EXACT.md.
- Gates: test_difftest 23 OK, difftest_scale 6 OK, difftest_recover 12 OK,
  gameexe_corpus 12 OK, gameexe_widen 12 OK, gameexe_float_corpus 12 OK,
  fist_recognizer 6/6; float_lift 6/6; make poc test runtime green;
  repo_guard tree clean (0 violations).
