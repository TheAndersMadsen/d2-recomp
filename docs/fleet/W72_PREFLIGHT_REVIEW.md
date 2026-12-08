# W72 independent standalone Excel preflight review

STATUS: **ACCEPT**, hash-bound to the candidate and dependency closure below.
No blocking findings for the documented standalone scratch-compilability contract.
Review performed 2026-10-08 on aarch64 Linux. Existing engine-equivalence and
runtime-activation claims remain unchanged.

## Scope and identity

Read FLEET.md, fleet README, W71_EXCEL_PREFLIGHT.md, W55 loader plan,
W56/W58 parsed bridge contract/review, W67/W69 schema bridge contract/review,
the existing schema layout/terminator text facts, and all four source/header
pairs plus W71 authored test/recipe. Production was read-only. No game data,
binary/disassembly, original-engine execution, git commands, nested agents,
schedules, boots, aggregate build, or production edits were used. The requested
private scope supersedes the fleet aggregate requirement; no aggregate or tree
guard acceptance is asserted.

Acceptance SHA256s:

```text
9404ee8bc708047e26feb6cc9029c8429198bea056efeed4949d85a546cf4f82  runtime/include/d2r/excel_preflight.h
87e977f461b665f05b8b5d7bba79f52fd25752240cc147eddde232c74e0cdf96  runtime/src/excel_preflight.c
7dd724182d8550ffca1fdd33930be887c2d56ed728581af319b218d9d5a5a4a3  runtime/include/d2r/excel_parsed_input.h
b11c654cb43b0e7540231792c2c02a97fceb36d5578138d1bb26ba74303dd5f6  runtime/src/excel_parsed_input.c
30aa9b51a7b4938738a3a31636755a6f3dd0ec5b2826e1fba22eb6fa8ddd4bb2  runtime/include/d2r/excel_schema_input.h
88860ce36e7c6804e275481aafb99f6ec7a726fafb671931d7d65d4353d78b77  runtime/src/excel_schema_input.c
8c17f67db6f410886c1982614fbf94d2605ac5790b40d968b60323a9eba9e8e2  runtime/include/d2r/excel_compile.h
beb357d47e913607f267534ced1db37a7efbbde15dbb2ff43511acf480a3b324  runtime/src/excel_compile.c
af97aba446d897d00f2405abf5994819c67720d4fd54a47776425ed0073d61db  tests/astra_wave71/preflight_test.c
315fb1f04486d46bd46ee6e4b037ae81ca727b31a4862f68bf0366c74b245594  tests/astra_wave71/recipe.py
```

All 22 frozen inputs (including contracts and independent harness) are enumerated
in `build/w72-preflight-review/run-8r1lxim7/inputs.json`, SHA256
`715cf70ee669a968b0b8d1aca46a7cce87e3c5250e4e853ddf6f30770745e0f2`.
The unchanged authored recipe's 17-input manifest matches W71 exactly:
`6afc74c7cafa14f7cf3f8cf0d37f7b0d294620306e6df892d8d0f832f3e65a54`.
Changes to this closure require renewed acceptance.

## Findings

1. **Disposable isolation and failure cleanup.** The wrapper creates a new
   empty host collection per compilable invocation and reaches its destructor
   on every exit. Early argument/type-22 failures allocate none. There is no
   static mutable state or external collection parameter. The compiler frees
   private parsing/mapping/record allocations on failure and publishes only a
   completed bin; the wrapper additionally discards a successful bin on count
   mismatch. The authored allocation sweep fails every allocation reached by
   its composed linker fixture, including failures after slot/entry creation,
   then verifies input-only allocation counts and a fresh successful call.
   Thirty-two registration-then-number failures also leave fresh IDs afterward.
   This is exhaustive for the fixture's reached allocation sites, not every
   possible input or process allocator behavior.
2. **No guest execution or mutation.** Only host register/resolve functions are
   installed in a zero-initialized callback structure. Missing/filter hooks
   stay NULL. The fifth schema operand is an opaque host collection key, never
   dereferenced or invoked. The complete standalone link closure contains no
   guest dispatch or memory-write facility. The bridges read checked arena
   offsets and publish owned host copies. The independent probe uses opaque
   UINT32_MAX identities and checks parsed bytes, descriptors and name storage
   remain unchanged through preflight. No runtime entry is installed.
3. **Type 22.** Every descriptor is scanned before collection creation or
   compiler invocation. A type-22 descriptor returns UNSUPPORTED with row
   SIZE_MAX and its schema column even when missing from the source header or
   when there are zero rows. Independent tests cover present-empty, present
   zero-row, absent nonzero-row and absent zero-row cases at schema column 1;
   all assert zero allocation calls. Invalid top-level arguments still return
   ARGUMENT first; the unconditional type policy concerns valid bridge outputs.
