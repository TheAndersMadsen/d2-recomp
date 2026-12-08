**Independent x87 verification — 2026-10-07**

The selected native floating bridge and emitter paths pass 411 supported
samples per build on Linux aarch64, with GCC 16.1.1 and Clang 22.1.8, at `-O0`
and `-O1` with UBSan. That is 1,644 supported sample executions. Eight explicit
approximation probes differ from their authored original-x87 expectations in
every build. These gaps are reported separately and are not counted as passes.
The fleet-wide `make poc test runtime` check fails in MPQ and USER32 tests.

Only `tools/recomp/test_x87_regressions.py` and this document were authored.
Runtime, lifter, existing tests, dispatch and build configuration were not
edited. No git writes, delegation, game input, full-game sweep, or
game-derived tracked artifacts were used. The supplied boot-slice counts
motivate verification; this suite does not validate those counts or establish
that every boot operation is supported.

**Method and coverage**

The stdlib-only Python driver authors synthetic P-code documents and invokes
the public production APIs `load_module`, `FuncLifter`, and `emit_tu`. It
compiles the emitted C with the actual `cpu.c` and `address_space.c` and calls
the resulting native functions directly. There is no runtime interpreter or
JIT, no reuse of existing tests' expected-value helpers, and no host
`long double` oracle. Expectations are literal binary64/extended fields,
authored integer rounding rows, or exact integer-times-power-of-two values.
Actual outputs are compared as raw little-endian bytes, including guards
around narrow register writes and unaligned, cross-page 10-byte stores.

The 23 emitted functions have zero static traps, unknown userop hooks, or
`d2r_x87_todo` calls. Coverage includes:

- 24 binary64-to-80-bit vectors, checked both through the public bridge and
  native `FLOAT2FLOAT` emission: signed zero, finite values, minimum and maximum
  binary64 subnormals, minimum normal, adjacent representable values, maximum
  finite, both infinities, quiet/signaling NaNs and payload/sign policy.
- 47 reverse bridge/emission vectors, including even/odd midpoint ties,
  values immediately above/below ties, significand carry, finite/infinity
  and subnormal/normal boundaries, half the minimum binary64 subnormal,
  extended exponent extremes, and discarded low NaN payload bits.
- Both emitted `ROUND` and `FLOAT_ROUND` on 16 inputs in all four FPUCW.RC
  modes. Opposing MXCSR.RC settings detect use of the wrong control register.
  Checks preserve negative zero and compare `ROUND` followed by `TRUNC`
  against direct `TRUNC`. Direct rounding helpers cover the same inputs and
  additionally 24 non-finite/mode combinations.
- Composed 10-byte load, signed integer conversion, add/subtract/multiply/
  divide, register aliasing, unique temporaries, store, narrowing, and all
  four comparison operators; unordered NaN comparisons and `FLOAT_NAN`;
  signed integer inputs of widths 1/2/4/8; representative unary operations;
  exact FSCALE cases; binary32-to-80-to-binary32 boundaries; and subnormal
  addition/subtraction whose exact results fit binary64.

The bridge's chosen policy preserves signed zeros and infinities. Encoding a
binary64 signaling NaN preserves its payload/signaling bit representation;
decoding extended NaNs forces the binary64 quiet bit and keeps the high
payload bits. Low payload bits are discarded. These are byte-policy
regressions, not verification of original x87 exception or status behavior.

