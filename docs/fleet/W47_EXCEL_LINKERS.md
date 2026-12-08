# W47 authored Excel linkers

STATUS: Done for the bounded linker/API deliverable. Production now supplies
persistent slot-keyed linker callbacks and an explicit source-ordered compiler
entry. This does not activate the game loader, establish linked real-table
coverage, or claim 36-table equivalence. Only the three existing primitive
reference tables were compared.

## API and compatibility

`d2r_excel_compile` keeps the W45 callback contract, supported-type set and
row-major descriptor order. W46's unchanged review test deliberately verifies
that compatibility behavior. Callers opt into the recovered registration order
through `d2r_excel_compile_source_order`, using the same callback struct and
error/no-rollback contract. That entry additionally supports 11/12/14/16/18.
Present registration columns run row-major in source-header order before any
reference. Other writes retain descriptor order; overlapping descriptors do
not have an original-engine equivalence claim.

Create a scratch `d2r_excel_linkers` collection; set callback `context` to it,
`register_link` to `d2r_excel_linkers_register` and `resolve_link` to
`d2r_excel_linkers_resolve`. Retain it across dependent tables, then free it.
There is no hidden reset or reliance on the current table row number. Slots
are opaque integer identities and cannot mix string/code families. Different
slot identities are independent; aliasing two slots to one object needs a
future host adapter. Existing callbacks, filters and missing-value overrides
remain available. Type 22 still requires a caller-supplied resolver.

Policies adopted from W46_LINKER_SEMANTICS:

- String 17/18 registrations deduplicate ASCII-folded, 31-byte keys and return
  the first ID. Type 16 consumes a count on every registration, retaining the
  first lookup ID for duplicates. Spaces and empty strings are real keys.
- Packed-code 10/12/14 registrations increment a colliding unsigned key until
  unused; they allocate consecutive IDs. Case remains significant. Compiler
  output retains the original padded code's low 4/1/2 bytes, not the adjusted
  stored key or assigned ID.
- Reference 11/13/15 and 19/20/21 callbacks succeed with UINT32_MAX on a valid
  miss. The compiler writes the low destination-width bits. Missing headers
  use defaults without registration; present-empty cells follow real linkers.
- Host allocation failure, family mismatch and unsupported input produce
  nonzero callback failure. There is no rollback. Discard scratch state after
  any failed compile, including malformed primitives after registration.

The host implementation uses simple lists, not copied guest layouts. It has
linear searches and makes no large-table performance claim. Non-ASCII string
bytes in the retained prefix, packed collision wraparound and ID exhaustion
fail explicitly. Type-16 zero-size output is rejected. Unicode normalization,
allocator parity, formula/custom writers and original runtime loader lifetime
remain outside coverage.

## New original-engine evidence

Applied the installed ghidra-analysis skill and reused the frozen W46 loader
and probe, without new imports/decompilation/export. Original PE SHA256:
`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`.
The verifier checks all 18 hashes in the W46 manifest. New authored probe and
observations are private under the final run's `oracle/` directory.

A single original linker object survives two calls to original compiler
0x006BD780. Table one has descriptors A,B but source headers B,A and rows
(Bee,Aye), (Dee,Cee). Original IDs in descriptor order are (1,0), (3,2), and
count is 4. Table two has source headers ref,id and rows (Cee,BEE), (New,empty),
(empty,New), (missing,Aye). Its IDs are 0,4,5,1; references are 3,5,4,UINT32_MAX;
count becomes 6. Both calls have 24-byte observed stack movement. All six
complete records match the authored native fixture. This proves behavior
when an object is explicitly retained, not the loader's automatic lifetime.

A final boundary probe found a detail not established by W46's short keys:
**type 16's auxiliary includes its NUL, and registration uses truncated output**.
With auxiliary 3, Alphabet and Almond both store `Al` plus NUL, consume IDs
0 and 1, and lookup Al returns 0 while Alphabet misses. The two full original
records match the added native regression. Implementation was corrected before
final verification. Type 1's inherited contract was not changed by this finding.

Original execution uses the W46 security-cookie return, 44-byte node allocator
and duplicate-free substitutions. String comparison, normalization, insertion,
lookup, descriptor mapping and compiler dispatch execute original instructions;
no linker function is mocked. Each invocation is limited to 200,000 instructions
and must reach the return sentinel. Input uses internal parsed rows, so new
parser equivalence is not claimed. Numeric reallocation is not newly probed.

## Files and verification

Production: `runtime/src/excel_compile.c`, `runtime/include/d2r/excel_compile.h`.
Authored regression: `tests/astra_wave47/excel_linker_test.c`.
Report and coordination: this file, `status/w47-excel-linkers.md`,
`outbox/w47-excel-linkers.md`. Private scripts, binaries and evidence stay in
`build/w47-excel-linkers/`. No Makefile/old-test edits, installs, git writes,
shared outputs, nested agents or aggregate builds.

