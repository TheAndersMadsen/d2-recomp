# status — glm2-float-lift (wave 44)

Lane: bridge pcodelift's float surface to the shipped fp80 runtime
semantics (LIFTER.md-era "float ops trapped as CALLOTHER-class unknowns"
gap). Landed, all green.

## What the empirical inventory actually found

The recorded gap was stale: lifting probes for every Ghidra float P-code
op at every width (4/8/10-byte, both x87 modes, build/glm2-float-lift/
probe_float_ops.py) showed the tree already lifts the whole float family —
the waves 10–19 fp80 work had covered it. Exactly one genuine static trap
remained: `UINT2FLOAT` into a 10-byte varnode in fp80 mode
(`fp80-unsupported-result-conversion`), because the fp80 INT2FLOAT path
only handled signed inputs. Implemented: exact zero-extended u64->f80
construction inline (FILD-exact at every width, clears C1, no guest PC
rounding), valid in both fp80 modes.

## New: fp80-standalone emission mode

`--x87 fp80-standalone` / `FuncLifter(x87="fp80-standalone")` emits the
same exact fp80 code plus a generated support preamble, so the TU links
with only cpu.o + address_space.o (the difftest harness / corpus link set)
instead of requiring `runtime/src/fp80.o`. The preamble is extracted at
emit time from the live runtime files (fp80.c definitions verbatim as
`static` in call-closure order; fp80.h macros and static inlines verbatim;
types template guarded by substrings that fail the lift if fp80.h
drifts). Nothing is re-typed; the dual-mode golden runs are the drift
detector. pcodelift.py is the only non-owned file touched.

## Precision policy (documented in docs/reversing/DIFFTEST_FLOAT.md)

Host is aarch64: `long double` = 128-bit quad, not x87. Emitted float code
uses no host long double/FPU — pure integer fp80 semantics (bit-exact
pack/unpack, round-to-nearest-even, guest FPUCW PC/RC), identical to the
tested runtime/src/fp80.c. Cost: slower than the host-double path,
unmeasured (same standing caveat as FP80.md). Default emission stays
binary64; whole-game builds unaffected.

## Golden tests (owned, new)

tests/glm_wave2/float_lift_test.py: 83 authored P-code JSON fixture cases
through the real pipeline (lift -> compile `gcc`+`clang`
`-Wall -Wextra -Werror -O1` -> run -> compare register bytes to golden
literals), covering PC53/PC64 rounding edges, extended exponent range,
subnormals, infinities, NaN payload quieting/preservation, all four guest
RCs, narrowing ties, integer indefinite edges, sticky IE/ZE bytes, ±0,
fscale, guest-written FPUCW, CLI lifting, and a trap keeper (unsupported
mix still traps). Standalone and linked-fp80 binaries must satisfy the
identical literals — they do.

## Verification (all green)

- tests/glm_wave2/float_lift_test.py → 6 pass, 0 fail (4 binary runs x 83
  checks + CLI + trap keeper)
- tools/recomp/difftest/test_difftest.py → Ran 23 tests — OK
- tests/glm_wave2/difftest_scale_test.py → rc=0
- tests/glm_wave2/difftest_recover_test.py → rc=0
- tests/glm_wave2/gameexe_corpus_test.py → rc=0
- make poc test runtime → rc=0
- python3 tools/repo_guard.py tree → clean
- (shared-code safety) test_pcodelift.py → PASS (178 cases + 6 trap
  binaries + fib); test_pcodelift_fp80.py → 463/463; difftest repros.py →
  18/18
