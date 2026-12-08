# W55 production primary adapter

2026-10-08 — w55-primary-adapter

Implemented the separately owned adapter proposed by W54, grounded in committed
87a8441008ece10173a9b8465504a7dcc8048625. The four runtime/runtime-session inputs
and W54 review match that commit byte for byte (private baseline.json). Existing
runtime, CPU, dispatcher, Apple and session sources remain read-only. No boot,
activation, arbitrary lifted-object certification, git writes, aggregate build,
schedule or nested agent was used.

## Contract and integration

`platform/host/game_primary.c/h` supplies an opaque one-shot primary adapter for
the existing Apple run callback used by runtime-session composition. Create on
the prepare owner thread, using a PREPARED runtime and its dispatch arena. It
borrows the already prepared shared guest session, and copies entry/arguments
from the existing launch spec. It creates no second runtime/session/stop owner.
The runtime, arena and shared session must outlive adapter release/destruction.

Pass `d2r_game_primary_run` and the adapter to the existing Apple start API, or
invoke it from a caller wrapper that performs other authored primary duties.
Execution belongs to the primary caller thread, which must differ from the
prepare owner. It rejects owner-thread entry and repeat invocation. The adapter
uses an atomic one-shot/completion state; this is NOT a native-join witness.

The adapter checks that all three fixed main stack/TEB/PEB ranges are free before
mapping: the existing map API is idempotent for same-protection mappings, which
must not silently transfer ownership. It records each successful acquisition.
The existing `d2r_thread_setup_main` cannot expose its partial acquisitions, so
this adapter reproduces only its three mappings and CPU/TEB initialization; it
reuses the existing CPU, session, TEB and explicit guest call APIs for everything
else. A future checked setup helper could consolidate this small duplication.
Mapping/query activity must be externally serialized; primary setup precedes
child admission through guest code. No setup failure accesses an uninitialized
CPU or installs a partial TEB.

`d2r_call_guest_ex` owns current-CPU and ESP restoration. The adapter binds a
fresh local CPU to the prepared guest session, saves/installs/restores the TEB,
unbinds the CPU and clears it on ordinary return. It consumes EAX only for
RETURNED, preserving all 32 bits separately from the callback's enum result.
STOPPED never fabricates an EAX result. The certified closure must return
normally: cancellation, pthread_exit, nonlocal trap escapes and longjmp are
outside this adapter's contract. Native blocking services still need explicit
wake/completion policy; the adapter does not make stop asynchronous cancellation.

Use `d2r_game_primary_result_read` on the owner after actual primary join. Inside
the existing composition `release_resources` hook, call
`d2r_game_primary_release`, propagating PENDING/FAILED. READY permits adapter
destruction followed by caller image/arena cleanup. Runtime/session destruction
stays in the existing composition. Release checks owner thread and RETIRED
runtime phase; it does not substitute that phase or its own finished flag for
proof of actual native joins. Successful region releases latch. A failed unmap
retains that region and all later regions for retry. The adapter neither unmaps
on the run thread nor retires runtime dependencies there. Unstarted release
requires the composition's proven abort/failed-start path and no future start.

## Authored proof

`tests/astra_wave55/primary_adapter_test.c` adapts the W53 authored fixture into
an actual production-adapter consumer. It executes the authored PE's import
thunk and registered `authored.dll!Spawn`, then the certified nested callback.
The callback creates real grouped running and suspended children, publishes an
entered gate and remains active until stop. Primary/import/callback all consume
ordinary explicit outcomes. Only the authored primary, child and callback are
certified for this closure. The native CreateThread primitive is called directly
inside the audited authored callback; baseline kernel32 import certification is
neither claimed nor added. No Blizzard bytes are involved.

The fixture proves:

- Runtime-owned and borrowed sessions; stop bridge and owner-polled Apple stop;
  stop arrives while the nested callback is active; EAX remains untouched on
  STOPPED. Real primary join failure retains PREPARED runtime, and actual retry
  join precedes child, producer, output, media and resource completion.
