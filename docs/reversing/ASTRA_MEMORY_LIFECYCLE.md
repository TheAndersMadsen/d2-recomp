# Address-space and PE cleanup lifecycle

The 2026-10-07 repair keeps 4 KiB guest permission checks and data-only host
mappings. Production must call `d2r_mem_reserve()` and handle NULL. The legacy
calloc fallback is not evidence that a production arena is available on Apple.

## Error and ownership contracts

Region operations return 0 on success, -1 on an ordinary rejected or restored
operation, and `D2R_MEM_FAILED` (-2) when host permission restoration fails.
The latter is terminal: `d2r_mem_failed()` is true, both mapped/free queries
return false, host-pointer queries return NULL, guarded accesses trap without
touching memory, and further region operations return -2. Restored shadow bytes
are not an assertion that host protection was restored. Previously acquired raw
pointers must not be used after this error. There is no recovery API; stop guest
execution and destroy the arena. Mutation and pointer use require external
serialization, as before.

Successful unmap attempts `MADV_DONTNEED` only on whole host pages whose guest
reference count is zero, after all protection changes succeed. Advice failure
is best effort and does not undo the logical unmap. Remapping still explicitly
zeros newly mapped guest pages. A neighboring live 4 KiB page prevents discard
of its entire 16 KiB host page. This is not a Darwin footprint guarantee.

Every PE image record is attached to its arena using an allocation-free intrusive
owner node. Successful `d2r_pe_destroy()` unmaps, detaches and frees it. A -1
unmap failure retains the handle for retry; -2 retains it until terminal arena
teardown. Failed loads still return -1 and NULL output: if their cleanup fails,
their inaccessible records remain arena-owned until arena destruction. The error
string identifies retained cleanup. No additional allocation is needed to retain
ownership. Shared thunk marker pages remain process/arena lifetime resources.

`d2r_mem_destroy()` now returns 0 on success and -1 on host `munmap` failure.
Failure retains the memory object and every attached image record for retry.
Successful arena destruction releases all attached records and invalidates all
image handles. Stop dispatch and clear image references before destroying it.
The two destroy functions now return `int`; existing statement calls compile,
but callers should consume errors when continuing with the same arena.

Absent DLL entrypoints retain the zero sentinel; present entrypoints are rebased.
The ordinary PE self-test includes an inert DLL fixture for this contract.

## Verification and limits

Evidence lives in `build/astra-fleet-wave2-20261007/address_space_pe_cleanup/`.
`before.json` records original source/header hashes; `candidate.json` records
frozen candidate inputs. `results.json` contains exact targeted compiler/run
commands, exit statuses and output. Run from the repository root:

```sh
python3 build/astra-fleet-wave2-20261007/address_space_pe_cleanup/verify.py
make -C build/astra-fleet-wave2-20261007/address_space_pe_cleanup/candidate -j1 poc test runtime
```

Normal and ASan/UBSan builds pass address-space failure tests, PE cleanup tests,
existing address-space self-tests and existing synthetic PE tests. Injected
failures cover allocation/reservation, every single protection-call failure,
persistent map/protect/unmap rollback failure, ordinary PE destruction,
failed-load cleanup, initial-map poisoning and failed host arena release with
retry. Allocation counts verify retained records are eventually freed. Prior
sources fail repaired assertions for terminal rollback, absent entrypoints,
destroy ownership, failed-load ownership and initial-map ownership.

The native runner is Linux ARM64 with 16 KiB pages. Its bounded 8 MiB residency
probe reports reserve=0, map=512, unmap=0 resident pages; live-neighbor and remap
checks pass. The 4 KiB run models protection/discard operations and is not a
native 4 KiB kernel test. No unsafe access is needed for the negative controls.

