# outbox — glm2-fisttp-shapes (wave 44)

FILES:
- tools/recomp/pcodelift.py (edit right: fp80 conversion area only — the
  FIST fold validator split: `x87_fist_pair` is now the endpoint check with
  per-instruction image bytes (`x87_encoding(op)`), new `x87_fist_scratch`
  whole-function audit accepts Ghidra's rotating conversion-scratch unique
  across a function's FISTP bodies (k sequential same-instruction
  ROUND→TRUNC pairs), `x87_fist_foldable` + the TRUNC-side gate decide the
  fold; both trap reasons kept; binary64 byte-identical)
- tests/glm_wave2/fisttp_shapes_test.py (new, owned: 12 compiled+run golden
  cases in both fp80 modes × gcc/clang — rotating-scratch FISTP 2/4-site
  m32 + qword exact/−2^64-indefinite + word PE/IE twins, FXCH ST3/ST1
  rotation before FISTTP m32/m16/m64, FLD m32/m64→FLOAT2FLOAT→FISTTP mixed
  chains, RC independence, NaN indefinite, fxch-then-FISTP fold regression;
  5 static cases incl. wave19 FISTTP trap contracts; compiled trap keeper;
  scratch-audit unit checks)
- docs/fleet/FISTTP_SHAPES.md (80 lines), docs/fleet/status/
  glm2-fisttp-shapes.md, this outbox (owned)
- (non-tracked) build/glm2-fisttp/**: whole-binary FISTTP census (Ghidra
  project fisttp-census, throwaway left in /tmp/opencode/ghidra-keep for
  reuse), frozen decode JSONs (fxch/FISTTP shapes), census p-code exports
  of all 10 FISTP functions, lift probes, golden runs, corpus rerun
  (float-run1 + roll-up)

VERIFY:
- python3 tests/glm_wave2/fisttp_shapes_test.py -> 12 golden + 5 static
  cases; PASS fp80_gcc / fp80_clang / fp80-standalone_gcc /
  fp80-standalone_clang (all 12 cases each), trap keeper, scan units;
  5 pass, 0 fail
- python3 tests/glm_wave2/fist_recognizer_test.py -> 15 golden cases PASS
  all four mode/compiler combos; 6 pass, 0 fail (sibling suite green)
- python3 tools/recomp/difftest/test_difftest.py -> Ran 23 tests — OK
- python3 tests/glm_wave2/difftest_scale_test.py   -> Ran 6 tests — OK
- python3 tests/glm_wave2/difftest_recover_test.py -> Ran 12 tests — OK
- python3 tests/glm_wave2/gameexe_corpus_test.py   -> Ran 12 tests — OK
- python3 tests/glm_wave2/gameexe_widen_test.py    -> Ran 12 tests — OK
- python3 tests/glm_wave2/gameexe_float_corpus_test.py -> Ran 12 tests — OK
- python3 tests/glm_wave2/float_lift_test.py -> 6 groups pass (83 cases)
- make poc test runtime -> green (poc self-test; test 24 tests OK; runtime
  modules PASS incl. wavfile/winshim)
- python3 tools/repo_guard.py tree -> clean (0 violations)
- corpus rerun (documented flow, my dirs): run1 fp80-standalone primary
  23 pass / 3 untriaged-liveness / 0 lift-trap / 0 fail; run2 merge no-op
  (empty selection). scale.py 5-module roll-up:
  | gameexe114dfloat | 23 | 3 | 0 | 0 | 26 |
  | **total (5 sections)** | **119** | **7** | **1** | **1** | **128** |
  — identical to the published roll-up: the 26-fn corpus has no
  multi-FISTP row, so the count could not move; the closed frontier is
  prospective (16/16 FIST sites in the binary now lift folded; the four
  previously-trapping multi-FISTP bodies lift clean).

STATUS: done. FISTTP characterization: zero FISTTP instructions exist in
1.14d; the direct + fxch-rotation + mixed-precision-chain shapes are proven
complete (frozen decodes + probes + goldens). The actual frontier — Ghidra's
rotating FISTP ROUND scratch — is closed by the scratch audit with the trap
path intact.

PROPOSALS:
1. tools/recomp/test_pcodelift_fp80.py (w19 lane): `sticky_PE_C1_replaced`
   pins arithmetic PE stickiness that the sw-exact bridge intentionally
   filters (bridge_flags keeps {IE, ZE} only; docs/fleet/SW_EXACT.md). The
   sample now fails at O0 and O1/UBSan; reproduced identically with the
   frozen pre-change lifter (build/codex-x87-acceptance/precheck-snap-*),
   so it predates this lane. Either re-pin the sample to the reference-
   scoped ledger or move the PE assertion to a FIST-store case (stores keep
   the full ledger).
2. docs/reversing/LIFTER.md (float-lift lane owner): the FIST fold
   description still says "private, single-use unique temporary" — it is
   now "endpoint pair + whole-function scratch audit (rotating scratch
   allowed)"; see docs/fleet/FISTTP_SHAPES.md.
3. docs/reversing/GAMEEXE_FLOAT_CORPUS.md (float-corpus lane): when next
   touched, note that corpus reruns reuse the frozen float_b*_pcode.json
   exports (my rerun did; lifter-only delta) and that a callee-stubbed
   widening could oracle-verify the six non-leaf census FISTP functions
   (FUN_00605080, FUN_00605f00, FUN_0061bce0, FUN_00679190, FUN_00679250,
   FUN_0067a140) that goldens now cover.
4. Ghidra census project `/tmp/opencode/ghidra-keep/fisttp-census` (fully
   analyzed Game.exe) was removed at lane close (census + p-code exports
   are frozen under build/glm2-fisttp/census/); a fresh full-analysis
   export costs ~95 s via run_headless.sh -k if ever needed again.

NEXT: (a) resolve the w19 sticky_PE pin (proposal 1) so the x87 acceptance
suite is green again end-to-end; (b) callee-stubbing in the difftest flow
would upgrade the six non-leaf census FISTP functions from golden-grade to
oracle-grade and is the only way a corpus count can move on this frontier;
(c) the fp80 conversion area has no known remaining traps on any
instruction shape Ghidra emits for FIST/FISTTP in this binary.
