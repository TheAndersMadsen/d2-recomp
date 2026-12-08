# outbox — glm2-float-lift (wave 44)

FILES:
- tools/recomp/pcodelift.py (edit right; 3 changes: (1) accepted
  `x87="fp80-standalone"` / CLI `--x87 fp80-standalone` — internally sets
  x87="fp80" + a standalone flag, so all fp80 emission paths are unchanged;
  (2) UINT2FLOAT into a 10-byte varnode in fp80 mode now emits an exact
  inline u64->f80 (was a static trap `fp80-unsupported-result-conversion`);
  (3) `fp80_standalone_preamble()` extraction + emit_tu wiring: generated
  self-contained fp80 support (fp80.c definitions verbatim as static,
  fp80.h macros/inlines verbatim, guarded types template) so a TU links
  without runtime/src/fp80.o; plus a `re` import)
- tests/glm_wave2/float_lift_test.py (new, owned)
- docs/reversing/DIFFTEST_FLOAT.md (new, owned; 89 lines)
- docs/fleet/status/glm2-float-lift.md, docs/fleet/outbox/glm2-float-lift.md (owned)
- (non-tracked) build/glm2-float-lift/{probe_float_ops.py,smoke1.py,
  smoke2.py,author_expectations.py,golden_*} — inventory probes, extractor
  smokes, and the Fraction reference model the golden literals came from

VERIFY:
- python3 tests/glm_wave2/float_lift_test.py
  → fixtures: 83 cases, ops: 166
    PASS  fp80_gcc: fp80: all 83 float golden checks PASS
    PASS  fp80_clang: fp80: all 83 float golden checks PASS
    PASS  fp80-standalone_gcc: fp80-standalone: all 83 float golden checks PASS
    PASS  fp80-standalone_clang: fp80-standalone: all 83 float golden checks PASS
    PASS  cli(gcc): fp80-standalone lift+syntax-check OK
    PASS  trap(gcc): unsupported mix still traps: fp80-unsupported-operation
    float golden: 6 pass, 0 fail
- python3 tools/recomp/difftest/test_difftest.py → Ran 23 tests — OK (rc=0)
- python3 tests/glm_wave2/difftest_scale_test.py → rc=0
- python3 tests/glm_wave2/difftest_recover_test.py → rc=0
- python3 tests/glm_wave2/gameexe_corpus_test.py → rc=0 (runs against the
  sibling's live scale.py/run.py; no edits on my side)
- make poc test runtime → rc=0 (winshim/socket/gdi/user32/... all PASS)
- python3 tools/repo_guard.py tree → clean (0 violations)
- shared-code safety (not in my gate, ran anyway):
  tools/recomp/test_pcodelift.py → PASS (178 semantic cases + 6 trap
  binaries + JSONL load + fib end-to-end);
  tools/recomp/test_pcodelift_fp80.py → supported=463 failed=0;
  tools/recomp/difftest/repros.py → 18 checked, 18 pass

STATUS: done for the implemented set. Every Ghidra float P-code op lifts
in both x87 modes (verified by probe + golden runs); the one static trap
(UINT2FLOAT -> 10B, fp80) is implemented; emitted fp80 code can now be
linked standalone. Transcendental CALLOTHERs (f2xm1/fsin/fcos/fptan/
fpatan/log2) intentionally remain libm-double in all modes — fp80 has no
transcendental primitives, and the trap path is kept for genuinely
unsupported mixes.

PROPOSALS (files I do not own):
1. tools/recomp/difftest/lifted.py or the corpus driver (sibling lane):
   lift float-hinted corpus leaves with `FuncLifter(...,
   x87="fp80-standalone")` and drop the "float hint" rejection in the
   gameexe-corpus selector — the emitted TUs now compile against the
   unchanged cpu.o+address_space.o link set. A/B option: keep binary64 for
   the corpus (fast path) and add fp80-standalone as a per-function
   escalation for functions where the oracle's x87 state matters.
2. docs/reversing/GAMEEXE_CORPUS.md (sibling): record the float lane as
   the enabler for a 4th selection band ("float-hinted leaves, exact
   fp80") in the corpus table.
3. docs/reversing/LIFTER.md (build owner): one paragraph under §Wave13
   noting the new `fp80-standalone` mode and DIFFTEST_FLOAT.md; also
   refresh the stale "float ops trapped as CALLOTHER-class unknowns" claim
   wherever it is still quoted (the empirical inventory found zero float
   traps pre-wave-44 except UINT2FLOAT->10B).
4. runtime/include/d2r/fp80.h (runtime owner): consider exporting
   `d2r_x87_from_u64(uint64_t)` so emitted UINT2FLOAT can call a named,
   unit-tested helper instead of the inline pack (my inline is byte-equal
   to it and covered by the golden tests; the helper would just be
   tidier). pcodelift would prefer it when present.

NEXT: the corpus lane adopting proposal 1 — it turns ~float-hinted leaves
into VERIFIED-IDENTICAL rows, which is the measurable payoff of this lane
(census of how many corpus candidates that unlocks is one scale.py run on
the sibling's side).
