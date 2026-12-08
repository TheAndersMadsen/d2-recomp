# W55 dependent Excel loader integration plan

Status: research deliverable complete; runtime integration remains unimplemented.
Production was read only. No boot, aggregate build, new binary export, dataset
sweep, git write, scheduler, or delegated agent. Applied ghidra-analysis before
reading retained decompilation. Derived evidence remains in ignored build/.

## Decision and real consumer

Implement the first runtime slice at the compiler call made by the existing
Excel driver, restricted to monmode's registration schema and monseq. Preserve
the original driver, parser, file I/O, linker constructors/destructors, and
monseq's post-compile index. Specifically, adapt the call to 1.14d compiler
0x006BD780 from driver 0x006122F0 (calls at 0x00612405 and 0x0061256B), using
`d2r_excel_compile_source_order` and guest-backed callbacks. This is a proposal,
not an installed replacement or a claim that the current 1.14b build uses these
addresses.

The concrete consumer is loader 0x00659C60: it publishes records at 0x0096C7A8,
record count at 0x0096C7B0, then builds its sequence index at 0x0096C7B4 with
index count at 0x0096C7B8. Initialization 0x00619300 calls preparation
0x00612750 before reaching 0x0065A400 -> 0x00659C60. Intercepting the compiler
leaf lets this actual loader consume native-compiled records immediately.
Do not replace all of 0x0065A400: it also loads unrelated tables, including
type-22 custom writers. Do not replace preparation as a whole either.

W50's suggested caller-owned host collection is sufficient for a host pair
compiler, but insufficient as a game adapter: `excel_compile.c` explicitly
uses host lists, not guest object layouts. Native pointers cannot be written
into guest globals. Other original consumers still need the real guest
linkers. The minimal mixed-runtime integration should therefore use the
existing callback interface to operate on the original guest objects, not
introduce a second unsynchronized authoritative linker collection. W50's
host collection remains the acceptance reference and scratch preflight state.

## What exists now

`runtime/src/excel_compile.c:compile_impl` accepts raw TSV, builds header/row
mapping, registers before resolving, and returns a malloc-owned bin containing
a four-byte count followed by records. `d2r_excel_compile_source_order` selects
source-header registration order. No new field type is needed for this pair.
`d2r_excel_builtin_schema` exposes experience, lvlmaze and itemratio only;
adding names to that function does not connect any runtime caller.

Read-only search of runtime/platform/tools found no production caller of
`d2r_excel_compile_source_order` outside its definition. The current real-pair
consumer is `tests/astra_wave50/excel_real_pair_test.py`, using ctypes and
retained JSON schemas. That test is evidence, not a loader installation.

`platform/host/game_runtime.c:d2r_game_runtime_prepare` installs launch targets
and a fixed set of import lanes; none is Excel. `d2r_register_shim` resolves
DLL imports, whereas the functions above are internal game code.
`runtime/src/cpu.c:d2r_dispatch` consults the target table, but
`tools/recomp/pcodelift.py:emit_call` emits direct C calls for selected lifted
functions. Updating only `g_d2r_targets` would miss direct callers.
`tools/recomp/build_game.py:lift_all` rejects duplicate generated/native entries;
its existing native audit support covers build-owned thunks, not arbitrary
replacement of a lifted compiler. This registration work is a real blocker.

## Persistent slots, passes and teardown

The preparation schema is one descriptor: code/type 10/aux 0/offset 0,
stride 4, slot 0x0096BC5C. Preparation creates the packed-code object with
0x006BD040 and stores registration records separately at 0x0096BC58.
The later full monmode loader at 0x0065AEF0 uses stride 52; it is outside the
slice and must remain on the original path.

Monseq has stride 6: sequence/type 17/offset 0/slot 0x0096C7AC;
mode/type 13/offset 2/slot 0x0096BC5C; frame, dir, event/type 4 at offsets
3, 4, 5, with auxiliary zero throughout. Loader 0x00659C60 constructs its
own string linker before calling the driver. Each descriptor's fifth u32 is
a guest SLOT ADDRESS; dereference that slot to obtain the guest object.
Resolve it at callback time, rather than caching it across loader generations.

The driver 0x006122F0 does not create/reset linkers. Its retained control flow:

- Compile/write flag 0x0096C8B4 nonzero: read TXT, parse, compile, write bin,
  release temporary compile allocation.
- Independently, load flag 0x00744308 zero: read TXT and compile for the
  returned runtime records. Nonzero: read bin and obtain its count instead.
- Consequently (compile/write, binary-load) = (0,1) makes zero compiler calls,
  (0,0) one, (1,1) one, and (1,0) two per driver invocation. These are static
  control-flow facts, not newly executed loader-mode tests.

