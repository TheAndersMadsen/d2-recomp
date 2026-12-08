# W67 checked Excel schema input bridge

STATUS: Done for the standalone authored data-adaptation prerequisite.
`d2r_excel_schema_to_input` converts an immutable guest-addressed span to an
owned host `d2r_excel_schema`. No runtime registration or activation. Existing
compiler, parsed bridge, runtime wiring and Makefile remain untouched.

## Documented layout and policy

Read FLEET.md, fleet README, W55_EXCEL_LOADER_PLAN, W56_EXCEL_PARSED_INPUT
and excel_compile.h. The exact layout comes from
[D2COMMON_SCHEMA.md](D2COMMON_SCHEMA.md#machinery-and-descriptor-contract):
five little-endian u32s, 20 bytes per record: name address +0, type +4,
auxiliary +8, offset/selector +12, link identity +16. The
[schema facts appendix](outbox/astra-d2common-schema.md#complete-column-facts)
documents the terminal `end,type=0,aux=0,offset=0,link=0` record.
Only those existing text facts were used; no binary, export or disassembly
was inspected. Stride is an explicit caller operand, not inferred from fields.

The helper requires that full terminal shape, including its bounded readable
name. It excludes the terminator from column_count and ignores trailing arena
bytes. Strict terminal shape is this helper's acceptance policy for the
observed layout, not a claim that the engine rejects other type-zero records.
Empty schemas are accepted; nonterminal names must be nonempty. Names are
copied byte-for-byte with no case folding, deduplication or character policy.
Repeated name addresses produce independent copies. Guest zero is accepted
as an address when covered by the supplied span, not treated as a host NULL.

Fixed helper limits are 256 nonterminal descriptors, 255 name payload bytes,
and 16,384 charged bytes. The total charges each 20-byte descriptor, including
the terminator, and each name including its NUL. Repeated or overlapping input
storage is charged on every visit. Limits bound work and storage; they are not
original-engine maxima. Two bounded allocations hold the host descriptors and
name copies. No allocation scales with arena size or untrusted type operands.

Before reading, the helper checks that the host span's guest range fits within
[0, 2^32). Subtraction translates u32 addresses to offsets; all descriptor and
name reads are bounded by the span and budget. Unaligned descriptors and
little-endian decoding are supported. Iteration uses checked span offsets,
never wrapped guest-address increments or guest-to-host pointer casts.
The caller must provide genuinely readable host memory, exclude concurrent
writes, and keep output storage separate from arena metadata/backing bytes.

The fifth operand is preserved exactly as an opaque u32 identity, even when
outside the input arena. Nothing reads its target or invokes it. Types,
auxiliary values and offset/selectors are preserved as well. In particular,
selectors cannot generally be assumed to be byte offsets. Nonzero stride is
required here; supported-type policy and type-dependent record bounds remain
in the existing compiler. A successful conversion alone does not certify a
schema as compilable. Future side-effecting compilation still needs disposable
host preflight and the independently owned callback boundary.

## Ownership and failures

`d2r_excel_schema_input` holds the schema view and its two owned allocations.
The input may be released or changed after return. Output must be released
before reuse and must not be shallow-copied as a second owner.
`d2r_excel_schema_input_free` frees host allocations only, clears all fields,
and accepts NULL/zero/repeated release. Every failure clears the output and
frees any private allocation. NULL output returns ARGUMENT. Other statuses
are ARGUMENT for invalid span/stride, FORMAT for layout/bounds/caps and MEMORY
for allocation failure. No partial schema is published and no guest mutation,
linker dereference, callback, compilation or runtime binding occurs inside the
helper.

## Verification

Commands executed:

```sh
nice -n 10 python3 tests/astra_wave67/recipe.py
python3 tools/repo_guard.py tree
```

Private evidence: `build/w67-excel-schema-bridge/run-mznwn6_s/`.
The recipe freezes 12 source/document inputs, records SHA256s and compiler
versions, and executes GCC, GCC ASan+UBSan, Clang and Clang ASan+UBSan strictly
serially at nice 10. C11 builds use -Wall -Wextra -Werror. Sanitizers enable
leak detection and halt on error. Exact argv, return codes and output are in
commands.json; inputs.json, outputs.json and drift.json retain provenance.

Each of the four configurations printed:

```text
PASS: owned copies, immutable input, LE operands, opaque link, authored compiler bytes, allocation failures/release
PASS: truncated prefixes, terminal shape, empty/unterminated names, argument/bounds/guest overflow, empty schema
PASS: unsupported types and destination widths remain compiler policy; repeated names copied independently
PASS: exact descriptor/name/charged-byte limits and cap+1 rejection
```

Final output:

```text
PASS: GCC/Clang and both ASan+UBSan runs; authored only
INPUTS_SHA256=5769b5bdf0707b45faa160a7d7cafd7f25e7dd8bdcf32ee7dd0980ae292e221f
FROZEN: 12 inputs; live drift 0; frozen drift 0
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Tests inject failure into each allocation, exercise every insufficient prefix
of the valid fixture, malformed terminal fields, missing/empty names,
SIZE_MAX span, an arena ending exactly at 2^32, wrapped addresses and truncated
high-address records. Exact descriptor/name/total-byte limits succeed; one
beyond each fails. A positive authored numeric schema compiles through the
unchanged source-order compiler to explicitly asserted nine output bytes after
the input arena has been overwritten. Unsupported type and invalid destination
operands survive adaptation and are rejected by the compiler, proving the
separation of responsibilities. An unmapped fifth operand survives unchanged.

Compiler source SHA256 remains
`beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324`,
and header remains
`8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2`.
No aggregate make, game boot, original-engine execution, real-schema capture,
or general loader acceptance was requested or performed. No git writes,
schedules or nested agents. This does not enlarge W50/W56 equivalence claims.

## Remaining work

Independent review of this helper is the next step. Real schema capture and
pair acceptance, disposable-host preflight integration, guest callback ABI,
image mapping, interception/fallback, runtime lifecycle and index equivalence
remain separate W55 prerequisites. No change outside this lane is needed for
standalone verification, and no production build registration is proposed here.