The frozen private `make poc test runtime` gate passes. It includes peers' frozen
source, so it is separate from own-scope tests and is not root's authoritative
shared-tree gate. An initial incomplete private copy lacked the metadata
catalogue; the completed snapshot passes. The portable core check also passes
via direct compilation of the frozen CMake core inventory. CMake itself is
unavailable (`cmake: command not found`). No Apple SDK/device, CMake acceptance,
WinMain/menu, game build, private asset, or generated game-code claim is made.
The existing PE test explicitly skips absent private game inputs.

## Quiescent dispatcher lifecycle (round 3)

`d2r_dispatch_remove_image(img)` unregisters all occurrences of an image and
invalidates the binding cache before PE destruction. It returns 0 if found,
-1 for NULL/not registered; it does not free or dereference the image. A failed
PE destruction leaves an unregistered cleanup handle. Do not re-register it
unless intentionally resuming a healthy process under external serialization.

`d2r_dispatch_shutdown()` drops registered image pointers, cached bindings and
pop counts, shims, contracts, arena reference, lifted targets, unresolved hook,
CPU trap hook/user, statistics and the calling thread's current CPU pointer.
It is idempotent and frees no caller-owned object. `d2r_dispatch_init()` retains
its prior semantics: it does not imply shutdown/reset. The contract validator,
including enum-255 rejection, and ec4d012 pthread CPU cleanup are unchanged.

Neither function establishes quiescence. The host must disable guest entry and
callback producers, stop workers cooperatively, join them, and drain callbacks
before changing dispatch state. Returning from a nested callback is necessary;
simply clearing its registration does not stop a callback already running.
On **each surviving native thread** bound to the arena, call
`d2r_teb_install(NULL)` before releasing the arena. In particular main must do
this after worker joins. Winshim rebinds to the thread-local native TEB, so a
non-NULL `d2r_teb_current()` afterward is expected. Shutdown deliberately cannot
unbind other threads, discover external CPUs or enumerate raw arena pointers.

The caller must clear every `cpu.mem` and stale register context, raw arena/TEB
pointer and callback context explicitly. Keep a separate arena/image cleanup
owner until release succeeds. Clear memory trap hook/user with
`d2r_mem_set_trap(mem, NULL, NULL)` if their lifetime ends before a cleanup retry.
These calls do not reset unrelated adapters or PE thunk allocation.

A concrete final owner cleanup, after the host has established quiescence and
reset the adapter references described below, is:

```c
/* All worker joins and callback drains have completed. Arena still lives. */
d2r_teb_install(NULL);               /* on main; other survivors did likewise */
d2r_dispatch_shutdown();
memset(&cpu, 0, sizeof cpu);         /* repeat for every caller-owned CPU */
raw = NULL;                        /* repeat for every cached raw pointer */
d2r_mem_set_trap(owner.mem, NULL, NULL);

/* Optional explicit image release; shutdown already unregistered images. */
if (owner.img && !d2r_mem_failed(owner.mem)) {
    int rc = d2r_pe_destroy(owner.img);
    if (rc == 0) owner.img = NULL;
    /* -1 retains this handle for an ordinary retry or arena cleanup.
     * -2 retains it for terminal arena cleanup ONLY; do not resume execution. */
}
if (d2r_mem_destroy(owner.mem) != 0)
    return CLEANUP_PENDING;         /* owner persists; no reinitialization */
owner.mem = NULL;
owner.img = NULL;                   /* ALL remaining attached images are gone */
/* Never dereference/destroy the former image records here. */
```

A retry operates only on retained failed objects: do not repeat destructors
for successfully freed images. Never clear the terminal arena flag. A terminal
arena's final host release may be retried after `munmap` failure, but its region
operations and image-unmap attempts must not be treated as recoverable.

## Constructor boundary and separate design proposal

`arena_new()` now allocates its object and both shadow tables before `mmap`.
Thus metadata allocation failure needs no `munmap`; a reservation failure frees
only metadata. Injected allocation failures 1/2/3 combined with an armed host
release failure leave zero mappings/allocations and make zero release calls.
This extends the bounded reserve-constructor guarantee only.