- Running blocked child BUSY, child native join failure/retry, suspended
  resume-and-wait and close-before-run policies; real output/producer joins;
  producer/media PENDING, FAILED and invalid statuses; unmap and arena-destroy
  failure retention; unstarted abort and actual Apple pthread-create failure.
- Adapter allocation refusal; RETURNED with copied arguments and full-width
  EAX; stop-before-entry; failures at map 1/2/3 and TEB host-pointer acquisition;
  foreign pages in each of the three ranges are preserved.
- Every owned partial-setup region can fail cleanup, retain its mapping, and
  succeed on retry. Per-region attempt counters prove completed unmaps are not
  repeated. Cleanup starts only after an actual pthread join and runtime
  retirement. Every setup case restores an installed prior TEB and non-NULL
  outer current CPU. The outer CPU uses a separate authored legacy harness;
  the adapter's entry always uses the prepared cooperative session.

The extra setup fixture performs real runtime preparation/quiescence/retirement
and real pthread join; the composed fixture additionally exercises the actual
Apple/runtime-session teardown path. Neither is a gameplay or native-device
playback proof. ASan/UBSan are not ThreadSanitizer or exhaustive race proof.

## Verification

Command (exit 0):

```sh
nice -n 10 python3 tests/astra_wave55/recipe.py > build/w55-primary-adapter/latest.log 2>&1
```

Final evidence: `build/w55-primary-adapter/verify-vdpoafrv/`.
Three sequential GCC, Clang and Clang ASan/UBSan lanes at nice 10, C11,
-Wall -Wextra -Werror, compile timeout 180s, execution timeout 25s and fixture
alarm 20s. All 22 scenarios pass per lane (four composed plus 18 setup/retry
cases). Repository source/header/recipe/review inputs are frozen with manifest;
command JSON, logs, output hashes and drift report are retained. System headers,
toolchain executables and external SDL library bytes are not pinned.

Actual selected output (scenario lines appear in each compiler lane):

```text
INPUTS_SHA256=b73a7913a401dc9829bbf2a6ab57f3d4ecfca970d8611d7d595e3c02b83748e3
PASS mode 0: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS setup=0 cleanup-failure=0: real join, TLS restored, checked retained regions
PASS setup=4 cleanup-failure=3: real join, TLS restored, checked retained regions
LIVE_DRIFT=[]
```

Initial private GCC attempt exposed an omitted authored import contract in the
new setup fixture; corrected before the final green run. No production workaround
was needed. Earlier private run trees are retained as development evidence.

`nice -n 10 python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Scoped whitespace check (including new files) passed. No aggregate make was run,
per explicit task scope.

## Cross-owner proposals / remaining limits

1. Terminal address-space rollback (`D2R_MEM_FAILED`) invalidates all region
   operations and prior host pointers. The adapter retains its arena borrow and
   acquisition ledger and reports FAILED indefinitely; ordinary unmap retry
   cannot resolve a terminal arena. This exceptional path is not fault-injected
   or claimed recovered here. Address-space/runtime owners should define a
   checked whole-arena destruction recovery witness after all native joins and
   runtime retirement, then an adapter operation consuming that witness to clear
   now-invalid region ownership. Do not treat an unverified caller boolean as
   proof or dereference the arena after successful destruction. This needs a
   cross-owner lifetime contract before implementation.
2. `dispatch.c:d2r_thread_setup_main` still has its original unchecked partial
   mapping behavior for existing callers. If other callers need this feature,
   dispatcher owner should expose a checked acquisition ledger/helper and have
   this adapter consume it. No change to the old ABI or other callers is made.
3. No production start wiring or build registration was changed. An activation
   owner may add this source to its owned build and supply the adapter via the
   existing run/resource callbacks only after exact reachable guest/import/
   callback closure audit. Blanket certification remains rejected. Existing
   lifecycle owners remain responsible for join witnesses and service wakes.

Status: adapter and focused authored proof complete; terminal-arena recovery and
real-game activation remain explicitly outside the accepted ordinary-outcome
slice. Next: independent review of these frozen inputs and the ownership contract.
