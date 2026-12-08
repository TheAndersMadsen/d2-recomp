# Cine surface mutation integration review — wave42

Review complete for the frozen authored sources in
`build/w42-memory-gate-review/verify-dl5s6jqt/src/`; production remains read-only.
The owner implements its documented opt-in contract. This is **not approval to
activate borrowed cine surfaces in the existing runtime**: the arena mutation
actors below do not collectively participate in its gate. No within-contract
owner defect was established. Missing participation is an integration blocker,
not evidence that the standalone owner's mutex fails.

## What is actually pinned

`platform/host/cine_surface_owner.c:121` takes the supplied normal, nonrecursive
mutex before identity/token/thread/access validation and retains it through the
synchronous callback return. The callback descriptor and memory access are
borrowed only for that scope. `lock` returns a generation token and releases the
mutex; it does not retain a pin until `unlock`. Administrative protect/release/
close take the same mutex and invalidate the active token before mutation.
A failed unmap retains allocation authority for retry without restoring the lock.

`runtime/src/address_space.c` has no implicit connection to this mutex: region
operations, owner-list attach/detach and destruction require external
serialization. `can_access` and `host_ptr` are observations, not pins. Arena
lifetime hooks execute **after** successful backing release in `destroy`; they
invalidate handles but cannot protect an in-flight user of that backing.
Memory recovery admission blocks destruction during a recovery scope but does
not gate region mutations or provide a cine callback unwind protocol.

External protect under the same gate cannot overlap the callback; RW over the
entire exact capacity is rechecked at next entry. It does not invalidate the
token: a later RW restoration can admit that token again. Owner `protect`
invalidates it even on failure. External unmap/remap of the allocation is
forbidden even under the gate: only owner release/reallocation changes its
allocation generation. Same address and RW pages cannot prove storage identity.

All callers must keep gate/context alive, arrange API-caller quiescence before
owner destruction, prohibit callback reentry/nonlocal exit/cancellation, and
serialize pixel writers/readers as needed. The pin is not exclusivity against
arbitrary guest stores. `cine_graphics_lock.h` separately requires serialization
of graphics/provider calls: its `current`, `spec`, and `closing` fields and the
bridge token read are outside the owner's mutex. Administrative concurrency
supported by the raw owner does not automatically extend to that wrapper.

## Mutation actors requiring participation

Line anchors below refer to the frozen snapshot; function names are the stable
integration targets. Hold a single arena gate across the complete
check/reserve/mutate/publish-or-rollback transaction, including retries. Covering
only the final `mprotect`/`unmap` call leaves admission and metadata races.
Actors proven to finish before publication or after complete quiescence may use
that lifecycle exclusion instead; make that exclusion explicit.

- **Win32 VM:** `runtime/src/winshim.c`, `d2r_VirtualAlloc` (1594),
  `d2r_VirtualFree` (1653), `d2r_VirtualProtect` (1714). Their implementation
  reaches `vm_commit_span` (700), `vm_commit_pages` (1390, 1401–1402),
  `vm_decommit_pages` (1458, 1470, 1477), and protect (1705), including rollback
  copies. The private recursive `g_shim_lock` is not the cine gate. Adoption
  belongs at shared native entry/transaction boundaries, not only kernel32
  adapters; native callers bypass those adapters. VM queries and raw accesses
  that depend on these transactions also need the external discipline.
- **Heap and logical reuse:** same file, `heap_init_region` (911),
  `heap_try_grow` (975), `d2r_HeapDestroy` (992); entrypoints `HeapCreate`,
  `GetProcessHeap`, `HeapAlloc`, `HeapReAlloc`, `GlobalAlloc` and `GlobalReAlloc`
  can reach creation/growth. `heap_realloc_impl` (1187) allocates, copies and
  frees the old block; `heap_free_impl` (1129), `HeapFree` and `GlobalFree` recycle
  ownership without unmapping. Gate coverage must include that entire
  transaction if heap storage is ever borrowed. Current cine owner cannot adopt
  heap blocks; keep them excluded. Host `realloc(g_vm/g_pieces)` is registry
  metadata growth, not arena backing relocation. `d2gfx_driver.c:265` reallocates
  a native presentation shadow, also not this guest allocation.