**Residual:** `d2r_mem_create(size)` still returns NULL after initial map failure
and discards the result of its attempted destroy. If map and final host release
both fail, its existing pointer-or-NULL API cannot return the retained cleanup
object without treating failure as success. No full constructor failure-path
coverage or repair is claimed. Do not use this convenience API for production.
Use explicit `reserve`, retain its result, then `map`, checking both region and
final destructor results. The calloc fallback remains a legacy test facility.

A separate proposed API, not implemented in this package, is
`d2r_mem_create_owned(uint32_t size, d2r_memory **out)`, returning a distinct
create-status enum: `READY` (out usable), `FAILED` (out NULL, no resources), or
`CLEANUP_REQUIRED` (out retained, must only be destroyed; inspect terminal status
for diagnostics). Always initialize out to NULL; on initial map failure, attempt
release and transfer the handle through out if release fails. The caller must
persist that handle and must never execute on `CLEANUP_REQUIRED`. This requires
new call sites; the old pointer-or-NULL wrapper cannot promise the same ownership
without changed semantics, a documented fail-fast policy, or an explicit global
quarantine design. Those alternatives need separate review and tests.

## Required caller integration outside this package

The audit covers C callers under runtime/platform/tests plus emitted harnesses
under tools/recomp. Its line-number inventory is in the round-3 artifact
`caller-audit.txt`. Only the six assigned files were edited. The following are
concrete edits for their owners, and **block safe in-process restart/product
arena teardown** wherever the corresponding subsystem was initialized:

- `platform/host/boot_probe.c` (active owner): route successful return, preflight
  return and setup/load failures through an owned cleanup object. Stop new
  callbacks and join guest workers before teardown; a trap/signal path without
  proven quiescence must terminate the host, not free a live guest arena. Keep
  reporting/tracing complete before clearing dispatch stats/hooks, and close
  trace/file buffers through their existing owners. Add the sequence above,
  preserve arena/image handles on failure and return a distinct cleanup error.
  Its current exit-only paths do not establish reusable process shutdown.
- `tools/recomp/build_game.py`, `emit_harness`: check reserve before
  `d2r_mem_set_trap`, check image registration, and emit owned cleanup at every
  post-reserve return. Clear the static CPU and temporary buffers, check destroy
  results and null attached images after successful arena release. Do not change
  the independently accepted contract emitter/guard behavior. Scenarios that
  reuse one still-live arena need no intervening process shutdown.
- Hosts using User32/GDI must stop message/timer/input/presentation callbacks,
  then call `d2r_user32_reset()` and **also**
  `d2r_user32_set_memory(NULL)` while the arena is live: reset alone leaves
  `g_arena`. Release platform backend contexts only after callbacks drain.
- Hosts using misc adapters must call `d2r_misc_reset()` before image release;
  its separate `g_img` list is not the dispatch list. Clear process-exit hook/user
  via `d2r_kernel32_process_reset()`. Clear text environment-block references
  via `d2r_kernel32_text_reset()`, and socket cached arena/buffer generation via
  `d2r_socket_stub_reset()` before another process starts. Reset other initialized
  lane state through `d2r_kernel32_boot_reset`, `d2r_kernel32_files_reset`,
  `d2r_advapi_reset`, and the existing lane-specific APIs as applicable.
- Once all workers have actually stopped/joined, invoke
  `d2r_kernel32_sync_reset()` while guest synchronization storage is still live,
  then `d2r_registry_reset()` to clear tracked Winshim process state, including
  heap/VM/command-line/environment arena references and exception filter. The
  latter joins tracked threads but its cancel flag only prevents pre-start
  execution; it does not cooperatively stop an already running guest. Do not
  use reset itself as proof of quiescence. These frozen implementations are
  unchanged here; terminal-arena adapter cleanup beyond the tested dispatcher/
  PE sequence remains a separate integration review requirement.
