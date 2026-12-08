# Authored x86 integer instruction corrections

The lifter recognizes complete raw x86 P-code patterns for ADC/SBB auxiliary
carry and DIV/IDIV quotient overflow. Generic P-code division retains its
existing semantics. This is a bounded instruction-semantics result, not a game
compatibility or Apple-platform milestone.

## Recognition and emission

Recognition requires `x86:LE:32:default` and a straight-line instruction group.
When an image reader is present, instruction bytes must also match the relevant
opcode, width, register operands or memory operand class, and encoded length.
An unreadable or mismatched encoding declines correction. Memory address
expressions are matched within the P-code; the byte check validates operand
class, not an independent decode of the effective address. Without a reader,
the complete P-code pattern supplies the evidence.

ADC/SBB recognition verifies both stages of the carry and overflow chains,
the saved incoming CF, final result, and architectural destination. It captures
the original operands and saved carry before the result write, then synthesizes
AF from the original operands and final arithmetic result. Partially aliased
or redefined carry temporaries decline correction. This leaves the existing
non-carry-in AF synthesis and DT-013 SHR implementation unchanged.

DIV/IDIV recognition requires the AX or DX:AX/EDX:EAX dividend construction,
proper divisor extension, and both quotient and remainder narrowing writes to
the architectural destinations. Merely seeing INT_DIV or INT_SDIV does not
activate the correction. A guard runs before the division and before either
register write. Signed range checking uses unsigned magnitudes, so even the
wide signed minimum divided by -1 cannot invoke host signed-overflow UB.
Failures use the existing CPU trap hook at the instruction PC; this does not
implement guest #DE delivery through SEH.

Supported byte checks cover register/memory ModRM ADC/SBB and DIV/IDIV,
ADC/SBB accumulator immediates and immediate groups 80/81/83, and the 66
operand-size prefix. Other prefixes conservatively decline correction when
image bytes are supplied. Unrecognized patterns retain the original lift.

## Reproduction

The test creates an in-memory Ghidra ProgramDB from independently authored
machine instructions and runs the unchanged production `export_pcode.py`.
It neither opens a persistent Ghidra project nor reads game files. Supply the
installed Ghidra/JDK environment and use a Python with PyGhidra for export:

```sh
GHIDRA_INSTALL_DIR=/path/to/ghidra JAVA_HOME=/path/to/jdk \
  /path/to/pyghidra/python tools/recomp/test_integer_flags.py \
  --output build/integer-instruction-tests --export-ghidra

python3 tools/recomp/test_integer_flags.py \
  --output build/integer-instruction-tests

# Optional real x86 oracle, using a Python with Unicorn installed:
build/venv/bin/python tools/recomp/test_integer_flags.py \
  --output build/integer-instruction-tests --unicorn
```

The driver uses the exported instruction's P-code unchanged, excluding the
following RET's stack operations, and appends a native return. It compiles C11
at O1 with `-Wall -Wextra -Werror` and nonrecovering UBSan against the CPU and
address-space runtime. All artifacts are written below the specified ignored
build directory. It can consume an existing export with `--fixtures`, another
lifter with `--lifter`, and frozen runtime inputs with `--runtime-root`.

After exporting the corpus to `build/integer-instruction-fixtures`, run
`make test-integer-flags`. Select a Python with Unicorn installed for
`make test-integer-flags-unicorn PYTHON=build/venv/bin/python`. Set
`INTEGER_FLAGS_FIXTURES` to use another authored export directory. These
explicit targets fail when the required fixture or oracle is unavailable;
the ordinary repository gate runs the existing synthetic lifter regressions.

## Verified scope, 2026-10-07

The frozen wave-2 evidence is under
`build/astra-fleet-wave2-20261007/integer_instruction_semantics/`.

- 60 actual Ghidra 12.1.4 exports: 8/16/32-bit register, source/destination
  alias and memory forms; ADC/SBB also accumulator immediate, full-width
  immediate, sign-extended immediate and reverse-direction register forms.
- 4,332 vectors pass both Unicorn and independent integer arithmetic.
  Arithmetic AF expectations use nibble carry/borrow; all defined ADC/SBB
  status flags, full guest register bytes, and memory results are compared.
- 141 divide traps match the arithmetic/Unicorn exception oracle, preserve
  all guest register bytes and memory, and report the original instruction PC.
- 420 negative recognition checks reject wrong language, wrong/unreadable
  bytes, and changed flag/destination dataflow; 60 pattern-only positive
  checks establish recognition without an image reader.
- Two native generic-P-code controls retain unsigned quotient narrowing and
  signed 64-bit minimum/-1 wrapping. Neither gains an instruction guard.
- The frozen prior lifter fails 579 vectors (480 AF and 99 quotient-overflow
  cases); the repaired lifter fails zero on the same inputs.
- Existing translator regressions pass 32 fixture/mode combinations and
  1,496 native samples at O0 and O1+UBSan in the private candidate tree.

The exact commands, hashes, compiler output and limitations are recorded in
that directory's `REPORT.md`, `candidate-inputs.json`, `compile.json` files and
JSON test reports. No full-game build, canonical export, boot test, whole-tree
acceptance gate, Apple SDK validation, or real menu proof is claimed. DT-013's
large dedicated corpus was not repeated. Prefix variants, high-byte registers,
additional effective-address modes, memory-source ADC/SBB, and guest exception
routing need further coverage. Root owns the authoritative integration gate.

## Runtime proposal

The comment in `runtime/src/cpu.c` describing INT64_MIN/-1 wrapping as x86 IDIV
behavior should instead describe generic P-code policy. The instruction guard
supplies the missing x86 overflow check; no runtime ABI or helper change is
required for this repair. CPU source files were outside this task's ownership.
