# W77 standalone Excel guest callbacks

Status: implemented, UNINSTALLED, awaiting root review. No compiler, dispatcher,
CPU, winshim, runtime owner, generator or build-system modifications. No original
engine execution, real PE input, image activation or callback ABI equivalence
claim. The authored C guest bodies test marshaling and lifecycle contracts;
their linker algorithms are fixtures, not replacement engine implementations.

Read FLEET/README, W55_EXCEL_LOADER_PLAN, W46_LINKER_SEMANTICS,
W74_EXCEL_COMPOSED_CORPUS and current CPU/dispatch/session/memory contracts.
Subsequently read W76_EXCEL_IMAGE_BINDING after root reported its independent
38-file static verification complete. W76 establishes version-specific static
facts; it does not certify a live callback closure or install this bridge.

## Surface and restrictions

`d2r_excel_guest_callbacks_create` copies explicit configuration and returns a
host-only opaque context. `table` exposes a borrowed `d2r_excel_callbacks`;
`status` exposes its sticky failure/stop state; `entered` conservatively reports
any dispatch attempt; `destroy` frees only the host context, after quiescence.
There is no reset, fallback, registration, activation, image default, hidden
arena, guest allocation/destructor, guest linker mirror, or object-pointer cache.

Only these callback descriptors are admissible (auxiliary must be zero):

- Type 10, offset 0, configured packed slot: stack object/code, RET8 contract.
  Checks the input code against space-padded/truncated first four cell bytes.
  Preserves that code rather than publishing the returned registration ID.
- Type 17, offset 0, configured string slot: ECX object, EDX guest scratch,
  no stack arguments, plain RET contract. Publishes returned EAX.
- Type 13, offset 2, configured packed slot: stack object/code/flag **1**,
  RET12 contract. Publishes EAX including valid `UINT32_MAX` misses.

Wrong callback entry, types, slot identities, offsets, auxiliaries and invalid
arguments fail before dispatch. Callback column names and row numbers do not
establish driver/schema identity; the upstream adapter must validate complete
schemas, stride, origin, destination and the preflight before any registration.
Primitive compiler fields/missing-header defaults remain the compiler's concern.
Missing/filter hooks are NULL. This is deliberately not a generic linker bridge.

Every call checks the original CPU/arena/session binding and target-table entry,
then uses a checked read of the selected guest slot. Null, inaccessible or
obviously overlapping object headers fail; no pointer survives the call.
The 16-byte RW header check is only an accessibility guard. Object family,
initialization, allocation capacity, tree/entry backing ranges and liveness are
upstream/guest obligations. In particular, a stale nonzero slot is not proof of
an initialized live linker. Original loaders retain ownership and must serialize
publication/replacement/destruction with callbacks.

Scratch is explicitly caller-borrowed, 1..65536 bytes including NUL. The full
host cell plus NUL must fit; an oversized string fails without copying or guest
entry. No host text pointer reaches guest registers or stack. A checked guest
buffer write copies bytes verbatim, leaving normalization/truncation to the
guest. The guest must consume/copy text before returning and may never retain
the scratch address. Scratch contents remain unspecified after a call, may be
reused on the next call, and are not erased during stop/cleanup. Caller must
ensure scratch is disjoint from **all** guest data/backing storage and other
contexts, beyond the slot/header/stack overlaps checked here.

Caller supplies the actual guest stack bounds. The current ESP and the entire
argument/sentinel frame are checked before `d2r_call_guest_ex` writes anything.
Caller must provide sufficient stack for deeper calls. Slot readability, object
header RW access and string scratch RW access are checked on each relevant call,
under external serialization through the following access. This does not pin
memory against concurrent mapping changes. The bridge retains no guest memory
ownership and does not create a worker, join a worker, or settle terminal arenas.

## CPU, outcomes, failures and lifetime

Only a non-NULL cooperative session binding is accepted. The installed closure
must be genuinely audited/certified through the existing CPU admission API;
the bridge never manufactures certificates or invokes target function pointers
directly. `d2r_call_guest_ex` is the only guest-entry path. It handles current-CPU
nesting and ESP restoration. The bridge additionally restores the complete
8192-byte outer register file, including flags/FPU/SIMD, after either ordinary
outcome. Session stop lives outside that register file and is never reset.
Callbacks may run from host code or from the same current guest CPU; another
current CPU is rejected. Memory/session binding must remain immutable throughout.

Every error returns nonzero without publishing `*value`. Failures latch and
prevent subsequent calls from replaying mutations. Same-context reentry rejects
the inner callback and poisons the outer result, even if guest code ignores the
inner error; an observed cooperative STOPPED outcome takes diagnostic precedence.
A preexisting stop prevents guest entry. Stop during any of the three operations
leaves mutation intact, restores outer registers and publishes no result. A
compiler invocation consequently aborts with `D2R_EXCEL_CALLBACK` and no partial
bin; callers inspect bridge status/session outcome to distinguish stop from other
callback failures. No EAX sentinel is used to infer stop or failure.