- `runtime/src/dispatch_test.c`, `tests/astra_wave2/dispatch_contract_test.c`,
  `tests/glm_wave1/thread_cleanup_test.c` and adapter fixtures should replace
  partial shim/contracts/init(NULL) cleanup with explicit main unbind followed
  by shutdown, CPU/raw-pointer clearing and checked destructors. The thread
  cleanup fixture already unbinds/joins, but retains dispatch image references.
  Apply the same exit sequence to boot/process/files/memory/GDI/audio/advapi
  fixtures and the acceptance harness before reusing the native process.
  `tests/astra_wave2/winshim_semantics_test.c` already unbinds main, but
  `init(NULL,NULL,0)` still installs the resolver and is not shutdown.
- `platform/apple/checks/core_check.c`: replace convenience create with explicit
  reserve + checked map, clear its CPU and check destroy. Its current passing
  portable check does not prove production reservation availability. Other
  standalone CPU/loader tools should check destroy and retain cleanup ownership
  if they continue; one-shot process exit is not evidence of in-process reuse.

After successful old-arena release and all image registries are empty, a host
may reset the global PE thunk allocator with `d2r_pe_reset_thunk_region()` before
loading the next process. Do not reset it while other live images still use it.
The dispatcher supports a single process at a time; this is not concurrent
multi-arena lifetime management. Full product restart requires all applicable
caller/adapter steps, not merely the two new dispatcher APIs.

## Round-3 evidence and root gate

Evidence directory:
`build/astra-fleet-wave4-20261007/dispatch_memory_lifecycle_round3/`.
`before.json` freezes prior inputs; `candidate.json` pins test inputs;
`suite-results.json` and `final-results.json` record exact commands and outputs.
`verify.py` runs the targeted normal/sanitizer suites and three prior-source
negative controls. `final_verify.py` verifies final lifecycle additions, existing
reviewer probes, the complete synthetic PE fixture and portable core linkage.

The lifecycle test links actual Winshim (no fake TEB). It covers worker return
and nested callback completion before join, main TEB unbind, stale image/cache
removal including duplicate registration, default CPU trap restoration, resolver
removal, ordinary PE cleanup retry, terminal arena permanence, failed host release
with retained image records, successful release without double destruction and
a second process deliberately reusing thunk addresses. Caller CPU/raw references
are explicitly zeroed; they are not automatically discovered. Allocation counts
and unsuppressed ASan/UBSan/LSan verify final cleanup. The existing independent
thread regression covers 32 normal returns, 32 ExitThread exits, 64 nested
callbacks and eight deferred cancellations. The contract suite covers 19 cases,
including the enum-255 guard. Native runner: Linux ARM64, 16 KiB host pages;
4 KiB failure-suite runs are modeled, not native kernel proof.

Root must wire `tests/astra_wave2/dispatch_lifecycle_test.c` with
`address_space.c cpu.c dispatch.c pe_image.c winshim.c`, `-pthread -lm` and linker
wrappers for **calloc, malloc, realloc, free, mmap, mprotect, munmap** (one
`-Wl,--wrap=NAME` per symbol). Keep the existing allocation/protection/release
wrappers in the earlier suites and retain terminal-state expectations. Run
normal and `-fsanitize=address,undefined -fno-omit-frame-pointer` configurations,
with `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1`. Assertion-enabled builds are required.

Initial test-driver invocation omitted the page-size argument to the failure
suite; that driver error and its correction are preserved in `initial-run.log`.
The supplemental reviewer harness also needed its established explicit return
adaptation after renaming main; only the private fixture copy was adapted
(`supplement-initial.log`). An initial PE run skipped its absent synthetic generator; the final verification
includes the frozen generator and synthetic fixture. Private game inputs remain
absent and skipped. No game build, broad sweep, Apple SDK/device, reservation
availability on Apple, actual menu progress or authoritative root gate is claimed.
Root alone wires Makefile/tests, integrates caller-owner changes after independent
review and runs the shared-tree gate. The lifecycle API implementation is ready
for review; safe product teardown remains blocked on that integration.
