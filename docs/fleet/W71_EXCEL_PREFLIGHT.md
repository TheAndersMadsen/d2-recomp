# W71 standalone Excel preflight

STATUS: Done for authored standalone scratch compilability. No engine execution
or equivalence claim. Read FLEET, fleet README, W55 loader plan, W56 parsed
bridge, W67 schema bridge and their headers/implementation. Existing dependencies
and Makefile were untouched. Root alone commits.

## Contract

`d2r_excel_preflight(parsed, schema, out, error)` borrows successful, unmodified
`d2r_excel_parsed_to_input` and `d2r_excel_schema_to_input` results. It composes
their canonical TSV and host schema through `d2r_excel_compile_source_order`.
It requires valid readable host allocations, immutable for the call, and
nonaliasing output/error storage. It does not authenticate forged host pointers
or reimplement bridge validation. Basic metadata limits are checked defensively.

Every invocation creates a fresh empty `d2r_excel_linkers` collection and destroys
it on success or failure. Only the existing host register/resolve functions are
installed. There is no external callback argument, missing-default override or
row-filter hook. Source header order controls registration. Accepted canonical
input already excludes exact first-cell Expansion, so the compiler's inherited
filter cannot remove a surviving accepted row. Blank rows and other accepted
Expansion-like text remain. A defensive result-count mismatch returns FORMAT
and discards the bin; it does not repair or select rows.

Type 22 always returns UNSUPPORTED, including missing-header and zero-row cases:
it requires a caller-specific resolver that this API deliberately cannot supply.
Other supported fields follow source-order compiler rules: primitive types
1/2/3/4/6/8/9/26, registrations 10/12/14/16/17/18, and references
11/13/15/19/20/21. Invalid types/widths/numbers and host linker limitations are
reported through the existing compiler status/error contract. In particular,
family conflicts and non-ASCII retained string keys fail with CALLBACK. A host
linker allocation failure also becomes CALLBACK; allocations outside compiler
callbacks report MEMORY. The wrapper does not manufacture resolver values or
replace these diagnostics.

OK certifies only that this schema/input compiles using an empty disposable host
collection. Existing host lookup misses succeed with UINT32_MAX, narrowed to the
field width. That is inherited scratch semantics, not certification of a real
reference or an initialized dependency. IDs restart each call; the returned bytes
must not be treated as matching pre-existing linker state, independent tables,
guest objects, or original-engine output. There is no shared session API.

## Ownership and failure

`out` is required, error is optional. Success publishes a disposable
`d2r_excel_bin` with little-endian count plus packed records, independently owned
from both inputs. Use `d2r_excel_bin_free` to discard it. It clears output and
supports NULL/zero/repeated release. Release previous output before reuse; do not
shallow-copy ownership. Inputs remain caller-owned and can be released immediately
after the call. All failure paths publish zero output, destroy scratch linkers,
and retain no state. Wrapper diagnostics use SIZE_MAX row/column, except the
explicit type-22 rejection reports its schema column. Compiler diagnostics pass
through unchanged.

There are no guest-slot dereferences, guest callback invocations, guest writes,
runtime registration, game activation, exports, binary analysis or git writes.
No nested agents or schedules were used.

## Verification

Executed serially, at nice 10, with per-command 60-second bounds:

```sh
nice -n 10 python3 tests/astra_wave71/recipe.py
nice -n 10 python3 tools/repo_guard.py tree
```

Final evidence: `build/w71-excel-preflight/run-vhkzm5h9/`. The recipe freezes
17 inputs in a unique private source tree, hashes them, captures compiler
versions, exact argv/status/stdout/stderr in commands.json, and writes input,
output and live/frozen drift manifests. It never builds from mutable shared
source paths. GCC and Clang each use C11, -Wall -Wextra -Werror; both run again
with ASan+UBSan, leak detection, and halt-on-error.

Every configuration printed:

```text
PASS: composed primitive bytes, blank rows, missing defaults, input/output ownership
PASS: all supported linker types, source-header order, lookup miss, fresh IDs, exhaustive allocation failures
PASS: repeated post-registration failures, family conflict, unsupported callback/type/key, bounds, arguments, zero rows
PASS: no retained allocations or state; authored standalone preflight only
```

Final output:

```text
PASS: GCC/Clang and both ASan+UBSan runs; authored only
INPUTS_SHA256=6afc74c7cafa14f7cf3f8cf0d37f7b0d294620306e6df892d8d0f832f3e65a54
FROZEN: 17 inputs; live drift 0; frozen drift 0
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Fixtures are authored guest-addressed spans passed through both real bridges;
no game bytes are used. Assertions cover exact primitive and linker output,
reversed schema/header order, type-16 truncation, scratch lookup misses, absent
headers, blank rows, near-Expansion survivors, zero-row/empty-schema output,
input arena immutability and output surviving release of both inputs. All
allocation sites reached by the composed linker fixture are failed individually
using link-time malloc/calloc wrappers. Outstanding allocations return to the
input-only baseline after each failure; a subsequent successful call starts
with fresh IDs. Thirty-two numeric failures after registration alternate with
fresh successful calls. Unsupported types include type 22 with present/absent
headers and zero rows, mixed linker families and unsupported string keys.

No aggregate make, platform build or boot was run: this lane's verification was
bounded to the standalone closure. These results do not claim aggregate build
acceptance or enlarge prior real-pair equivalence results.

## Unresolved integration

Guest callback ABI and cooperative stop, guest slot lifetime/address mapping,
pre-existing/dependent-table linker semantics, direct/indirect interception and
fallback, destination copy, repeated driver passes and teardown, production build
wiring/runtime binding, and the original post-compile index remain separate W55
integration work. Preflight success cannot prove that a later guest-callback
compile succeeds or matches scratch bytes. A guest callback failure after mutation
still requires owner-managed abort/cleanup; this helper provides no rollback.
Independent review is the next step; no edits to dependencies are needed here.
