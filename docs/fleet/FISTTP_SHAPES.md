# FISTTP_SHAPES — the fp80 integer-store conversion frontier, closed (wave 44)

Lane: `glm2-fisttp-shapes`, brief NEXT from outbox/glm2-fist-recognizer.md:
"FISTTP stack-rotation shapes (dataflow beyond direct ST0) are the remaining
fp80 conversion frontier."

## Characterization (measured, not inferred)

* **Game.exe 1.14d contains zero FISTTP instructions.** Whole-binary Ghidra
  12.1.4 census (all 13,048 functions; `build/glm2-fisttp/census/`): 16 x87
  integer-store sites, all FISTP, in 10 functions; 4 of the 16 are the
  float-corpus rows. The wave18/19 FISTTP direct template is complete for
  the shape Ghidra emits (frozen wave19 decode: direct `TRUNC ST0` + STORE
  + 7 pop COPYs) — RC-independent, C1 cleared, integer-indefinite + IE.
* **FXCH rotation before a store needs no new machinery**: Ghidra
  materializes `fxch st(i)` as three plain register COPYs in their own
  instruction (`build/glm2-fisttp/decode_fxch.py` + frozen decode JSON);
  the following FISTTP/FISTP still reads ST0. Probed through the real
  lifter: fxch-rotation, FLD m32/m64 mixed-precision chains and all widths
  lift with faithful semantics.
* **The real frontier was FISTP: the rotating ROUND scratch.** Lifting the
  10 census functions in fp80 mode trapped `fp80-unrecognized-FIST-dataflow`
  on the four multi-FISTP bodies — FUN_00605080 (4 sites), FUN_00679190,
  FUN_00679250, FUN_0067a140 (2 each). Ghidra reuses ONE conversion-scratch
  unique (e.g. `unique:0xaea00`) for every FISTP body in a function; the old
  single-use temporary rule rejected any fold once the unique appeared
  outside its own pair — every 2+-site function trapped or fell back to
  `rndint_x + trunc_x`.

## Fix (tools/recomp/pcodelift.py, fp80 conversion area, surgical)

`x87_fist_pair` now checks only the endpoint pair (image-backed FIST bytes
of the pair's own instruction via an optional-op `x87_encoding`,
same-instruction ROUND→TRUNC, private 10-byte unique, encoded width); new
`x87_fist_scratch` audits the temporary whole-function: every use/write must
be an endpoint of a validated same-instruction pair, counts must match,
nothing touches it between endpoints. k=1 is exactly the old single-use
rule; k>1 is Ghidra's rotating scratch — safe because each pair lives wholly
inside one instruction and lifted instructions execute atomically. Fold
sites gate on the audit; unprovable shapes keep both traps. binary64
emission untouched. Result: 10/10 census FISTP functions lift, every site
folding to `d2r_x87_fist_x` (was 6/10 with 4 traps).

## Goldens (tests/glm_wave2/fisttp_shapes_test.py, new)

12 compiled+run cases × fp80/fp80-standalone × gcc/clang through the real
pipeline, + 5 static cases + compiled trap keeper + scan unit checks:
rotating scratch 2-site/4-site FISTP m32 (the FUN_00605080 twin) with
per-site RN values and TOP per pop; qword twins (exact; −2^64 →
0x8000000000000000 + IE); word twin (300.5 tie → 300 + PE; overflow →
0x8000 + IE); FXCH ST3/ST1 then FISTTP m32/m16/m64 (stores pre-FXCH ST(i)
truncated, rotated-out value verified at its new slot, TOP moves by the pop
only, C1 cleared, PE on fractional truncation); FLD m32/m64 → FLOAT2FLOAT →
FISTTP chains; RC independence (FISTTP of 3.875 with RC=round-up stores 3);
NaN → 0x80000000 + IE; fxch-before-FISTP fold regression; trap keepers
(observable scratch temporary, broken sibling pair on the shared scratch,
FISTTP ST1 source, FISTTP ROUND step — wave19 contracts). All green:
`12 golden + 5 static cases; 5 pass, 0 fail` in both modes.

## Precision policy (unchanged) and corpus before/after

Pure integer software fp80 (never the host FPU): folds emit `d2r_x87_fist_x`
(guest FPUCW RC, one rounding step, integer-indefinite + sticky IE per
width, invalid conversions suppress newly generated PE/C1); FISTTP emits
`d2r_x87_trunc_x` (RC ignored, C1 cleared); ledger policy per
docs/fleet/SW_EXACT.md. Corpus rerun (documented flow, unique dirs
`build/glm2-fisttp/corpus-rerun/`): run1 (fp80-standalone primary) **23/26
pass outright, 0 lift-traps, 0 fails** — all five FIST-family/fnstsw rows
outright; the 3 UNTRIAGED-LIVENESS rows are pre-existing comparator policy.
run2 (`--only-failed --merge`): empty selection. 5-module roll-up: **119/128
VERIFIED-IDENTICAL, 0 DIVERGED** — same as published (no multi-FISTP corpus
row), so this lane's delta is frontier closure, not corpus count.

## What remains
The six non-leaf census functions cannot enter the leaf-only difftest flow;
their verification is golden-grade (the 4-site fixture is the shape twin of
the four multi-site bodies among them); callee-stubbed corpus widening would
make them oracle-graded. FBSTP/FBLD (BCD) stay outside the fp80 conversion
area. "Zero lift-traps on FISTTP rows" holds trivially (no FISTTP exists);
the meaningful number is zero FIST traps across all 16 binary sites' shapes.