Both calls in the two-pass case see the same guest objects. Do not reset a
session at the bin write or at the return from an individual table. String
17 registration deduplicates; packed-code 10 registration advances count and
resolves collisions, even when output record bytes remain unchanged. Do not
memoize the second pass by returning the first bin: that would skip side
effects. Preparation creates the mode linker only under compile/write;
(0,0) therefore cannot be assumed to initialize the mode dependency. Preserve
original behavior or explicitly reject unsupported initialization histories;
do not silently synthesize a fresh mode linker.

Preparation cleanup 0x00612EA0 destroys the mode object through 0x006BD0B0
inside the compile/write branch. Monseq cleanup 0x00659DE0 calls record-release
0x006125C0 and destroys its string object when its record pointer is nonzero;
it separately frees its index. Retained decompilation clears the counts but
does not show all pointer globals being cleared. It does not establish
idempotent teardown. Do not run either destructor twice, or infer complete
teardown ordering from W50's ownership export: its 0x006194A0 entry is a
Dungeon allocator, not the table teardown coordinator.

The proposed adapter borrows guest objects and destination storage only during
a call. Original loader cleanup retains ownership; the host session frees only
its own buffers. On guest stop/failure after registration has begun, abort that
load and let its owner clean up. Never fall back and register again on partially
mutated guest objects. Full application reinitialization/teardown order remains
an acceptance blocker; the small authored host test below is not its proof.

## Minimal implementation and exact proposed ownership

These are future assignments, not changes made by W55. Allocate them to owners
explicitly; do not let multiple lanes edit the generator or runtime owner.

1. Excel adapter owner: new `runtime/include/d2r/excel_game_adapter.h` and
   `runtime/src/excel_game_adapter.c`. Implement a narrowly named
   `d2r_excel_game_compile` entry and context create/release functions. Context
   binds one verified image/arena and guest-call capability, owns bounded
   per-call scratch, and records in-flight/failed state. It does not own the
   game linkers. Match only the two descriptor shapes above, the verified
   driver origin and a zero-initialized destination. Retain the original leaf
   under a separate generated symbol for unmatched calls. Do not match by
   table name alone, and do not add a general table registry.

   Decode the five-u32 descriptors through checked guest reads, copy bounded
   names, validate terminator/stride/offsets and the two allowed slot identities.
   The live guest schema, not a private JSON file, reaches the public compiler
   as `d2r_excel_schema`. W50 schema facts are the allowlist and test oracle.

   The leaf receives a parsed object, not raw TXT. Its retained layout is
   header buffer at +0, row buffer at +4, row count at +8, column count at +12;
   cells are NUL-separated and row endings retain LF. Implement a bounded
   parsed-input adapter that preserves source header order and empty cells,
   reconstructing canonical TSV for the existing compiler. Check row/count
   agreement, guest ranges, total byte limits, headers, numeric cells, and
   terminators before any guest mutation. Reject the slice before mutation
   if canonicalization is not lossless (including quotes, embedded delimiters,
   duplicate headers, or a surviving row that would be filtered again).
   Original parsing already handled Expansion rows; never apply a second
   unverified row policy. Preserve missing headers versus present-empty cells.
   This bridge has not been implemented or proven against the real parsed pair.

   Preflight compilation with disposable host linkers validates the strict
   compiler profile without changing game objects; discard its output/state.
   Then compile with callbacks using the original guest objects. For type 10,
   call 0x006BD230 with object/code, RET 8; type 17 calls 0x006BD5A0 with
   ECX=object and EDX=guest scratch string, plain RET; type 13 calls
   0x006BD130 with object/code/flag 1, RET 12. Preserve outer CPU state and
   propagate cooperative stop; never pass a host string pointer to guest code.
   W46 supplies these ABIs. No guest-object serialization is required.

   Verify output count/size, copy only `bin.data + 4` for `count * stride` bytes
   into the original guest destination, then free the host bin. The original
   driver still owns record allocation, bin count framing, I/O and release;
   the monseq loader still builds its 12-byte-per-sequence index. The compiler
   leaf itself has five stack arguments and RET 20 (24-byte observed stack
   movement includes return address). Do not infer the driver's ABI from its
   incomplete Ghidra return signature.

2. Translation owner: `tools/recomp/build_game.py`; change
   `tools/recomp/pcodelift.py` only if required by the selected-symbol mechanism.
   Add one opt-in, image-pinned compiler replacement with an original fallback
   symbol. Both direct calls and indirect targets must reach the wrapper;
   fallback must reach the original body without recursion. Keep original
   linkers and all unmatched schemas lifted. Extend cooperative certificates
   and source hashes for this specific native body and fallback closure.
   Merely passing an extra object to the linker or merging a target table is
   insufficient. Private generation first; only boot-lead updates shared game
   artifacts. No full rebuild is requested by this plan.

