# status — glm2-fisttp-shapes (wave 44)

Lane: close the FISTTP stack-rotation conversion frontier (the
fist-recognizer lane's NEXT): characterize the FISTTP/FISTP shapes the fp80
path mishandles or traps, fix them in the fp80 conversion area, pin with
goldens, rerun the float corpus.

State: done.

- Characterization (all under `build/glm2-fisttp/`, gitignored): a
  whole-binary Ghidra 12.1.4 census of Game.exe 1.14d finds **zero FISTTP
  instructions** — 16 x87 integer-store sites, all FISTP, in 10 functions
  (4 are the float-corpus rows). Fresh decodes show Ghidra lowers
  `fxch st(i)` to three plain register COPYs (so "FISTTP with ST(0)
  rotation via fxch" already reads ST0 at the store) and FISTTP itself as
  direct `TRUNC ST0` + STORE + 7 pop COPYs — the wave18/19 direct template
  handles every observed FISTTP shape. The REAL trap source was FISTP:
  lifting the 10 census functions in fp80 mode trapped
  `fp80-unrecognized-FIST-dataflow` on all four multi-FISTP bodies
  (FUN_00605080 ×4, FUN_00679190/00679250/0067a140 ×2) because Ghidra
  rotates ONE conversion-scratch unique offset through every FISTP body of
  a function and the single-use temporary rule rejected any shared unique.
- `tools/recomp/pcodelift.py` (owned, fp80 conversion area, surgical):
  fold validation split into `x87_fist_pair` (endpoint pair only; the
  encoding now reads the pair's own instruction via optional-op
  `x87_encoding`) + new whole-function `x87_fist_scratch` audit: every
  use/write of the ROUND temporary must be an endpoint of a validated
  same-instruction pair, counts must match, nothing touches it between
  endpoints. k=1 ≡ the old single-use rule; k>1 accepts the rotating
  scratch (each pair lives wholly inside one instruction; lifted
  instructions execute atomically). New `x87_fist_foldable` gates the ROUND
  fold; the TRUNC-side fold gates on the same audit. Both trap reasons are
  kept for unprovable shapes; binary64 untouched. 10/10 census FISTP
  functions now lift with every site folding to `d2r_x87_fist_x` (was 6/10).
- `tests/glm_wave2/fisttp_shapes_test.py` (owned, new): 12 compiled+run
  golden cases × fp80/fp80-standalone × gcc/clang through the real pipeline
  (rotating scratch 2/4-site FISTP m32, qword exact/indefinite twins, word
  PE/IE twin, FXCH ST3/ST1 + FISTTP m32/m16/m64 rotation, FLD m32/m64 →
  FLOAT2FLOAT → FISTTP chains, RC independence, NaN indefinite, fxch-then-
  FISTP fold regression) + 5 static trap/regression cases + compiled trap
  keeper + scan unit checks. 5/5 check groups pass in both modes.
- Corpus rerun (documented flow, `build/glm2-fisttp/corpus-rerun/`): run1
  fp80-standalone primary **23/26 outright, 0 lift-traps, 0 fails** (3
  UNTRIAGED-LIVENESS comparator controls unchanged); fallback merge run is
  an empty no-op; 5-module roll-up **119/128 VERIFIED-IDENTICAL, 0
  DIVERGED** — matches the published roll-up (the corpus has no multi-FISTP
  row); the lane's delta is frontier closure for future rows (16/16 binary
  FIST sites' shapes now lift folded), not a corpus count change.

Honesty notes: the six non-leaf census functions cannot enter the leaf-only
difftest flow (the multi-site bodies among them are golden-verified via
their shape twin, not oracle-verified); FISTTP "zero lift-traps" holds
trivially because no FISTTP exists in the binary; the wave19 acceptance
suite (`tools/recomp/test_pcodelift_fp80.py`, not one of the seven gates)
has one PRE-EXISTING failure (`sticky_PE_C1_replaced` expects arithmetic PE
to stick; the sw-exact bridge now filters arith PE to {IE, ZE}) —
reproduced identically with the frozen pre-change lifter snapshot, so it is
not from this lane; PROPOSAL filed in the outbox.
