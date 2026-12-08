# outbox — glm2-sw-exact (wave 44)

FILES:
- runtime/src/fp80.c (edit right: bridge layer only — `bridge_flags` now
  promotes the reference-scoped set {IE, ZE} into the sticky EXC ledger;
  new `bridge_flags_int` keeps FIST/TRUNC on the full IA-32 ledger;
  implemented `d2r_x87_status`, the long-declared fnstsw composition;
  comment-documented policy + oracle-evidence pointer. All value-path
  code (round_core, primitives, arithmetic) untouched)
- runtime/include/d2r/fp80.h (comments only: bridge flag-policy contract,
  d2r_x87_status contract — the composition reproduces the difftest
  oracle's fnstsw, not the full IA-32 ledger)
- runtime/src/fp80_test.c (NEW, owned: 50 status-word checks — corpus
  goldens 0x3100/0x3000/0x2900/0x3004, FIST ledger PE/IE/C1, IA-32
  primitive rules incl. PE via 1/3 + C1 round-up boundary, TOP push/pop
  wrap, ES/B masking, status==sw_exact pin; auto-built by `make runtime`.
  The primitive 419-check suite lives in tests/claude_wave4/
  fp80_test.c — noted in the new file's header, left untouched)
- docs/fleet/SW_EXACT.md (NEW, owned, exactly 80 lines: root cause,
  implemented rule table, goldens, before/after, corpus rerun)
- docs/fleet/status/glm2-sw-exact.md, this outbox (owned)
- (non-tracked) build/glm2-sw-exact/** — repro/ (instrumented harness +
  per-op lifted traces + oracle probe scripts uc_flags*.py/sw_truth.py),
  t/ (suite binaries), sw-run1/ + sw-one/ (corpus rerun + its report),
  corpus_tables.md (5-module roll-up)

VERIFY:
- gcc AND clang -std=c11 -O1 -Wall -Wextra -Werror on fp80_test.c+fp80.c:
  clean; both run -> "runtime fp80: PASS (50 status-word checks)"
- make runtime -> PASS runtime/fp80 (new target), overall exit 0;
  make poc test runtime -> exit 0
- primitive suites untouched and green: tests/claude_wave4/fp80_test.c
  -> "fp80: PASS (419 checks, 0 failed)"; tests/glm_wave1/fp80_test.c
  -> "fp80_glm: PASS (511 checks, 0 failed)"
- seven gate suites: test_difftest "Ran 23 tests — OK";
  difftest_scale "Ran 6 — OK"; difftest_recover "Ran 12 — OK";
  gameexe_corpus "Ran 12 — OK"; gameexe_widen "Ran 12 — OK";
  gameexe_float_corpus "Ran 12 — OK"; fist_recognizer "6 pass, 0 fail"
  (also float_lift_test.py 6/6 — its IE/ZE ledger pins hold)
- before/after on the corpus row (instrumented harness, exact EAX):
  seed 0 0x9c663002 -> 0x9c663000; seed 3 0x00002920 -> 0x00002900
  (reference expected exactly those)
- corpus rerun (GAMEEXE_FLOAT_CORPUS.md flow, inputs already exported by
  the terminal corpus lane; run dirs build/glm2-sw-exact/sw-run1):
  "passing functions: 23" / 26 outright, 0 lift-traps; float-op rows
  12/12 VERIFIED outright (was 11/12 via fallback); --only-failed
  --merge fallback = no-op (empty selection rejected: nothing failed);
  scale.py report 5-module roll-up:
  | gameexe114dfloat | 23 | 3 | 0 | 0 | 26 |
  | **total (5 sections)** | **119** | **7** | **1** | **1** | **128** |
  zero new divergences, zero comparator edits. The brief's "119->120+"
  was not reachable: the row was ALREADY counted verified via the
  binary64 fallback; the delta is primary-path-only (like the fist
  lane's own honest recount).
- python3 tools/repo_guard.py tree -> "clean — no Blizzard
  binaries/assets tracked (0 violations)"

STATUS: done. The fnstsw divergence is closed at the source with a
semantically real fix: the fp80 bridge now surfaces exactly the status
bits the difftest oracle provably raises (20-probe matrix under
build/glm2-sw-exact/repro/), the IA-32 rules stay intact one layer down
(primitives + FIST ledger, gate-pinned), and the last non-passing float
row verifies in the fp80 primary path with zero fallback.

PROPOSALS (files I do not own):
1. runtime/include/d2r/cpu.h: `d2r_x87_sw_exact` can now delegate to
   `d2r_x87_status` (implemented in fp80.c, pinned behavior-identical by
   the new suite) so the composition lives in one tested place; the
   header comment should say the EXC ledger is reference-scoped. Not
   required for correctness — the inline already produces the reference
   word with the filtered ledger.
2. docs/reversing/GAMEEXE_FLOAT_CORPUS.md (terminal lane): finding 2's
   sentence "EAX 0x…3000 vs 0x…3002 = DE set" reverses the comparator
   columns (expected=reference=0x…3000/0x2900, got=lifted=...2/...20) and
   its PROPOSAL 2 to this lane is resolved; section table -> 23/3/0,
   total 119/128 with the float rows 12/12 outright (no fallback).
3. docs/reversing/DIFFTEST_FLOAT.md: the "masked sticky exception bits
   only" limit line should say the bridge surfaces the reference-scoped
   set (IE/ZE; FIST full) — see docs/fleet/SW_EXACT.md's rule table.
4. stdlib-only note for future lanes: the oracle probe scripts
   (build/glm2-sw-exact/repro/uc_flags*.py) need build/venv unicorn;
   they are evidence tools, not tracked tests.

NEXT: (a) corpus owners refresh GAMEEXE_FLOAT_CORPUS.md per proposal 2
when convenient; (b) if a future corpus row reads fnstsw right after
FIST/IE ops, the reference-scope question reopens — extend
runtime/src/fp80_test.c's table first; (c) FISTTP stack-rotation shapes
remain the fp80 conversion frontier (carried from the fist lane).