P-code `TRUNC` drops the fractional part toward zero. Guest RC belongs to the
preceding rounding stage of a modeled FIST path. It does not change direct
`TRUNC`. This distinction follows the
[Ghidra P-Code Operation Reference](https://ghidra.re/ghidra_docs/languages/html/pcodedescription.html#cpui_trunc).
The supplied schema's `ROUND` alias is tested as implemented; this does not
assert a universal rounding policy for every Ghidra language specification.

Intel's precision-control field changes significand precision for specified
arithmetic instructions; 53-bit precision is not permission to narrow every
input or discard extended exponents. FILD loads signed integers without
rounding error. FRNDINT/FIST use RC. See Intel SDM revision 093, Volume 1
sections 8.1.5.2–8.1.5.3, and Volume 2A FILD (3-342), FIST/FISTP (3-347),
FRNDINT (3-372), available from
[Intel's official manuals page](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html).
The downloaded primary PDFs and text remain in
`build/codex-x87-acceptance/primary-docs/`.

**Approximation gaps retained for the lifter owner**

Every probe uses FPUCW `0x027F` (PC=53, RC=nearest), except the upward-add
probe, which uses `0x0A7F` (PC=53, RC=up). Expected bytes below describe the
mathematical original operation, not the current host-double result.

- `extended_exponent_add`: `2^1024 + 0` should retain the finite extended
  exponent. Decoding through binary64 turns it into infinity first.
- `extended_input_cancellation`: `(1 + 2^-63) - 1` should produce `2^-63`.
  The bridge loses the low input bit before subtraction and produces zero.
- `guest_RC_upward_add_PC53`: `1 + 2^-53` with upward RC should produce
  `1 + 2^-52`. Emitted host arithmetic uses host nearest rounding and
  produces one. Host `FE_TONEAREST` is explicitly established by the harness.
- `comparison_low_significand`: extended `1 + 2^-63` should not compare equal
  to one. The bridge makes the two operands equal before comparison.
- `double_round_extended_to_single`: `1 + 2^-24 + 2^-63` lies above the
  binary32 midpoint. Direct nearest conversion should give `0x3F800001`.
  Conversion through binary64 lands on the midpoint and gives `0x3F800000`.
- `FILD_int64_low_significand`: signed `2^53 + 1` is exactly representable in
  extended format. Conversion through host double loses the one.
- `FRNDINT_low_significand`: extended `2.5 + 2^-62` should round to three.
  The bridge first turns it into the even tie 2.5, which rounds to two.
- `FSCALE_extended_underflow`: `1 * 2^trunc(-1075)` is nonzero in extended
  format. Host binary64 produces zero. Arithmetic underflow is therefore
  kept in the gap probes, rather than counted as a supported pass.

These are reproducible known differences, not newly claimed defects within
the documented host-double bringup approximation. Closing original-equivalence
claims requires preserving input precision/exponents and implementing guest
PC/RC at the relevant operation boundaries, including direct narrowing.

**Commands, output and artifacts**

Run from the repository root:

```sh
python3 tools/recomp/test_x87_regressions.py --ubsan on
CC=clang python3 tools/recomp/test_x87_regressions.py --ubsan on --run-label clang
python3 tools/recomp/test_x87_regressions.py --ubsan on --negative-control
make poc test runtime
python3 tools/repo_guard.py tree
```

The default run requires UBSan; unavailable sanitizer support fails instead
of silently skipping. `--ubsan off` remains an explicit reduced check. Compile
flags are `-std=c11 -Wall -Wextra -Werror -fno-strict-aliasing -fno-fast-math
-ffp-contract=off`, with the selected optimization level; the sanitized mode
adds `-fsanitize=undefined -fno-sanitize-recover=all`. Both compiler and runtime
stderr are empty in the successful acceptance runs. The C compiler and exact
argv/stdout/stderr/exit statuses are retained as JSON under each namespace.

Acceptance artifacts live in `build/codex-x87-acceptance/acceptance/` and
`clang-acceptance/`: `fixture.json`, `expectations.json`, `lifted.c`, `main.c`,
native executables, compile/run logs, and `report.json`. Negative control has
its own namespace. It changes only the synthetic chain's `FLOAT_SUB` to
`FLOAT_ADD`, retaining every expectation. Both samples fail in each mode;
the verifier exits zero because it required and detected that rejection.

Each run hashes the lifter, driver, CPU header/implementation and address-space
header/implementation before loading/emitting/compiling and again after
execution. A changed hash invalidates the whole run with exit 2. The final
GCC, Clang and mutation reports have identical stable six-file snapshots.
Earlier stable runs on different concurrent owner revisions are not combined
with this result. The initial missing-ST1 harness compile error and the later
single-fixture indentation error were corrected in the owned driver; their
logs remain under `initial-driver-compile-failure/` and
`single-fixture-driver-failure/` for transparency.

No supported synthetic case is failing in the final snapshot. This report
does not establish full original equivalence, complete opcode coverage,
exception flags/masks, tag/TOP-stack behavior, denormal exception handling,
unsupported extended encodings, all transcendental userops, other PC modes,
out-of-range FIST behavior, guest-RC arithmetic, or host-fenv independence.
It also does not exercise Darwin/arm64, iOS, the full game or the optional
SEH frame rewrite. The binaries executed here are native Linux aarch64 C.
Root independently confirmed the ELF machine, compiler target and host
architecture, and reran the 411 supported samples plus eight probes at both
optimization levels. That verification is under `root-arm64-acceptance/`.

The most valuable next step is for the lifter owner to use the eight retained
probes to choose and document the required x87 fidelity contract, then move
each resolved probe into supported regressions. `make test-recomp` now runs
this driver with UBSan; `make test-x87` runs it separately. A green result
establishes the supported contract and still prints the eight retained gaps.
The overall repository gate is a separate check.

**Recorded acceptance output (complete GCC stdout)**

```text
emission: functions=23 static_traps=0 hooks=0 x87_todo_calls=0
compiler: cc
mode: O0 [supported-pass]
SUPPORTED bridge_encode: samples=24 failed=0
SUPPORTED emitted_encode: samples=24 failed=0
SUPPORTED bridge_decode: samples=47 failed=0
SUPPORTED emitted_decode: samples=47 failed=0
SUPPORTED emitted_round: samples=128 failed=0
SUPPORTED bridge_round: samples=64 failed=0
SUPPORTED bridge_round_nonfinite: samples=24 failed=0
SUPPORTED emitted_chain: samples=2 failed=0
SUPPORTED emitted_binary: samples=4 failed=0
SUPPORTED emitted_compare: samples=6 failed=0
SUPPORTED emitted_int2float: samples=20 failed=0
SUPPORTED emitted_unary: samples=1 failed=0
SUPPORTED emitted_fscale: samples=4 failed=0
SUPPORTED bridge_fscale: samples=4 failed=0
SUPPORTED emitted_single_roundtrip: samples=10 failed=0
SUPPORTED emitted_subnormal_add_sub: samples=2 failed=0
GAP approximation/extended_exponent_add original_x87_expected expected_le=0000000000000080ff43 actual_le=0000000000000080ff7f
GAP approximation/extended_input_cancellation original_x87_expected expected_le=0000000000000080c03f actual_le=00000000000000000000
GAP approximation/guest_RC_upward_add_PC53 original_x87_expected expected_le=0008000000000080ff3f actual_le=0000000000000080ff3f
GAP approximation/comparison_low_significand original_x87_expected expected_le=00 actual_le=01
GAP approximation/double_round_extended_to_single original_x87_expected expected_le=0100803f actual_le=0000803f
GAP approximation/FILD_int64_low_significand original_x87_expected expected_le=00040000000000803440 actual_le=00000000000000803440
GAP approximation/FRNDINT_low_significand original_x87_expected expected_le=00000000000000c00040 actual_le=00000000000000800040
GAP approximation/FSCALE_extended_underflow original_x87_expected expected_le=0000000000000080cc3b actual_le=00000000000000000000
SUMMARY supported=411 failed=0 approximation_probes=8 observed_gaps=8 unexpected_traps=0
mode: O1_ubsan [supported-pass]
SUPPORTED bridge_encode: samples=24 failed=0
SUPPORTED emitted_encode: samples=24 failed=0
SUPPORTED bridge_decode: samples=47 failed=0
SUPPORTED emitted_decode: samples=47 failed=0
SUPPORTED emitted_round: samples=128 failed=0
SUPPORTED bridge_round: samples=64 failed=0
SUPPORTED bridge_round_nonfinite: samples=24 failed=0
SUPPORTED emitted_chain: samples=2 failed=0
SUPPORTED emitted_binary: samples=4 failed=0
SUPPORTED emitted_compare: samples=6 failed=0
SUPPORTED emitted_int2float: samples=20 failed=0
SUPPORTED emitted_unary: samples=1 failed=0
SUPPORTED emitted_fscale: samples=4 failed=0
SUPPORTED bridge_fscale: samples=4 failed=0
SUPPORTED emitted_single_roundtrip: samples=10 failed=0
SUPPORTED emitted_subnormal_add_sub: samples=2 failed=0
GAP approximation/extended_exponent_add original_x87_expected expected_le=0000000000000080ff43 actual_le=0000000000000080ff7f
GAP approximation/extended_input_cancellation original_x87_expected expected_le=0000000000000080c03f actual_le=00000000000000000000
GAP approximation/guest_RC_upward_add_PC53 original_x87_expected expected_le=0008000000000080ff3f actual_le=0000000000000080ff3f
GAP approximation/comparison_low_significand original_x87_expected expected_le=00 actual_le=01
GAP approximation/double_round_extended_to_single original_x87_expected expected_le=0100803f actual_le=0000803f
GAP approximation/FILD_int64_low_significand original_x87_expected expected_le=00040000000000803440 actual_le=00000000000000803440
GAP approximation/FRNDINT_low_significand original_x87_expected expected_le=00000000000000c00040 actual_le=00000000000000800040
GAP approximation/FSCALE_extended_underflow original_x87_expected expected_le=0000000000000080cc3b actual_le=00000000000000000000
SUMMARY supported=411 failed=0 approximation_probes=8 observed_gaps=8 unexpected_traps=0
source snapshot: stable (6 SHA-256 hashes)
exit=0; report: build/codex-x87-acceptance/acceptance/report.json
```

**Recorded Clang output (selected lines)**

```text
compiler: clang
mode: O0 [supported-pass]
SUMMARY supported=411 failed=0 approximation_probes=8 observed_gaps=8 unexpected_traps=0
mode: O1_ubsan [supported-pass]
SUMMARY supported=411 failed=0 approximation_probes=8 observed_gaps=8 unexpected_traps=0
source snapshot: stable (6 SHA-256 hashes)
exit=0; report: build/codex-x87-acceptance/clang-acceptance/report.json
```

**Recorded mutation output (selected lines)**

```text
mode: O0 [mutation-detected]
MISMATCH emitted_chain/positive result expected_le=00000000000000c00240a5a5a5a5a5a5 actual_le=00000000000000d80240a5a5a5a5a5a5
MISMATCH emitted_chain/positive result expected_le=0000000000002840a5a5a5a5a5a5a5a5 actual_le=0000000000002b40a5a5a5a5a5a5a5a5
SUPPORTED emitted_chain: samples=2 failed=2
SUMMARY supported=2 failed=2 approximation_probes=0 observed_gaps=0 unexpected_traps=0
mode: O1_ubsan [mutation-detected]
MISMATCH emitted_chain/positive result expected_le=00000000000000c00240a5a5a5a5a5a5 actual_le=00000000000000d80240a5a5a5a5a5a5
MISMATCH emitted_chain/positive result expected_le=0000000000002840a5a5a5a5a5a5a5a5 actual_le=0000000000002b40a5a5a5a5a5a5a5a5
SUPPORTED emitted_chain: samples=2 failed=2
SUMMARY supported=2 failed=2 approximation_probes=0 observed_gaps=0 unexpected_traps=0
source snapshot: stable (6 SHA-256 hashes)
exit=0; report: build/codex-x87-acceptance/negative-control/report.json
```

**Final floating source SHA-256 hashes (before equals after)**

```text
cedb32a94ccce3a107ea59d8fae6668c69519832934e0557af4d2eb795ba4c0c  tools/recomp/pcodelift.py
21e3ef76cd7e9affa6448dfe052e65c5153984a90ea9787f193de12f6d680321  tools/recomp/test_x87_regressions.py
856aa81a1b8dbe994cb4cf5169bdb517e4694e2c3346a23571b298acaecbbfad  runtime/include/d2r/cpu.h
deceed7b2fe28788ea695a404c2fe8b957adb3630b885d6807ca03b813203c8c  runtime/src/cpu.c
cf38ffac188eac4179a89e7e3c83831f9140fbcc8afe9ac08064f8fff4bb903c  runtime/include/d2r/address_space.h
d350a61a8218eb40e23c8c856405a72feacbdd54708e571457a3ba0eb9c975b8  runtime/src/address_space.c
```

**Fleet check failure (selected real stdout/stderr)**

`make poc test runtime` returned 2. The wrapper recorded 41 unchanged
source hashes in `build/codex-x87-acceptance/fleet/make.json`.
This is a separate fleet snapshot, not a claim that all cached test
binaries match the final floating snapshot.

```text
fib(10) = 55
PASS: recompiled x86 matched expectation
test_pe: PASS (headers, sections, imports, exports, relocations)
runtime cpu: PASS
FAIL: open syn_v1.mpq: hash/block table failed sanity (wrong key or corrupt)
FAIL runtime/src/user32shim_test.c:279: !d2r_IsWindow(hwnd)
make: *** [Makefile:33: runtime] Error 1
```

Fresh isolated recompiles of both failing modules also fail, with no compiler
warnings. These executions ran with their working directory below the
acceptance namespace, so their temporary fixtures stayed there. Exact
commands, source hashes and full outputs are in
`build/codex-x87-acceptance/fleet/fresh/report.json`. The fresh MPQ failure
is a content mismatch; the fresh USER32 test has assertions followed by
SIGABRT. The earlier cached-binary errors must not substitute for these
fresh-source observations. Neither failing module is owned here.

Fresh compile commands (as executed):

```sh
cc -std=c11 -O0 -g -Wall -Wextra -Werror -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/src/mpq_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/src/mpq.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/src/address_space.c -lz -lbz2 -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/codex-x87-acceptance/fleet/fresh/mpq_test
cc -std=c11 -O0 -g -Wall -Wextra -Werror -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/src/user32shim_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/src/user32shim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/src/address_space.c -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/codex-x87-acceptance/fleet/fresh/user32shim_test
```

Fresh run cwd: `build/codex-x87-acceptance/fleet/fresh/`.
Run argv and status:

```text
/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/codex-x87-acceptance/fleet/fresh/mpq_test
compile_returncode=0 run_returncode=1
FAIL: content mismatch on data\wav\mono.wav (6 vs 6 bytes)
  [00] got 40 want 11  <--
  [01] got 00 want 22  <--
  [02] got 03 want 11  <--
/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/codex-x87-acceptance/fleet/fresh/user32shim_test
compile_returncode=0 run_returncode=-6
d2r-user32: CreateWindowExA: unknown class 0x01000280
FAIL /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/src/user32shim_test.c:471: last_call_is(FAKE_WNDPROC2, D2R_WM_TIMER, 88, 0)
FAIL /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/runtime/src/user32shim_test.c:553: (uint16_t)d2r_GetKeyState(D2R_VK_CAPITAL) == 0x8001u
[d2r-user32] MessageBox (Error): boom
fresh runtime sources changed: []
```

**Repository guard output**

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
