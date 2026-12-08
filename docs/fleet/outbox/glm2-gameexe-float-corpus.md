# outbox — glm2-gameexe-float-corpus (wave 44)

FILES:
- tools/recomp/difftest/scale.py (edit right: `select` gained
  `--float-count N` — reserved slots for float-hinted leaves, banded like
  the rest, remainder from the non-float pool as control rows — and
  `--exclude FILE(s)` so a new corpus never double-counts an earlier one;
  banding refactored into `_band_pick`, default behaviour byte-identical,
  both existing select gate tests green unchanged)
- tests/glm_wave2/gameexe_float_corpus_test.py (new, owned, 12 fast tests:
  float-reservation selection incl. determinism/exclusion/defaults; the
  run driver's private lifter variant — per-function x87 mode choice,
  context.py surface re-export, fp80 preamble markers, -Werror compile on
  the cpu.o+address_space.o link set; SKIP-not-fail corpus artifact checks;
  also hosts `write_wrapper`, the tracked source of the gitignored run
  driver build/glm2-gameexe-float/pcodelift_fp80.py)
- docs/reversing/GAMEEXE_FLOAT_CORPUS.md (new, owned, exactly 110 lines)
- docs/fleet/status/glm2-gameexe-float-corpus.md, this outbox (owned)
- (non-tracked) build/glm2-gameexe-float/** — census selection, 4 batched
  filtered exports, prepared gameexe114dfloat module, run1 + fallback-run2
  reports, corpus_tables.md; Ghidra project /tmp/opencode/ghidra-keep/
  floatcorpus removed at lane close

VERIFY:
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in ~1.4s — OK
- python3 tests/glm_wave2/difftest_scale_test.py
  -> Ran 6 tests in 0.007s — OK
- python3 tests/glm_wave2/difftest_recover_test.py
  -> Ran 12 tests in 0.008s — OK
- python3 tests/glm_wave2/gameexe_corpus_test.py
  -> Ran 12 tests in 0.011s — OK
- python3 tests/glm_wave2/gameexe_float_corpus_test.py
  -> Ran 12 tests in 0.1s — OK (12 pass, 0 skip)
- python3 tools/repo_guard.py tree -> clean
- corpus headline (scale.py report, 5-module roll-up):
  | gameexe114dfloat | 22 | 3 | 1 | 0 | 0 | 26 |
  | **total (5 sections)** | **118** | **7** | **1** | **1** | **1** | **128** |
  my section: 26 fns / 4 seeds / 22 VERIFIED-IDENTICAL / 3
  UNTRIAGED-LIVENESS (controls) / 1 DIVERGED (reduced) / 0 lift-traps;
  float-op rows 11/12 verified (92%), controls 11/14 (79%); fp80-standalone
  primary 7/12 outright, fallback recovered 4.
- make poc test runtime -> green (Python-only lane, scale.py touched only)

STATUS: done. The float-hinted corpus is verified: the exact software-fp80
path agrees bit-for-bit with the Unicorn reference on every float-op seed
that passed (no precision mismatch found in arithmetic); the two real
failures are (a) x87 status-word modelling (fnstsw sticky/TOP bits — exact
path exposes what the binary64 approx masked) and (b) one fistp
integer-indefinite edge (ST0 = +2^1041: oracle 0x80000000 vs lifted fold
0xFFFFFFFF), unreachable in both modes today (fp80 FIST dataflow
recognizer rejects the body; binary64 fold lacks the out-of-range rule).
The one DIVERGED row is honest — comparators untouched, minimal reduction
in the doc (op, pc, seed set, input bits, both stored values).

PROPOSALS:
1. tools/recomp/pcodelift.py (float-lift lane): teach the fp80-mode FIST
   dataflow recognizer the ROUND→stack-pop-shuffle→TRUNC shape these 4
   monolith bodies use (`fp80-unrecognized-FIST-dataflow`), and consider
   the integer-indefinite rule for the binary64 FIST fold (it exists in the
   fp80 fist_x path). Both are verified-liftable with the oracle.
2. runtime fp80 lane: `d2r_x87_sw_exact` sticky/TOP divergence vs fnstsw
   (0x…3002 DE set, TOP-bit diffs) — DT-010's exact-mode twin; the binary64
   `d2r_x87_sw` agreed on all seeds, so exactness is the exposure.
3. gameexe-corpus lane (sibling): adopt `--float-count`/`--exclude` in the
   canonical corpus recipe when widening beyond 24 (no double-counting).
4. scale.py report (difftest-recover owners, cosmetic): a `has_float`
   column in the per-function table would make float/control splits
   readable straight from corpus_tables.md.

NEXT: (a) after float-lift lands proposal 1, re-run this corpus — the 4
FIST rows should verify in fp80-standalone outright (5-section roll-up
moves to ~122/128); (b) widen with the remaining ~2,000 census leaves via
`--exclude` chaining; (c) non-leaf float coverage via chain selectors once
adapter coverage catches up.
