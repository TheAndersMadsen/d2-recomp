# W58 independent parsed-input review

Decision: **ACCEPT the exact W56 standalone candidate below**, for its documented
bounded, immutable-arena contract. No blocking correctness or ownership finding.
This is not guest callback ABI, index, runtime integration, or activation acceptance.
Production sources remained read-only. Read FLEET.md, fleet/README.md,
W56_EXCEL_PARSED_INPUT.md and W55_EXCEL_LOADER_PLAN.md.

## Exact candidate and evidence

Reviewed implementation/header and tests/recipe, plus the existing compiler's
TSV parser, header matching, selection and registration order. SHA256:

```text
b11c654cb43b0e7540231792c2c02a97fceb36d5578138d1bb26ba74303dd5f6  runtime/src/excel_parsed_input.c
7dd724182d8550ffca1fdd33930be887c2d56ed728581af319b218d9d5a5a4a3  runtime/include/d2r/excel_parsed_input.h
df7b3cc7ed0459526060ca3d705c1d602aa755f0417a7c4eedb5bb7911194ac4  tests/astra_wave56/excel_parsed_input_test.c
c570104858e4335b37b848d5fc6b886550ddb6db138d7a9d5c5c3b3aaae1bb59  tests/astra_wave56/recipe.py
beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324  runtime/src/excel_compile.c
8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2  runtime/include/d2r/excel_compile.h
```

Independent run: `build/w58-parsed-input-review/run-oldxo6m8/`.
Its `inputs.json` records all 18 project/evidence inputs and frozen copies;
`review-inputs.json` pins the independent runner and authored probe;
`capture-hashes.json` pins copied captures/manifest; `commands.json` retains
exact compiler/run argv, versions, return codes and stdout/stderr.
`drift.json` records zero candidate and capture drift.

The review runner copied and checked current inputs against retained W56 hashes,
validated inherited W50 manifest identities and parser capture source hashes,
and replayed the retained compile/test commands against private frozen paths.
It used `build/w56-excel-parsed-input/run-nzr9r_ek/parsed`, including the authored
original-parser filtered capture. It did not rerun the original parser, compiler,
linker, loader, or the root-owned recipe invocation. The original oracle and
capture provenance are inherited, not independently regenerated here.

## Review findings

- Checked guest reads: the entire 16-byte object is checked before four explicit
  little-endian decodes. Guest addresses become checked offsets within the
  supplied host span; there are no guest-to-host pointer casts. Header and row
  pointers must be in range, and the row pointer must equal the consumed header
  end. Each cell byte and LF read checks both arena and scan limits first.
- Arithmetic and terminators: arena extent is checked against guest 2^32 before
  translation. Offset subtraction is guarded; counts are capped before loops,
  and minimum storage arithmetic widens first. Output capacity is at most 1 MiB.
  Each payload byte consumes one input byte; each emitted TSV delimiter replaces
  a consumed NUL; input LF consumes a byte without emitting another. Thus
  `used <= scanned <= capacity`, with `capacity + 1` storage for terminal NUL.
  Missing NUL/LF, inconsistent cell counts, and excessive cell/total sizes fail.
- Lossless canonicalization: headers and cell payloads retain byte order and
  spelling. Empty headers, ASCII-case duplicate headers and structural/quoted
  payloads are rejected before publication. Header matching uses the same ASCII
  folding as the compiler. No schema columns are synthesized. Existing tests
  distinguish missing lookup headers (255) from present-empty callbacks (42),
  and verify source-header registration order against reversed descriptors.
  Blank rows remain rows, including an independently compiled one-column blank
  row. Numeric interpretation remains downstream and is not silently normalized.
- Already-filtered survivors: the declared count delimits live rows. Stale
  compacted allocation tails are deliberately ignored. Exact first-cell
  `Expansion` is rejected because the compiler would otherwise remove it;
  case variants, suffixes and leading spaces remain ordinary payloads. Other
  columns receive no such policy. The retained authored capture produces exactly
  two survivors. Preservation assumes the documented NULL `filter_row` policy.
- Ownership/failure: the bridge zeroes output before validating arguments,
  allocates one private scratch buffer, frees it on every later validation exit,
  and publishes it only after complete validation. Allocation failure leaves a
  zero output. Release frees host storage and clears fields; repeated release
  is safe. It has no guest writes, callbacks, compiler calls, or linker effects.
  Caller validity, arena immutability, output nonaliasing, and freeing old output
  before reuse remain explicit preconditions. Concurrent guest mutation is not
  supported by this interface.

Existing tests exercise all truncated prefixes of a small valid arena, maximum
u32 fields, SIZE_MAX and guest-end boundary cases, exact caps/cap+1, malformed
layout and immutable input. Assertions remain enabled in every build. The private
authored probe adds allocator-failure injection, allocation/release accounting
on late validation failure and success, repeated release, one-column empty-row
compilation, and all 251 nonstructural nonzero payload byte values. It found no
defect; no defect reproducer or production patch was needed. These checks are
bounded tests plus source review, not an exhaustive proof over arbitrary arenas.

## Verification

Commands run (serial configurations, nice 10, private output only):

```sh
nice -n 10 python3 build/w58-parsed-input-review/verify.py
python3 tools/repo_guard.py tree
```

The first command's stdout/stderr is retained in
`build/w58-parsed-input-review/verification.log`. Each GCC/Clang normal and
ASan+UBSan configuration returned zero with:

```text
PASS: authored order, missing/empty, blank/filter policy, malformed layout, bounds, overflow, clean failure, immutability
PASS: exact byte/cell/row/column caps and cap+1 rejection
EXACT: parsed monmode rows=16 bytes=68 differing_bytes=0
EXACT: parsed monseq rows=1010 bytes=6064 differing_bytes=0
PASS: host linker counts 16/60; monseq retained reference 6064 bytes exact
PASS: original parser removed two authored Expansion rows; bridge retains exactly two survivors
```

The added probe ran under GCC and Clang ASan+UBSan with leak detection and
halt-on-error. Final output:

```text
PASS: forced allocation failure, scratch cleanup, double release, one-column blank compile, 251 payload bytes preserved
PASS: forced allocation failure, scratch cleanup, double release, one-column blank compile, 251 payload bytes preserved
FROZEN: 18 candidate inputs; drift 0; capture drift 0
ADDRESS_SPACE: observed only; drift 0
EVIDENCE: build/w58-parsed-input-review/run-oldxo6m8
PASS: four retained-pair configurations and two independent ownership probes
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Concurrent closure limitation and handoff

`address_space.c` and its header are not included or linked by this focused
bridge/compiler test. `address-space-watch.json` records their before/after
hashes separately, with zero observed drift during this run:

```text
839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8  runtime/src/address_space.c
183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b  runtime/include/d2r/address_space.h
```

W57 may continue changing those files. Endpoint hashes do not prove continuous
immutability or validate its terminal repair. This review grants no green claim
for the mutable shared runtime closure, and no aggregate/boot test was run.
No git writes, schedules, nested agents, production activation, or new ABI/index
acceptance. No production change is requested. Root should bind acceptance to
the hashes above; changes to the bridge/compiler contract require renewed review.
The next separately owned prerequisite remains checked schema/guest-callback
adaptation and disposable-host preflight under W55's remaining blockers.