4. **Row/header semantics.** Parsed bridge output preserves source order,
   blank rows, cells and counted survivors, and excludes exact first-cell
   Expansion. Compiler source-order registration therefore cannot refilter an
   accepted row; case variants and suffixes remain data. The NULL filter hook
   adds no policy. Registration is row-major source-header order before all
   references; writes otherwise retain compiler descriptor order. Authored
   tests reverse header/descriptor registration order and assert exact output,
   blank rows, near-Expansion survivors, missing defaults and empty schemas.
   Count mismatch returns FORMAT and frees output rather than selecting or
   repairing rows. The independent mismatch probe deliberately changes only
   row metadata and is a defensive-path test outside accepted-input usage.
5. **Error and ownership contract.** Output is cleared before validation;
   callers must release prior output and obey nonaliasing/readable immutable
   input preconditions. The local error supports a NULL error argument and is
   otherwise copied to the caller on every exit. Wrapper errors use SIZE_MAX
   coordinates except the type-22 schema column. Compiler statuses/coordinates
   are passed through: NUMBER for bad numeric text, SCHEMA for invalid field
   spans, UNSUPPORTED for unsupported types, CALLBACK for host linker failures
   (including callback allocation failures), MEMORY for other allocation
   failures. There is no remapping of callback failures to MEMORY. The
   independent probe checks optional error, argument coordinates and defensive
   FORMAT cleanup. Successful output survives both input releases; bin free
   clears fields and permits repeated/NULL release.
6. **Precise acceptance limit.** OK means compilable with one empty disposable
   collection. A lookup miss can succeed with UINT32_MAX narrowed to its field
   width. The independent two-call probe first registers Alpha/Beta, then
   observes Alpha missing in a later reference-only call and Beta assigned ID
   zero in another call. Thus prior registration success cannot certify a
   dependent table's IDs, initialized dependency state, original guest linker
   contents, or original-engine bytes. No persistent session, callback ABI,
   rollback of guest mutations or guest compilation guarantee is supplied.

The bridge caps bound input scanning, not arbitrary output resource consumption:
caller-supplied stride still determines count-times-stride allocation under the
compiler's overflow checks. This helper is not a general hostile-host-pointer
validator or a configurable memory-budget gate. Overlapping descriptor semantics
remain those of the compiler and are not an engine-equivalence claim. Tests ran
on aarch64; 32-bit arithmetic was inspected, not executed on a 32-bit target.

## Verification

Executed from repository root:

```sh
nice -n 10 python3 build/w72-preflight-review/review.py > build/w72-preflight-review/verification.log 2>&1
```

Exit 0. Frozen tree: `build/w72-preflight-review/run-8r1lxim7/source/`.
The unchanged authored recipe executes from that root, so its artifacts are
private beneath `source/build/w71-excel-preflight/run-ep5y8gym/`. Its own
commands.json records compiler versions and exact compile/run argv, stdout,
stderr and return codes. The outer commands.json records its invocation and
all independent probe commands. inputs.json, outputs.json and drift.json
retain hashes and zero live/frozen drift. Configurations were strictly serial,
nice 10, C11/-O1/-g/-Wall/-Wextra/-Werror. Each build/test had a 60-second bound;
the outer authored-recipe process had a 300-second total bound. GCC and Clang
both ran normally and under ASan+UBSan with leak detection and halt-on-error.
No sanitizer diagnostics were emitted.

Every authored configuration printed:

```text
PASS: composed primitive bytes, blank rows, missing defaults, input/output ownership
PASS: all supported linker types, source-header order, lookup miss, fresh IDs, exhaustive allocation failures
PASS: repeated post-registration failures, family conflict, unsupported callback/type/key, bounds, arguments, zero rows
PASS: no retained allocations or state; authored standalone preflight only
```

Every independent configuration printed:

```text
PASS: independent cross-table misses, fresh IDs, input immutability, optional error, count-mismatch cleanup, type22 empty/missing/zero matrix before allocations
```

Final summary:

```text
INPUTS_SHA256=715cf70ee669a968b0b8d1aca46a7cce87e3c5250e4e853ddf6f30770745e0f2
PASS: authored matrix + independent probe matrix; 22 frozen inputs; live/frozen drift 0
```

The independent probe reuses W71's authored arena constructors and allocation
wrappers by including the frozen test under a renamed main; its additional
assertions are independent of W71's test main. The unchanged authored main runs
separately in the authored matrix. All fixtures are authored, not game data.

## Handoff

No production changes proposed. Accept only this standalone closure. Guest ABI
and cooperative stop, guest slot lifetime/mapping, dependency initialization,
direct/indirect interception and fallback, destination copy, repeated driver
passes/teardown, build/runtime binding and original post-compile index acceptance
remain separately owned integration work. Preflight success cannot authorize
runtime activation or fallback after a guest callback has partially mutated state.