- **Worker stack/TEB:** `winshim.c`, `d2r_CreateThread` calls `vm_commit_span`
  and maps TEB at 2216. Failure unwind and `thread_release_resources` (1998)
  call `thread_unmap` (1990; both attempts). Include creation, detached-worker
  exit and grouped join cleanup. Never hold the gate across native join or a
  condition wait needing a guest worker to progress. The active dispatch owner
  alone may change dispatch; this review makes no such edit.
- **Loader/datafile:** `runtime/src/pe_image.c`, `commit_thunks` (551),
  `d2r_pe_load` (635, 686, 692, 711), `d2r_pe_load_datafile` (741, 746, 752),
  `d2r_pe_destroy` (761). Include failure rollback and owner-list publication/
  detach. `runtime/src/misc_adapters.c:390` loads datafiles and
  `datafile_close:56` destroys them; startup-only image loading does not exclude
  these runtime callers.
- **Lazy/fixed runtime regions:** `runtime/src/cpu.c`, `d2r_cpuid:458`;
  `runtime/src/user32shim.c`, `scratch_alloc:122`; `runtime/src/dispatch.c`,
  `d2r_thread_setup_main:470,472,473`; `runtime/src/d2gfx_driver.c`,
  `d2r_d2gfx_install:961`. Include first-use checks, map, zero/write and state
  publication. Preinitialization can remove lazy mutations only if repeated
  setup/reset is also excluded during borrowing.
- **Audio:** `runtime/src/dsound_adapters.c`, `d2r_dsound_init:410` and
  `d2r_dsound_shutdown:451` map/unmap the fixed page. Its audio mutex does not
  participate in the cine gate. Stop/join output outside the arena gate, then
  gate memory cleanup with a consistent audio-lock order.
- **Cine binding:** `platform/host/cine_binding.c`, `binding_open:67`,
  `close_entry:45`, plus create/destroy attach/detach. The surface bridge does
  not automatically gate binding object allocation or closure. Stage decoder
  work outside the gate where possible, then recheck/reserve/map/publish under
  it. Decoder close and arena lifetime callbacks need a no-reentry contract;
  do not blindly surround arbitrary decoder callbacks with the gate.
- **Whole-arena teardown:** `platform/apple/apple_resources.c`,
  `d2r_apple_resources_destroy:18`; `platform/apple/app_main.c`, retained-arena
  cleanup at 287. These paths need a gate surviving the arena and all surface
  objects, plus existing stop/join/TEB-unbind/dispatch-reference clearing before
  destruction. Do not treat a successful guest-thread join alone as proof that
  provider/graphics API callers are quiescent. Resource preparation/load at
  `apple_resources.c:76` is an explicit prepublication phase candidate.

The source scan also found isolated setup/check actors:
`platform/apple/apple_arena.c:19,25`, `platform/host/storm_harness.c:792`,
`tools/perf/driver.c:37,38,55`, `tools/perf/micro.c:45`,
`tools/recomp/difftest/harness.c:312,389,448,457`, and authored generator
`tools/recomp/build_game.py:820,830`. They need no new cine lock while using
separate, unpublished arenas. If composed into a surface-bearing arena, their
setup/map/reset/destroy paths need the same discipline. No generated game output
was inspected, regenerated or executed. `address_space.c` constructors map before
publication; direct API users remain responsible for their own gate adoption.

## Range ownership and lock ordering are separate requirements

A free shadow page does not establish a free VM reservation. Surface allocation
checks `d2r_mem_is_free` but does not consult winshim's reservation registry.
An uncommitted reservation therefore must be excluded by the integration's
allocator. Conversely, `heap_init_region` accepts a fully mapped span for legacy
compatibility, and some fixed-region map paths accept identical protections.
The gate serializes these calls but does not prevent ownership collisions.
Reserve a dedicated range in the common address plan, exclude all VM reservations,
heaps, loader/thunk, scratch, audio, TEB/stack, graphics and binding-object bands,
and retain that reservation through failed cleanup. Account for page rounding,
not only the visible pixel extent. Do not infer disjointness from current RW
queries or supply geometry from a movie as native allocation authority.