This is an externally serialized, single-thread context. No concurrent calls,
CPU rebinding, table mutations, destruction or cross-context scratch sharing are
supported. Same-context nested callbacks are rejected; callers must also exclude
nested compilation through a second context on these resources. CPU/session,
arena, table/certificates, scratch, stack, guest objects and callback-table users
must remain alive until unwind. A failed context is not reusable, and creating
a fresh context is not permission to replay on partially mutated guest objects.
The load owner must abort and perform its existing cleanup; this library performs
neither rollback nor guest cleanup.

## Dispatcher boundary and remaining integration conditions

The existing dispatcher safely supplies the selected ordinary-return/cooperative
outcome boundary without cross-owner changes. It does **not** expose the callee's
final ESP: it restores caller ESP before returning. Therefore this bridge cannot
independently detect a callee that reaches the sentinel using an incorrect RET
cleanup. The entry ABIs/complete callable closure must be validated upstream.
Tests assert authored entry ESP, argument order and registers and use the stated
RET cleanups; they do not prove a live image's cleanup behavior.

The dispatcher also allows trap hooks to return or escape; neither is an error
channel this bridge can safely recover. This API requires fatal traps and
audited ordinary unwind: returning traps, longjmp, cancellation and pthread_exit
through the bridge are unsupported. No recovery/trap hook is installed or
replaced. After an escaping fault, callers may not reuse this context/CPU.
If a future integration requires recoverable nonlocal faults or runtime stack-
cleanup verification, stop at that separate dispatcher/owner proposal rather
than claim support or add a local bypass.

W76's exact image SHA256 is
`0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
For that image, static callback VAs are packed registration `0x006BE8D0`,
string registration `0x006BEC40`, packed lookup `0x006BE7D0`; slot VAs are
packed `0x00963C9C` and string `0x009647EC`. These facts are **documentation only**,
not code defaults or an enabled config. Upstream must validate the actual image,
relocation/live slot identities, audited translated closure, lifetime/scratch,
origin/schema restrictions and direct/indirect replacement/fallback wiring.
W55's different 1.14d addresses must not be substituted. W76 static routing
acceptance does not establish dynamic callback, record/index or cleanup
equivalence. Runtime ownership, build integration and activation remain unclaimed.

## Verification

The recipe freezes the authored test, itself and the exact production C/header
closure into a unique private directory. All four builds/executions are serial,
nice 10, C11 `-Wall -Wextra -Werror`, with 90-second compile and 20-second run
bounds. GCC and Clang each run ordinary and ASan+UBSan configurations. Sanitizer
availability is separately probed; a probe failure is explicitly a skip, never
acceptance. Real test failure is fatal. No dispatch/CPU/memory implementation is
mocked, and no PE is loaded. Exact commands, versions, stdout/stderr and statuses
are retained in `commands.json`, with source and evidence SHA256 manifests and
live/frozen drift checks.

Tests cover the three ABI argument layouts, full register restoration, strings
copied into guest scratch including its exact maximum fitting length, guest key
lifetime after scratch reuse, case/empty/space semantics in the authored guest,
packed padding/truncation/collisions/misses, both slot replacements, invalid
config/types/slots/aux/offsets/code, null/overlapping/out-of-range object pointers,
slot/object/scratch/stack protection changes, stack bounds, missing target and
changed session, pre-stop and all three in-call stops, reentry and combined
reentry/stop, sticky non-replay, and nested current-CPU restoration. Compiler
composition compares full authored monmode/monseq bins, retains packed mutation
on the second pass and verifies no partial bin after a stop.

A strengthened entry-ESP assertion initially used a stale harness expectation
for compiler-driven callbacks in `run-z39zszd_` and failed. The harness now tracks
caller ESP independently for all three shapes; no production change was needed.
Final verification/evidence follows.


Run from repository root:

```sh
nice -n 10 python3 tests/astra_wave77/excel_guest_callbacks_recipe.py
nice -n 10 python3 tools/repo_guard.py tree
```

Both commands returned zero. The following output appeared for each of `gcc`,
`gcc-asan-ubsan`, `clang`, and `clang-asan-ubsan` (none skipped):

```text
PASS: three ABIs, packed padding/truncation/collision/miss, string copy/dedup/boundary, live slots, full CPU restore
PASS: type/slot/aux/offset, code, bounds, permissions, null/overlap objects, stack, binding and sticky rejection
PASS: explicit config validation, no defaults, no legacy entry
PASS: pre-stop and all in-call stops, unchanged outputs, retained mutations, no replay, reentry poison, nested dispatcher restoration
PASS: authored two-table compiler composition, full expected bins, second pass side effects, stop abort has no partial bin
PASS: W77 authored guest callback bridge (UNINSTALLED)
```

Final seal output:

```text
FROZEN: 17 inputs; live drift 0; frozen drift 0
INPUTS_SHA256=b7f954f577606005c60dd656a6fda1ddfbf9f160f67eec9d69f2b1b0e8111721
EVIDENCE_SHA256=2869b665891c7f9d7d6caa744bd873e8f6de76f8db2b0a9fea4365b533086eeb
EVIDENCE=build/w77-excel-guest-callbacks/run-g2evoomu
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

No nested agents, git writes, generic aggregate builds or shared build artifacts
were used. Narrow authored verification supersedes the generic fleet build rule.
Next: root reviews this bounded API and evidence before any integration work.
