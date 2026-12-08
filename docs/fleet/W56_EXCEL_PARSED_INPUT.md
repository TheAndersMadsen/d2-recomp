# W56 checked parsed-input bridge

STATUS: Done for the first bounded prerequisite only. New standalone host helper
`d2r_excel_parsed_to_input` converts a checked parsed object into caller-owned
canonical TSV for `d2r_excel_compile_source_order`. Real monmode registration
matches all 68 W50 original-oracle bytes; real monseq matches all 6,064 W50
original-oracle and retained 1.14b reference bytes. Existing compiler, runtime,
lifter, build and Apple sources were read-only. No production activation.

## Evidence and supported layout

Read FLEET/README, W55_EXCEL_LOADER_PLAN and W50_EXCEL_REAL. Applied
`/srv/state/agents/codex/skills/ghidra-analysis/SKILL.md` before inspecting the
retained `build/astra-d2common-schema/pass3.json`. Parser 1.14d 0x006BD640
establishes four little-endian u32 fields: header pointer +0, row pointer +4,
row count +8, column count +12. It changes TAB and CR to NUL, preserves LF,
and compacts away Expansion rows. Header and each counted row contain exactly
column-count NUL-terminated cells followed by LF. The row pointer follows the
header LF. Compiler 0x006BD780 independently walks that cell/LF layout.
The original parser rejects column counts >=281. These are retained facts,
not a new decompilation or a claim about the current runtime's image mapping.

No existing parsed monmode/monseq capture was found in retained build evidence.
The recipe recovered only these two real inputs and one authored Expansion
fixture through the existing W46 Engine with W50's 16-byte parser-object
allocation substitute. Each invocation has a 5,000,000-instruction ceiling and
must reach the return sentinel with stack movement 12. No original compiler,
linker, constructor, loader or teardown was rerun. W50 compiler/linker results
remain inherited sealed references. Security-cookie handling remains inherited
from the retained harness; no comparison or parser routine was substituted.

New parser instruction-hook counts: monmode 2,976; monseq 286,795; authored
fixture 862. Unlike W50's counter, this counter includes the parser allocation
hook. Recovered shapes are 16 rows/3 columns and 1,010 rows/6 columns. Real
inputs have no Expansion rows. The authored original-parser input has four
rows including two Expansion markers; the capture has exactly two survivors.
Captures preserve the object and original guest addresses and allocation tails;
they are not reconstructed from raw TSV by the test.

## Contract and limits

The arena is a caller-owned immutable host span plus a u32 guest base. The
helper checks that the span does not cross the 32-bit guest address space,
checks the 16-byte object range, decodes pointers as offsets only, and checks
every byte read. It never casts a guest value to a host pointer. The caller must
supply a valid readable host span, exclude concurrent writes, and avoid aliasing
the output with the arena/descriptor. It is not a live guest binding.

Fixed acceptance limits are 280 columns, 4,096 data rows, 4,096 payload bytes
per cell, and 1,048,576 consumed header/data bytes including NULs and LFs.
Except for the recovered column cap these are helper policy limits. Widened
count arithmetic and checked subtraction precede allocation and iteration.
One bounded scratch allocation is published only after full validation.

The helper preserves source header order, every cell byte, present-empty cells,
blank rows and counted survivors. It does not add missing schema headers.
It rejects empty headers, ASCII-case-insensitive duplicate headers, quotes,
TAB/CR/LF inside cells, missing NUL/LF, wrong per-row cell counts, out-of-arena
addresses, mismatched header-end/row pointer, excessive counts/bytes, and exact
first-cell `Expansion`. Such a surviving cell would be filtered by the existing
raw compiler; rejecting it avoids silently applying a second row policy.
Lowercase `expansion`, `ExpansionX`, leading spaces, and Expansion in later
cells have no additional bridge policy. No text is trimmed or normalized.

The row count defines live data. Bytes after the last counted LF are ignored:
original parser compaction can leave stale allocation tails. Consequently the
helper checks all declared rows, but cannot distinguish a deliberately smaller
count from a legitimate compacted tail. It does not infer rows from allocation
length or promise validation of unused tail bytes. Zero-row inputs are supported
by the bridge; this is not a zero-row original compiler-leaf acceptance claim.

On success `data` is malloc-owned, NUL-terminated TSV; `size` excludes that NUL.
Pass those two fields to the existing `d2r_excel_compile_source_order`, with
`filter_row == NULL` for the demonstrated preservation guarantee. Release with
`d2r_excel_parsed_input_free`, which clears every result field and is safe on
NULL/zero. Release an old result before reusing it. Every bridge failure leaves
a zero result; only private scratch is discarded. There are no guest writes,
compiler invocations, callbacks or linker side effects in the helper.