Use one gate per shared arena, not per surface. Disjoint guest ranges are not an
adequate substitute: host pages can contain multiple guest pages, mapping code
updates host reference/protection metadata, and rollback failure terminally
invalidates the whole arena. Multiple surface owners must use the same gate.

A proposed gate outside `g_shim_lock` requires auditing every existing internal
shim-lock caller and other subsystem mutex. Adding an inverse acquisition in one
helper can deadlock. Establish and check a single order before enabling it; do
not replace the owner's nonrecursive gate with the recursive shim lock. Owner
APIs acquire their gate themselves, so call them without already holding it.
Do not call owner release while holding a generic mutation gate transaction;
serialize the higher-level operation separately, then use the owner API.

## Bounded integration plan and acceptance

1. Add an opt-in arena integration context with gate lifetime, active/closing
   state, range reservation authority and a written lock order. Leave existing
   modes unchanged. Route surface creation only through this context; reject
   absent participation instead of silently claiming a pin.
2. Adopt that context in the transaction families listed above, starting with
   VM/heap and worker cleanup, then loader/lazy regions, audio and cine binding.
   Prove prepublication/quiescent exclusions for remaining setup actors. Keep
   original return values, failure retention and retry semantics.
3. Route surface resize/reset/free exclusively through owner APIs. Keep heap
   adoption unsupported unless allocator lifetime generations/invalidation are
   separately implemented. Serialize wrapper/provider state independently and
   forbid raw descriptor retention beyond callback return.
4. Add integration tests against actual adopted entrypoints: hold a real owner
   callback open with a condition handshake; request VM protect/free, worker
   cleanup and teardown; prove the shared gate is busy and mutation completes
   after return. Add range-reservation collision rejection and heap-reuse tests
   only when those paths are integrated. Verify rollback remains inside the
   transaction and failed cleanup retains authority. No sleep-based race tests.
5. Root integrates and reviews the complete participation list before any cine
   activation. This review neither changes the accepted frozen early Linux
   gameplay closure nor makes a macOS/iOS release claim.

## Focused verification

No new `surface_mutation_review_test.c` was added. The existing real
owner/address-space fixture already exercises scoped concurrent release,
protect, close, gated arena teardown, external gated protect/RW restoration,
allocation-generation invalidation and retry. Repeating it under a new name
would not verify the missing production adoption. No deliberate ungated memory
race or out-of-contract stale-pointer access was executed.

Exact command: `python3 build/w42-memory-gate-review/verify.py`.
Accepted unique frozen run: `build/w42-memory-gate-review/verify-dl5s6jqt`.
`manifest.json` hashes frozen inputs; `commands.json` records exact compilation
and execution commands; `*-compile.log`, `gcc.log`, `clang.log`, `san.log` and
`drift.json` retain results. Each compiler ran sequentially with `nice -n 10`,
C11, `-Wall -Wextra -Werror`, pthreads and the original unmap retry wrapper.
Clang ASan/UBSan used leak detection and nonrecovering sanitizer failures.
Each of GCC, Clang and sanitizer executions printed:

```text
surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
input drift: []
```

The drift line was printed once after all three executions. To reproduce without
the private helper, use the portable frozen-source recipe in
[CINE_SURFACE_OWNER.md](CINE_SURFACE_OWNER.md), changing the output root to your
own unique build directory. No aggregate builds, boot, installs, git writes,
production edits or nested agents were used. These focused passes establish
only the reviewed owner's contract, not safe runtime-wide composition.

Final drift audit found one concurrently changed review input:
`runtime/src/dispatch.c`. Read-only diff inspection found only early returns
following three diagnostic traps in `worker_entry`; the main stack/TEB/PEB
mapping sites and gate-adoption findings are unchanged. The compiled owner/test/
address-space closure has no drift. `final-drift.json`, `dispatch-final.diff`
and `dispatch-final-sha256.json` retain that distinction; the original snapshot
and its successful zero-drift run were not overwritten. No dispatch edit was
made by this worker. Final repository guard output:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