Exact final commands:

```sh
python3 build/w47-excel-linkers/verify.py
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/excel_compile.c runtime/include/d2r/excel_compile.h tests/astra_wave47/excel_linker_test.c
```

Final frozen run: `build/w47-excel-linkers/run-1791444716007994288/`.
`commands.json` records exact argv, stdout/stderr and return codes. Driver copies
13 inputs before compiling, uses one nice-10 compiler at a time, and checks
source drift afterward. GCC 16.1.1 uses C11/O2/Wall/Wextra/Werror; Clang 22.1.8
uses C11/O1/g/Wall/Wextra/Werror and ASan/UBSan with frame pointers. Each runs
the new test, unchanged W45 compiler test, unchanged W46 review test, and all
three retained TXT/bin golden comparisons. Both compilers exited 0 throughout.

Actual output below (native/test/golden lines occurred under each compiler):

```text
PASS: string dedupe/count advancement, first-ID lookup, ASCII/31-byte keys, code collision increments, empty/miss/slot isolation and explicit limits
PASS: 18 compiler registration/reference combinations, 90 complete records and absent-header widths
PASS: type 16 size includes NUL and registers truncated output; duplicate truncated keys still consume IDs
PASS: two original-oracle shared-slot tables, source-header registration order, persistent IDs, forward/empty/miss references, independent slots and no rollback
synthetic: PASS (primitive widths, holes, defaults, link order, rejection, 2000 malformed inputs)
experience: EXACT rows=101 generated=3236 reference=3236 differing_common_bytes=0 first=18446744073709551615
itemratio: EXACT rows=6 generated=412 reference=412 differing_common_bytes=0 first=18446744073709551615
lvlmaze: EXACT rows=81 generated=2272 reference=2272 differing_common_bytes=0 first=18446744073709551615
PASS: 16 missing-type widths with nonzero overlapping sentinels
OBSERVED: register Aa0 Bb0 Ac1 Bd1 before lookups; later-pass primitive/default overwrites registration
PASS: failure discards bin, retains earlier callback effects; source-row error index survives filtering
PASS: exact-end string/bit writes, row isolation, missing-bit override mask
PASS: quote restriction includes ignored columns; trailing newline versus blank row; unterminated row
REVIEW: focused API observations only; original-engine overlap/linker equivalence unresolved
ORACLE: 18 W46 frozen hashes verified; original shared-slot tables counts 4 -> 6; 6 full records EXACT; stack cleanup 24 each
ORACLE: type 16 auxiliary 3 stores Al+NUL, registers Al, retains first ID and advances count to 2; 2 full records EXACT
FROZEN: 13 inputs; input drift: 0
EVIDENCE: build/w47-excel-linkers/run-1791444716007994288
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The three golden comparisons use retained W45 1.14b TXT/bin inputs and 1.14d
schema facts. Input hashes are sealed in `inputs.json`; no fresh archive
extraction or 1.14d golden-bin match is claimed. `git diff --check` exited 0;
these owned source files are inherited untracked additions, so that command
alone does not validate their whitespace or compiler behavior.

Final SHA256 identities:

- Source: `beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324`
- Header: `8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2`
- Test: `3f28ac137b8b32ddf98332bf21c225ce94f3b1fca71e8eb440d89c6b547fc6e6`
- Manifest: `60dc0c1e63b76d00260a99a711e3c6921581531805c7225dc5c9c7d31371d639`

Portable authored-only rerun, requiring no private assets:

```sh
lane_run=$(mktemp -d build/w47-excel-linkers/portable-XXXXXX)
nice -n 10 gcc -std=c11 -O2 -Wall -Wextra -Werror -Iruntime/include runtime/src/excel_compile.c tests/astra_wave47/excel_linker_test.c -o "$lane_run/linkers-gcc"
"$lane_run/linkers-gcc"
nice -n 10 clang -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iruntime/include runtime/src/excel_compile.c tests/astra_wave47/excel_linker_test.c -o "$lane_run/linkers-clang"
"$lane_run/linkers-clang"
```

PROPOSALS: Makefile owner/root can register the new standalone test using that
exact two-source closure. Keep old tests unchanged: they verify compatibility.
NEXT: adopt the source-ordered entry at the real table-loader boundary with
explicit shared-slot lifetime, and compare a bounded pair of linked real tables.
Recover non-ASCII normalization before applying this ASCII profile to keys
that require it. Separately investigate type 1's truncation contract; this lane
changed only the newly supported type 16 path.
