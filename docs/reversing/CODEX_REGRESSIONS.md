# Independent synthetic translator regressions

Verified 2026-10-07 on **Linux aarch64**, `cc (GCC) 16.1.1 20260430`.
Owned deliverables: `tools/recomp/test_pcodelift_regressions.py` and this
document. The suite uses stdlib Python and the existing public
`load_module`, `Module`, `FuncLifter`, `emit_tu`, and `emit_targets_tu` APIs.
It compiles against the actual CPU and address-space implementations.

## Scope and independence

The suite contains **16 fixtures, 748 samples per build mode**, covering
implemented integer, control-flow, memory, and call-stack behavior. Default
modes are plain `-O0` and `-O1` with UBSan when a compile/run probe succeeds.
Both builds require `-std=c11 -Wall -Wextra -Werror -fno-strict-aliasing`.
UBSan adds `-fsanitize=undefined -fno-sanitize-recover=all`, with
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1` during execution.

Inputs are independently authored synthetic P-code at synthetic addresses.
Expectations use Python integer arithmetic, signed byte decoding, and byte
array updates. Signed overflow is computed by mathematical range membership;
carry and unsigned borrow use integer bounds. No expected value is computed
by a lifter folding helper, CPU helper, existing test reference, or oracle.
Native checks compare raw register bytes and validated memory bytes against
the independently computed bytes. Initial and expected bytes also check
neighbour preservation around narrow register writes and memory stores.

Existing `test_pcodelift.py` already covers most individual opcodes and simple
flag, branch, and aliasing edges. `difftest/repros.py` already pins relative
branch resolution, mixed-width shifts, irregular entry/fall-through, and
other oracle findings. The added suite concentrates on composed behavior:

- `arithmetic_w1/w2/w4/w8`: 98 samples each. Dynamic and all-constant paths
  execute add/subtract/multiply, carry, signed carry/borrow, unsigned borrow
  comparison, sign extension, and zero extension. A five-value corner
  cross-product and 24 fixed-seed pairs exercise each width. Checks include
  the full 16-byte result slots to catch neighbouring register corruption.
- `carry_chain_w1/w2/w4`: 49 samples each. Two-limb addition and subtraction
  consume carry/borrow through zero extension and later arithmetic. The
  expected result is a single Python operation over the whole integer.
  Sparse unique offsets and flag-register writes exercise the public emitter.
- `alias_pipeline`: 38 samples. In-place AL/AH arithmetic, AL sign extension,
  AX-to-EAX sign extension, a SUBPIECE from a saved full-width value, and an
  AX wrap compose through the same register bytes. ECX guard bytes stay intact.
- `shifts_w1/w2/w4/w8`: 30/35/35/35 samples. Runtime counts include zero,
  width minus one, width, width plus one, 255, and the largest representable
  count. Positive/negative edge values exercise logical zero fill and
  arithmetic sign fill; a following sign extension checks the truncated
  left-shift result. Counts use the implemented same-width operand shape;
  the existing oracle repro covers mixed-width count support.
- `memory_overlap`: five samples. Unaligned 8/2/1-byte stores overlap;
  8/4/2/1-byte loads observe the resulting bytes. Addresses include accesses
  across a 4 KiB boundary. A ram-to-unique-to-ram value COPY snapshots an
  overlapping source before writing the destination. Surrounding bytes are
  checked through a 304-byte memory span.
- `branch_loop_diamond`: 20 samples. A backward ram-space loop computes
  `n*(n+1)/2`, followed by a conditional diamond. Conditions 0/1/2/255 check
  zero versus nonzero behavior. The JSON op list is reversed before loading
  to exercise instruction/sequence ordering through the public API.
- `switch_all_arms`: six samples. All three recovered indirect branch
  targets run with two input values, including arithmetic wrap.
- `nested_stack`: five samples. A direct call invokes a function that saves
  EBP and makes an indirect call through the generated target table. The
  leaf cleans up two arguments, its caller cleans up one, and the outer
  caller returns to a sentinel. Checks include intermediate return EIPs,
  intermediate/final ESPs, restored EBP, the result, and every byte of the
  40-byte observed stack span. All emulated push/pop effects come from the
  synthetic P-code, including raw CALL stores and RET loads.

The suite does not take game files as input or run the 10,445-function sweep.
It covers the implemented semantics listed above; x87/SSE arithmetic,
platform shims, original instruction decoding, and undefined architectural
results are outside this coverage. No macOS or iOS execution was performed.

## Run and inspect

```sh
make test-recomp
python3 tools/recomp/test_pcodelift_regressions.py
python3 tools/recomp/test_pcodelift_regressions.py --list
python3 tools/recomp/test_pcodelift_regressions.py --case nested_stack
python3 tools/recomp/test_pcodelift_regressions.py --ubsan on
python3 tools/recomp/test_pcodelift_regressions.py --negative-control
```

`--case` is repeatable. `--ubsan off` disables the sanitizer; `--ubsan on`
requires it. The default `auto` setting explicitly reports an unsupported
sanitizer probe as a skip and still executes the optimized plain build.
`CC` supports a compiler command such as `cc` or `ccache clang`.

All generated artifacts live in the gitignored role namespace
`build/codex-translator_regressions/`:

- `O0/<fixture>/` and `O1_ubsan/<fixture>/` contain `fixture.json`,
  `expectations.json`, `lifted.c`, `targets.c`, `main.c`, the executable,
  and `compile.json`/`run.json` with exact argv, stdout/stderr, and exit code.
  Without the sanitizer, the optimized directory is `O1/`.
- Runtime objects are built once per mode inside the same role namespace.
- `report.json` records results, static trap reasons, hooks, compiler choice,
  sanitizer support, and before/after SHA-256 source hashes.
- `negative-control-report.json` records mutation results separately.

Exit 0 means all selected checks passed. Exit 1 records a compile failure,
incorrect native result, runtime failure, or a static coverage gap. A static
trap or hook is explicitly labelled `coverage-gap`, separate from an
observed `semantic-fail`. Exit 2 records driver/environment failure or source
changes during the run. Timeouts bound compile and execution work.

One initial run passed its native checks but returned exit 2 because another
agent changed `runtime/src/address_space.c` during verification. The stable
rerun below returned 0. Files owned by other agents were left intact.

## Verification evidence

Command:

```sh
python3 -u tools/recomp/test_pcodelift_regressions.py
```

Output, exit **0**:

```text
compiler: cc
UBSan: enabled at -O1
PASS O0 arithmetic_w1: 98 samples [pass]
PASS O0 arithmetic_w2: 98 samples [pass]
PASS O0 arithmetic_w4: 98 samples [pass]
PASS O0 arithmetic_w8: 98 samples [pass]
PASS O0 carry_chain_w1: 49 samples [pass]
PASS O0 carry_chain_w2: 49 samples [pass]
PASS O0 carry_chain_w4: 49 samples [pass]
PASS O0 alias_pipeline: 38 samples [pass]
PASS O0 shifts_w1: 30 samples [pass]
PASS O0 shifts_w2: 35 samples [pass]
PASS O0 shifts_w4: 35 samples [pass]
PASS O0 shifts_w8: 35 samples [pass]
PASS O0 memory_overlap: 5 samples [pass]
PASS O0 branch_loop_diamond: 20 samples [pass]
PASS O0 switch_all_arms: 6 samples [pass]
PASS O0 nested_stack: 5 samples [pass]
PASS O1_ubsan arithmetic_w1: 98 samples [pass]
PASS O1_ubsan arithmetic_w2: 98 samples [pass]
PASS O1_ubsan arithmetic_w4: 98 samples [pass]
PASS O1_ubsan arithmetic_w8: 98 samples [pass]
PASS O1_ubsan carry_chain_w1: 49 samples [pass]
PASS O1_ubsan carry_chain_w2: 49 samples [pass]
PASS O1_ubsan carry_chain_w4: 49 samples [pass]
PASS O1_ubsan alias_pipeline: 38 samples [pass]
PASS O1_ubsan shifts_w1: 30 samples [pass]
PASS O1_ubsan shifts_w2: 35 samples [pass]
PASS O1_ubsan shifts_w4: 35 samples [pass]
PASS O1_ubsan shifts_w8: 35 samples [pass]
PASS O1_ubsan memory_overlap: 5 samples [pass]
PASS O1_ubsan branch_loop_diamond: 20 samples [pass]
PASS O1_ubsan switch_all_arms: 6 samples [pass]
PASS O1_ubsan nested_stack: 5 samples [pass]
regressions: 32 fixture/mode results, 1496 native samples; exit=0
report: build/codex-translator_regressions/report.json
```

The successful run recorded unchanged source hashes:

```text
tools/recomp/pcodelift.py             747e4ae7ec86c60dbd0dd99e93c19a4e1339ceee785f9f8d2fa587a9ad216244
runtime/include/d2r/cpu.h            6a7143d48f21f172016ce8f7e0b4d9deab857b819a95441b994c518014161e9c
runtime/src/cpu.c                    d4d5b6c4ae7e964599c0974e1724425f27e2179a2724b073521195540f23a781
runtime/include/d2r/address_space.h  cf38ffac188eac4179a89e7e3c83831f9140fbcc8afe9ac08064f8fff4bb903c
runtime/src/address_space.c          d350a61a8218eb40e23c8c856405a72feacbdd54708e571457a3ba0eb9c975b8
```

Command:

```sh
python3 tools/recomp/test_pcodelift_regressions.py --negative-control
```

This deliberately changes `INT_SEXT` to `INT_ZEXT` in a copied synthetic
alias fixture, preserving the original expectations. It changes no
translator or CPU source. Both modes detect incorrect native results;
the control command returns 0 only when each detects a semantic mismatch.

Output, exit **0**:

```text
compiler: cc
UBSan: enabled at -O1
PASS negative-control O0 negative_control_sext_to_zext: 38 samples [semantic-fail]
PASS negative-control O1_ubsan negative_control_sext_to_zext: 38 samples [semantic-fail]
regressions: 2 fixture/mode results, 76 native samples; exit=0
report: build/codex-translator_regressions/negative-control-report.json
```

The first recorded mismatch in each mode was:

```text
MISMATCH alias_0_eax12347f01 AL_AH_AX_EAX_and_ECX_guard byte=2 expected=ff actual=00
```

There were **no failing production semantic fixtures** and **no static
coverage gaps** in the stable regression run. The mutation is evidence that
the independent byte checks detect a real change in behavior, not a claim
of a production bug. Failing cases in future runs retain the synthetic
P-code, initial bytes, expected bytes, and exact native output for handoff.

Command:

```sh
python3 tools/repo_guard.py tree
```

Output, exit **0**:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Shared-tree make result and proposals

Command:

```sh
make poc test runtime
```

The observed command returned **2**. POC, PE parser, address-space, CPU,
palette, DC6/DCC, PE image, and raster tests printed passing results.
The separate, concurrently edited winshim test failed:

```text
== build/winshim_test
d2r: TRAP load from unmapped page addr=0x00100000 pc=0xfffffffc width=4 read
make: *** [Makefile:27: runtime] Error 1
```

That compilation also reported unused-function warnings for
`teb_slot_free`, `teb_slot_take`, `piece_find`, `vm_commit_span`,
`vm_carve_down`, and `vm_find` in `runtime/src/winshim.c`. These files belong
to the active winshim owner. The isolated regression suite compiles the
actual CPU/address-space runtime and generated code with `-Werror` and passed.
The shared make failure remains for its owner/root to resolve.

Root added the optional `make test-recomp` target, which runs the existing
lifter semantic tests followed by this independent suite. It creates the
build directory on a fresh checkout. Retain this target as an acceptance
check for lifter/CPU changes. No translator correction is proposed from this run. The next
verification step is to rerun the shared make checks after the winshim owner
resolves the observed trap; Apple-host runs remain future work.
