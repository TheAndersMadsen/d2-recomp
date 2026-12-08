# W69 independent review of W67 schema input bridge

STATUS: ACCEPT for the standalone authored-only helper at the hashes below.
No blocking findings. This is not engine equivalence, real-schema acceptance,
loader integration acceptance, or authorization to activate a runtime path.
Review performed 2026-10-08 on aarch64 Linux.

## Scope and evidence boundary

Read FLEET.md, fleet README, W67_EXCEL_SCHEMA_BRIDGE.md, D2COMMON_SCHEMA.md,
the documented terminator fact in outbox/astra-d2common-schema.md, the helper
source/header, authored test and recipe, and excel_compile.c/.h. No binary,
disassembly, export, or game input was read. No production edits, git commands,
nested agents, schedules, build registration, or activation were performed.
The requested bounded private test scope supersedes the fleet aggregate-make
instruction; no aggregate make or original-engine execution was performed.

Acceptance is bound to these SHA256 values:

```text
runtime/src/excel_schema_input.c
88860ce36e7c6804e275481aafb99f6ec7a726fafb671931d7d65d4353d78b77
runtime/include/d2r/excel_schema_input.h
30aa9b51a7b4938738a3a31636755a6f3dd0ec5b2826e1fba22eb6fa8ddd4bb2
tests/astra_wave67/schema_input_test.c
ac34e0da3850a1a1f75f7eb1fd839ee51011b20c9ca0272362c61e1e118f61ae
tests/astra_wave67/recipe.py
3d5bac3adb04b419cb595b63ce29aa7c19b6cb107afb43b9ea928ffcb3240ad4
runtime/src/excel_compile.c
beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324
runtime/include/d2r/excel_compile.h
8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2
```

## Findings

- **Span and arithmetic:** The upfront range test rejects a guest span past
  2^32 without adding an untrusted size to the base. Address translation checks
  the lower bound before subtracting and rejects the one-past endpoint. Record
  reads require `size - pos >= 20` before forming the pointer. Consequently
  `pos += 20` cannot overflow size_t, including on a 32-bit host: the preceding
  check proves the result is at most size. Name reads similarly check before
  indexing/incrementing. Little-endian byte loads tolerate unaligned records.
  A valid readable host span, immutable during the call, remains a caller
  obligation; this API cannot verify host mapping validity or concurrent writes.
- **Budgets:** At most 256 columns plus one terminator are processed. Payload
  length 255 permits its following NUL; a 256th nonzero byte fails. `charged`
  stays at most 16384: subtraction precedes each record charge, equality is
  checked before each name-byte charge. `used` cannot exceed `charged` and
  thus cannot overrun the name allocation. All visited records and all name
  visits, including terminal name/NUL and alias visits, are charged. The
  original tests verify exact column, name, and total-byte caps and cap+1.
  A final NUL consuming the last budget byte succeeds. No scan scales with
  the advertised arena size.
- **Termination policy:** D2COMMON_SCHEMA.md establishes type-zero termination
  with name `end`; its linked facts appendix explicitly records zero auxiliary,
  offset, and link for every documented terminator. The helper requires this
  complete shape and a readable exact lowercase name. This is a documented
  stricter acceptance policy, not evidence of how the engine handles alternate
  type-zero shapes. It excludes the terminator, accepts empty schemas, and
  ignores trailing bytes. A nonterminal named `end` remains a normal column.
- **Operand preservation and compiler separation:** Type, auxiliary,
  offset/selector and fifth operand are copied unchanged as u32. No link target
  is read, cast to a host pointer, or called. Explicit nonzero stride is retained;
  no inferred field-width sum exists. Unknown types and selectors outside the
  stride are intentionally adaptable. The downstream compiler performs supported
  type and destination-width checks before its callback passes. The original
  test asserts UNSUPPORTED/SCHEMA rejection and exact authored numeric output.
  Adaptation does not certify compilability or callback safety; compiler callback
  side effects still require separate disposable-state handling.
- **Ownership:** Two constant-size allocations are held privately until success.
  Every post-allocation failure reaches release; failure of either allocation
  also releases the other if successful. Output is zero on failure. Successful
  names and columns survive arena mutation. Repeated names own distinct copies.
  Free accepts NULL, zero state, and repeated release and clears the owner.
  As documented, callers must release before reuse, must not shallow-copy the
  owner, and must keep output separate from arena metadata/backing bytes. These
  are preconditions, not missing cleanup for supported use.

## Reproduction and actual results

Run from the repository root:

```sh
nice -n 10 python3 build/w69-schema-review/review.py > build/w69-schema-review/verification.log
cat build/w69-schema-review/verification.log
```

Exit 0. Final evidence is `build/w69-schema-review/run-4_bpc15m/`.
`inputs.json` freezes 15 files; `commands.json` records the outer command
matrix, output, and return codes; `drift.json` records zero live/frozen drift.
The unchanged authored recipe runs from that private frozen root, so its own
artifacts stay under this lane at
`source/build/w67-excel-schema-bridge/run-5j6w8x6x/`. That nested directory
retains the authored recipe's compiler versions, command log, manifests and
output hashes. Both matrices run strictly serially at nice 10, with 60-second
subprocess limits. C11, -O1, -Wall -Wextra -Werror are used, with ASan+UBSan,
leak detection and halt-on-error for both sanitizer configurations.

Authored GCC, GCC sanitizer, Clang and Clang sanitizer each printed:

```text
PASS: owned copies, immutable input, LE operands, opaque link, authored compiler bytes, allocation failures/release
PASS: truncated prefixes, terminal shape, empty/unterminated names, argument/bounds/guest overflow, empty schema
PASS: unsupported types and destination widths remain compiler policy; repeated names copied independently
PASS: exact descriptor/name/charged-byte limits and cap+1 rejection
```

Authored recipe summary (identical input hash to W67):

```text
PASS: GCC/Clang and both ASan+UBSan runs; authored only
INPUTS_SHA256=5769b5bdf0707b45faa160a7d7cafd7f25e7dd8bdcf32ee7dd0980ae292e221f
FROZEN: 12 inputs; live drift 0; frozen drift 0
```

The independent probe wraps calloc/free to assert exact allocation sizes and
live allocation counts across both allocation failures, malformed terminal
cleanup, successful release and repeated release. It also checks a name
physically overlapping a descriptor, a nonterminal `end` name with type 23,
an empty terminator whose last record byte is guest UINT32_MAX, truncation of
that record, and per-visit charging of a shared 255-byte name: 59 columns charge
16308 bytes and succeed, while 60 charge 16584 and fail.

Each of its four configurations printed:

```text
PASS: fixed allocation sizes, both allocation failures, counted frees, overlapping name/descriptor storage, high-end exact terminator, repeated-name budget charging
```

Final review summary:

```text
INPUTS_SHA256=dd960c41337dab5233fa8864684f674171ab4f965b1d0e510b1ba64e10f20a60
PASS: authored matrix + independent probe matrix; 15 frozen inputs; live/frozen drift 0
```

No sanitizer findings. The runner was rerun after disabling Python bytecode
cache writes; the initial incidental recipe cache was removed. All retained
review artifacts are within the assigned lane. The earlier successful run is
retained, but the final manifest above defines this acceptance.

## Handoff

No production change is proposed. Keep the strict terminal policy explicit in
future callers and preserve the compiler/preflight/callback boundary. Real-schema
capture, original-engine comparison and runtime integration remain independent
prerequisites outside this authored-only acceptance. Tests ran on aarch64;
32-bit arithmetic was reviewed, not executed on a 32-bit target.