3. Runtime owner: `platform/host/game_runtime.c` and, if configuration is
   necessary, `platform/host/game_runtime.h`. Bind the concrete Excel context
   before guest entry, only when the launch closure advertises the verified
   adapter. Release scratch/context after `d2r_game_runtime_quiesce` succeeds
   and before dispatch/arena retirement. Retain it while worker join is busy.
   Integrate with the existing prepare rollback/retire ledger; no separate
   generic session framework. `game_media_session_prepare` already calls this
   runtime owner, so it does not need an independent Excel owner. Legacy
   boot_probe/storm_harness bypass this preparation and remain unsupported
   until their owner explicitly binds the adapter.

4. Test/build owner: new focused `tests/astra_wave55/excel_game_adapter_test.c`
   and a private retained-pair runner; Makefile owner registers that exact
   closure. Platform build owner wires the two adapter files and
   `runtime/src/excel_compile.c` into the selected host/Apple closure as needed
   (`platform/host/host.mk`, `platform/apple/CMakeLists.txt`, and
   `platform/apple/cmake/TranslatedGame.cmake`). Do not treat the existing
   standalone Excel test targets or C++ header gate as runtime registration.

The compiler implementation/header need no semantic change for this route.
If parsed-to-TSV adaptation cannot preserve the bounded pair, stop and propose
a separately reviewed parsed-row compiler entry; do not quietly broaden this
lane into parser replacement or general schema loading.

## Required acceptance before activation

First recover/map the exact compiler, caller, slot and callback addresses in
the launch PE/translated closure. All addresses above are 1.14d evidence;
W50's matching 1.14b monseq bin does not establish 1.14b code addresses/ABI.
Then test wrapper entry via both a direct lifted call and dispatch, and verify
fallback on the stride-52 monmode schema and an unrelated schema.

Run the retained two-table corpus through actual parsed-input/schema/guest
callback adapters. Compare all 68 registration bytes and all 6,064 monseq bin
bytes to W50, slot counts 16 and 60, and native-produced destination records
as consumed by the unchanged monseq index builder. Compare index contents,
counts and pointer ranges to original loader execution, not only the bin.
No post-load gameplay consumer has been exercised by this research lane.

Exercise all four driver flag combinations and compare original/native call
counts, linker counts and returned records. In particular execute both passes
of (1,0), with bounded allocator support: repeated packed registrations may
reach capacity growth that W50 did not test. Cover cleanup after success,
failed preflight, failure after a guest registration, stop, and a second full
initialization. Establish the real cleanup coordinator/order with a focused
query if retained evidence is insufficient. Missing preparation must not be
misreported as successful resolution just because missing IDs are valid 255.

Remaining blockers are the parsed-input bridge, mixed-ABI guest callback bridge,
image mapping, direct-call replacement/fallback registration and certificates,
runtime binding/build closure, index equivalence, and complete repeated-load
cleanup verification. Raw file I/O/cache-writing replacements, a host mirror
of every guest linker, type-22 adapters and full 36-table support are not needed
for this slice and are not claimed.

## Bounded evidence and verification

Retained evidence read: `build/astra-d2common-schema/pass2.json` (driver),
`pass3.json` (parser/compiler), `pass5.json` (preparation/monseq loader),
`build/w50-excel-real/ownership.json`, `cleanup.json`, and W50 sealed inputs
and comparison. No Ghidra service call or new export was needed.

Private authored probe: `build/w55-excel-loader-plan/lifecycle.c`.
It compiles two authored code rows and two sequence rows, repeats the pair on
one host collection, frees it and tests a fresh collection. It proves that
identical output does not imply an unchanged linker count. It does not execute
original teardown, original repeated passes, or a guest adapter.

Command (GCC and Clang strictly sequential, each nice 10; private outputs):

```sh
nice -n 10 python3 build/w55-excel-loader-plan/verify.py
```

Actual output:

```text
RETAINED: 6 relevant W50 input hashes match; no oracle rerun
PASS: authored repeat code count 2->4; sequence count 1->1; output unchanged; fresh lifecycle loses both mode IDs
PASS: authored repeat code count 2->4; sequence count 1->1; output unchanged; fresh lifecycle loses both mode IDs
FROZEN: 16 input hashes; drift 0; GCC/Clang sequential
EVIDENCE: build/w55-excel-loader-plan/run-uotpi0yy
```

The run retains input SHA256s and exact compiler/run argv, return codes and
stdout/stderr. Six relevant W50 hashes, including the current compiler source
and header, still match the sealed W50 inputs. W50's original oracle result
is inherited, not rerun or enlarged. No aggregate green claim is made.
