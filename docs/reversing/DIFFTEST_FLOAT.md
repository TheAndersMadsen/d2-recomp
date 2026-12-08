# DIFFTEST_FLOAT — the lifter's float surface, fp80 semantics, golden tests

Status: float-complete for the implemented set (2026-10-08, wave 44
`glm2-float-lift`). The premise recorded in older notes — FLOAT/FLOAT2/
INT2FLOAT-class P-code ops trapping as CALLOTHER-class unknowns — no longer
holds: an empirical inventory (lift probes for every Ghidra float op at
every width, both x87 modes) found every float op lifting except one, and
that one (UINT2FLOAT into a 10-byte varnode in fp80 mode) is now
implemented. Machine-checked version: tests/glm_wave2/float_lift_test.py.

## Op support table

| P-code op | 4/8-byte (all modes) | 10-byte binary64 (default) | 10-byte fp80 / fp80-standalone |
|---|---|---|---|
| FLOAT_ADD/SUB/MULT/DIV | C float/double + x86 NaN rules (`d2r_farith32/64`) | `d2r_f80_to_d`/`d2r_d_to_f80` (53-bit PC approx) | exact `d2r_x87_{add,sub,mul,div}_x`, guest PC/RC |
| FLOAT_NEG/ABS, FLOAT_SQRT | C ops/`sqrt` + NaN rules | double approx | exact; sign-bit ops keep NaN payloads; `d2r_x87_sqrt_x` |
| FLOAT_CEIL/FLOOR | `ceil`, `floor` | double approx | exact `d2r_fp80_round_int` (RC up/down) |
| FLOAT_ROUND, ROUND | `round`; SSE widths honour MXCSR.RC (`d2r_sse_round`) | `d2r_x87_round` (guest RC, double) | exact `d2r_x87_rndint_x` (guest RC); image-backed FIST folds per LIFTER.md |
| FLOAT_NAN; FLOAT_EQUAL/NOTEQUAL/LESS/LESSEQUAL | `isnan`; C compares | double versions | exact `d2r_fp80_compare` (x87 total order, +0==-0; signaling choice from image bytes) |
| INT2FLOAT, UINT2FLOAT | `(t)int`, `(t)unsigned` | double approx | exact FILD-style: `d2r_x87_from_int`; UINT2FLOAT via exact inline u64->f80 pack (**NEW** — was the one static trap) |
| FLOAT2FLOAT | one `(t)` cast (single rounding) | double approx | exact `d2r_x87_from/to_f{32,64}_x` (guest RC, NaN payload narrowing, SNaN quieting + IE) |
| TRUNC | `d2r_trunc_f/d` | double | exact `d2r_x87_trunc_x`/`fist_x` (integer indefinite + IE edges) |
| CALLOTHER fscale | `d2r_fscale` (double) | double | exact `d2r_x87_fscale` |
| CALLOTHER f2xm1/fsin/fcos/fptan/fpatan/log2 | libm double | libm double | libm double — no fp80 transcendental primitives; documented gap |

Traps are kept for genuinely unsupported mixes: e.g. a 10-byte FLOAT_SQRT
narrowing straight to 4 bytes in fp80 mode still lifts to
`d2r_trap("fp80-unsupported-operation")` (asserted by the golden test's
trap-keeper binary), as do the FIST/FISTTP dataflow guards.

## Modes and the standalone preamble

`FuncLifter(..., x87=...)` / CLI `--x87` accept `binary64` (default),
`fp80` (includes `d2r/fp80.h`; links `runtime/src/fp80.o`), and now
`fp80-standalone`: same exact fp80 semantics, but `emit_tu` prepends a
generated support preamble so the TU links with only cpu.o +
address_space.o — the difftest-harness/corpus link set. The preamble is
EXTRACTED at emit time from the live runtime sources: types mirrored from
`d2r/fp80.h` (guard substrings fail the lift loudly if the header drifts),
the `D2R_X87_REG_*` macros and referenced `static inline` helpers verbatim
from the header, and every needed `fp80.c` definition verbatim as `static`
(call closure over the final generated text, so nothing unused — clean at
`-Wall -Wextra -Werror`). No semantics are re-typed in the generator; the
golden test's dual-mode runs are the drift detector.

## Precision policy

This host is aarch64, where C `long double` is 128-bit quad — NOT x87
80-bit — so emitted float code never touches host long double or the host
FPU. The exact path is pure integer software (`uint64_t` /
`unsigned __int128`): bit-exact 80-bit pack/unpack, one rounding step per
operation with round-to-nearest-even and the guest's FPUCW PC/RC — the
fp80.c semantics, verbatim. Cost: the software path is slower than the
host-double approximation (bounded but unmeasured here; FP80.md records
the same for the runtime suite). Whole-game builds are unaffected: the
default remains binary64; both fp80 modes are opt-in.

## Golden results (tests/glm_wave2/float_lift_test.py)

83 authored cases through the real pipeline (tiny P-code JSON fixtures ->
FuncLifter -> emitted C11 -> `gcc`/`clang -Wall -Wextra -Werror -O1` ->
run -> register bytes vs golden literals): PC53-vs-PC64 rounding edges
(ties-to-even), the extended exponent range, subnormal/infinity load and
narrow, NaN payloads, all four guest RCs, narrowing ties (1+2^-53,
1+2^-24), integer indefinite edges (16/32/64-bit), masked exception bytes
(IE/ZE sticky), ±0 equality, fscale, guest-written FPUCW. Output:

```
PASS  fp80_gcc: fp80: all 83 float golden checks PASS
PASS  fp80_clang: fp80: all 83 float golden checks PASS
PASS  fp80-standalone_gcc: fp80-standalone: all 83 float golden checks PASS
PASS  fp80-standalone_clang: fp80-standalone: all 83 float golden checks PASS
PASS  cli(gcc): fp80-standalone lift+syntax-check OK
PASS  trap(gcc): unsupported mix still traps: fp80-unsupported-operation
```

Standalone and linked-fp80 binaries satisfy the identical literal
expectations — the preamble is bit-equivalent to the runtime suite.

## What this unlocks

Float-using D2 functions are now liftable corpus candidates without any
harness change: a driver that lifts with `x87="fp80-standalone"` compiles
and runs against the existing difftest link set. The natural consumer is
the gameexe-corpus lane (its selection currently rejects float-hinted
leaves); see docs/reversing/GAMEEXE_CORPUS.md and the proposals in
docs/fleet/outbox/glm2-float-lift.md. Limits restated: no transcendentals
in exact mode, masked sticky exception bits only, binary64-imaged constant
— superseded 2026-10-08 (glm2-sw-exact): the bridge now surfaces the
reference-scoped set {IE, ZE} only; the reference fnstsw shows no DE/PE/
OE/UE and no IE on any corpus op (rule table: docs/fleet/SW_EXACT.md)
loads, and hardware-x87 flag behaviour remains unverified by construction.