Schema/numeric validation remains the existing compiler's responsibility.
The bridge preserves, rather than interprets, numeric text; an authored
4294967296 cell survives bridging and is rejected by the compiler. A future
adapter must still preflight with disposable host linkers before guest mutation,
because compiler callback side effects are not rolled back on numeric failure.
No general schema API, transaction framework or livebind API was introduced.

## Verification and frozen provenance

Commands run successfully:

```sh
nice -n 10 python3 tests/astra_wave56/recipe.py
nice -n 10 python3 tests/astra_wave56/recipe.py --parsed-run build/w56-excel-parsed-input/run-nzr9r_ek
python3 tools/repo_guard.py tree
```

Recovery run: `build/w56-excel-parsed-input/run-nzr9r_ek/`.
Retained-snapshot replay: `build/w56-excel-parsed-input/run-vmj4_tu9/`.
The recipe builds frozen source copies with GCC 16.1.1 and Clang 22.1.8,
C11/-Wall/-Wextra/-Werror, then builds/runs both again with ASan+UBSan,
leak detection and halt-on-error. All commands run serially at nice 10.
Each configuration runs authored tests and the real pair through the existing
host linkers, sharing one collection across both tables and freeing it afterward.
No aggregate, guest boot or platform build was requested or run.

Actual repeated test output (each of gcc, gcc-san, clang, clang-san):

```text
PASS: authored order, missing/empty, blank/filter policy, malformed layout, bounds, overflow, clean failure, immutability
PASS: exact byte/cell/row/column caps and cap+1 rejection
EXACT: parsed monmode rows=16 bytes=68 differing_bytes=0
EXACT: parsed monseq rows=1010 bytes=6064 differing_bytes=0
PASS: host linker counts 16/60; monseq retained reference 6064 bytes exact
PASS: original parser removed two authored Expansion rows; bridge retains exactly two survivors
```

Final replay output:

```text
VERIFIED: clang-san
PASS: GCC/Clang and both ASan+UBSan runs; authored + real pair
FROZEN: 18 inputs; drift 0
EVIDENCE: build/w56-excel-parsed-input/run-vmj4_tu9
```

Guard output:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Tests also cover every truncated prefix of a valid object/header/row, maximum
u32 fields, SIZE_MAX arena size, an arena ending exactly at guest 2^32 and a
wrapped pointer, exact byte/cell/row/column caps, and source-order registration
against reversed descriptor order. Missing lookup header produces 255 while a
present-empty lookup invokes the callback and returns authored value 42.

Each run retains `inputs.json`, frozen input copies, `commands.json` with exact
argv/results, `drift.json`, `parsed/manifest.json`, `capture-hashes.json`, binaries
and captures. Selected inherited files are checked against W50's sealed manifest;
current compiler source/header hashes must also match W50. Parsed replay checks
both capture content and source hashes. Source and capture drift are checked
again after testing. All generated/derived bytes remain under ignored build/.

SHA256, frozen source closure:

```text
7dd724182d8550ffca1fdd33930be887c2d56ed728581af319b218d9d5a5a4a3  excel_parsed_input.h
b11c654cb43b0e7540231792c2c02a97fceb36d5578138d1bb26ba74303dd5f6  excel_parsed_input.c
df7b3cc7ed0459526060ca3d705c1d602aa755f0417a7c4eedb5bb7911194ac4  excel_parsed_input_test.c
c570104858e4335b37b848d5fc6b886550ddb6db138d7a9d5c5c3b3aaae1bb59  recipe.py
beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324  excel_compile.c (unchanged)
8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2  excel_compile.h (unchanged)
ef5dcb1d66751fa20a58ecf61f8a72b49cc4fbeaabd4b42c4a21eecefcabd07c  inputs.json
13e7a928caadde4a18eaa13fc2f39d7a8c09a441bc56573d7092e28aed399b93  parsed/manifest.json
```

Real capture SHA256s are
`fa5fd9bd2d289aecc6a2b47ff6600203b4815d6c97b7d84c3725cac2b6cfd24e`
(monmode) and
`1642583580ea8b05731316a6bb6173712862b5f8410cd894e0f49c20db0b02ca`
(monseq). Reference output SHA256s are
`c531a235671d2edd5faddca3b4b2311c7321ef19e9e7b0938961a660335d82f0`
(monmode registration) and
`09fae7cb918e426b46f2fbb62c80883b509ecdda9c5f63a89edc3b4a1919e277`
(monseq). Original PE identity is unchanged from W50.

## Remaining scope

Canonicalization preserves this supported pair, so no parsed-row compiler API
proposal is needed. This proof establishes neither guest callback ABI nor
index equivalence, direct-call interception, image address mapping, destination
writes, runtime activation, repeated driver passes or teardown lifecycle.
All those W55 blockers remain. Production build registration is deliberately
absent. The most valuable next separately owned prerequisite is the checked
schema/guest-callback boundary plus disposable-host preflight; replacement and
runtime binding still require their owners and later integration acceptance.
