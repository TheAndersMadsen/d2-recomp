# W61 primary host integration brief

2026-10-08 — w61-primary-host-integration. Research complete; implementation and
real-game activation are not accepted by this report.

The smallest next implementation is an **opt-in portable primary host owner**
that composes the existing runtime, primary adapter and runtime-session APIs.
Use an authored, media-free, ordinary-return closure first. This is executable
host lifecycle code with a focused caller, not a new guest execution mechanism.
Do not add it to Apple startup or remove the Apple game gate in the same change.
W60's primary terminal repair is present at observed HEAD
`1bca78726d5f049fdee4930d1bf305c2f3bbca14`; its four key source hashes match the
current snapshot below. That repair does not discharge earlier child/media owners.

Read FLEET.md, fleet/README.md, W60, the product startup/cleanup contracts, and
the source closure recorded below. No applicable AGENTS.md was found. W32/W31
are historical proposals: their suggested longjmp/process-exit path and old
cleanup ordering must not replace today's ordinary-return composition.

## Current concrete seams

- `game_primary.c:d2r_game_primary_create/run`: requires a PREPARED cooperative
  runtime and its dispatch arena; copies entry/arguments, then on a different
  thread creates the main stack/TEB/PEB, binds the shared session, calls
  `d2r_call_guest_ex`, restores TLS and returns SETUP_FAILED/RETURNED/STOPPED.
  It does not call `d2r_apple_session_checkpoint`: the Apple session parameter is
  unused. It is not a pause, save, presentation or native-service wake adapter.
- `game_runtime.c:validate/prepare`: validates digest syntax and loaded geometry,
  not cryptographic identity, reachability or certificate completeness. Entry
  must equal the loaded PE entry and appear in sorted targets. Prepare owns the
  global token and a real child group; it only borrows arena/image. A non-NULL
  runtime on failed prepare must retire before resources can be discharged.
- `game_runtime_session.c:adopt/drive/fence/cleanup`: consumes runtime and an
  unstarted Apple session. Its completion fence invokes the actual child barrier,
  then the producer hook. Its cleanup orders media release, Apple destruction,
  runtime retirement, checked resources, then runtime destruction/token release.
  Retain a documented runtime borrow for the resource hook before adoption;
  never drive runtime lifecycle independently after adoption.
- `game_session.c:d2r_game_session_try_join` calls `pthread_join` after the done
  flag; the flag alone is not the fence. `apple_session.c:try_join` invokes the
  composition fence only after that join, then closes output and detaches input.
  Join also covers native TLS destructors, which may extend its duration.
- `app_main.c:SDL_AppInit/import_finished` creates an unstarted Apple session
  and updates readiness only. `poll_completion`, the quit branch in
  `SDL_AppIterate`, and `SDL_AppQuit` all directly use Apple join/destruction.
  They cannot drive an adopted runtime-session: its fence requires its own
  `driving` guard, and session borrows can disappear during resource retries.
  `retained_arena` is the capability probe's failed-destroy handle, not a game.
- `boot_probe.c:main` still initializes dispatch and calls `d2r_call_guest`
  directly. `host_main.c` is a display demo. Neither is the missing product
  owner. `CMakeLists.txt` still refuses `D2R_APPLE_GAME` application launch.
- `game_media_session` is not the smallest route: it owns an opaque runtime,
  exposes only the spec/session, and has no runtime-borrow or immediate composed
  stop API for primary creation/control. It also adds MIX cleanup dependencies.
  Do not cast it, recreate a runtime, or infer capability from its target union.

## Executable next implementation assignment

Proposed ownership for the **next** worker (not permission granted by this
research): `platform/host/game_primary_host.c`, `.h`,
`tests/astra_wave61/primary_host_test.c`, and a private-output `recipe.py` in that
test directory. Existing runtime/primary/session sources remain dependencies,
not files to rewrite. Build registration remains a separate build-owner change.

Implement these proposed functions, all control operations on one creator/SDL
thread. Names here are a brief, not symbols that currently exist:

1. `d2r_game_primary_host_prepare`: take a **unique owning** raw arena handle
   and attached-image handle by pointer, a verified immutable launch spec, and
   the existing destination/lifecycle/input contexts. Allocate the host owner
   before consuming handles; on pre-acquisition refusal leave them unchanged.
   After acquisition clear caller handles and return a retained owner even on
   failure. A resource-owner borrow, including `apple_resources.memory`, is not
   acceptable input. Use runtime-owned certificates in the first fixture to
   keep guest-session disposal concrete; reject legacy/no-session launch.
   Create the USER32 host/backend and Apple session before runtime prepare,
   then primary adapter before runtime-session adoption. Keep explicit
   acquisition/phase bits and runtime/guest borrows for final result extraction.
   No guest, media or external producer may run during preparation.
2. `d2r_game_primary_host_start`: one attempt, only after successful preparation;
   borrow the composed Apple session and call `d2r_apple_session_start` with
   the concrete host and `primary_host_run`. That private callback calls
   `d2r_game_primary_run`, then publishes an atomic return notification and
   returns the same adapter status. Notification triggers stop/wake policy; it
   does not authorize result reads, teardown, or memory release.
3. `d2r_game_primary_host_stop`: call the composition stop bridge first, then
   the explicitly implemented service wake path. First guest code wins. For the
   first closure there are no native waits/children/producers to wake; prove
   that from its authored bodies and admitted callbacks. Do not invent a
   universal wake callback whose success purports to certify arbitrary services.
4. `d2r_game_primary_host_poll`: independently of quit or foreground, handle the
   return notification by requesting stop once (code zero only if no earlier
   guest code), pump the current borrowed Apple session if non-NULL, and call
   `d2r_game_runtime_session_poll`. Publish complete only on 1. Keep distinct
   setup/run result, EAX-valid flag, stop-code-valid flag and cleanup status.
   Treat 0 as pending, -2 as retryable retained failure, and -1 as an error with
   ownership retained. Never translate any negative status into permission to
   dispose the owner. After session destruction a pending resource retry has
   no session to pump. Do not cache its old pointer.
5. `d2r_game_primary_host_abort_unstarted`: forbid startup permanently. After
   adoption use the existing abort API, including after pthread-create failure.
   Before adoption, with proven no admission, perform the equivalent ordering:
   quiesce any retained runtime; producer/media cleanup; destroy unstarted Apple
   session; retire runtime; checked primary/resources; destroy runtime. Retain
   failed cleanup state. If runtime was never acquired, release only this owner's
   local allocations. A rejected repeat start must never select this path for
   an already started worker.
6. `d2r_game_primary_host_destroy`: refuses incomplete owners; on completion
   destroys the composition and host owner, never repeats an already successful
   release. External lifecycle/destination/input contexts survive until this
   succeeds. Preserve the final result independently of freed runtime/session.

Internal hooks must be real, narrow operations. `fence_producers` returns READY
under an enforced no-producer configuration for this first slice; it is not a
general no-op fence. `release_media` has no installed audio/gfx/cine to release
and must reject a configuration that secretly installs them. Keep the USER32
host until runtime retirement has cleared the backend; destroy it in resources
after Apple input detachment. UI event collection can continue while pending,
but must not read/write guest memory or admit a new producer after fencing.

## Exclusive arena authority and result discharge

In `primary_host_release_resources`, the composition already established actual
primary/child joins, producer fencing, output close, media release, Apple session
destruction and RETIRED runtime. Before releasing anything:

1. Read `d2r_game_primary_result_read` (only if started/finished) and copy EAX
   only for RETURNED. Read `d2r_guest_exit_code` from the retained guest-session
   borrow before runtime destruction. STOPPED is not EAX and the Apple callback
   result is the adapter enum, not the game's return value.
   Latch this snapshot before the first release attempt; retries must not read
   a destroyed primary or overwrite a previously saved result. Distinguish a
   guest-published stop code from the host's synthesized natural-return stop.
2. Clear external CPU/TEB/raw-pointer/service borrows and destroy the detached
   USER32 host. Keep callback/lifecycle contexts needed by the owner alive.
3. Transfer the host's sole arena destruction handle through
   `d2r_game_primary_take_arena(primary, &arena_owner)` on both healthy and
   terminal paths. Latch successful transfer; NULL afterward is expected.
   Transfer after joins/retirement is essential; pointer equality cannot prove
   exclusivity. Keep the image only as a disabled alias, never dereference or
   separately destroy it after transfer.
4. Call `d2r_game_primary_release`. A healthy-region error can make the arena
   terminal; retry the same primary, which then uses checked whole-arena
   destruction. Failed destruction retains primary/runtime/token/dependencies.
   Only READY permits nulling image/remaining aliases and destroying primary.
   Return READY only after all other checked resource work has also completed.
   Runtime destruction then disposes its owned guest session and releases token.

No-primary setup failure needs its own checked arena-destroy branch **after**
runtime retirement and proven no entry. Never bypass a live primary's ledger
by calling `d2r_mem_destroy` directly. Do not release an owned guest session
yourself; a borrowed guest session instead remains its external owner's duty
after all CPUs/callbacks/runtime have retired.

## Wake and completion policy needed beyond the first slice

Stop publication is not native cancellation. Inventory every reachable blocking
import and callback with its owner, admission gate, wake primitive, and actual
join. Wake on explicit stop, lifecycle stop observed on a tick, and natural
primary completion notification; continue main-thread input service until input
detachment. A naturally returned primary can leave children running, so waiting
until the producer fence to wake them is too late: the child barrier comes first.
Similarly a blocked primary must be woken before its completion flag can exist.

Paused Apple checkpoints are released by lifecycle stop; primary adapter code
does not insert those checkpoints. Suspended children need an explicitly audited
resume/abort-before-entry policy, and native condition/socket/file waits need
their own wake or bounded-return policy. Joining a finished thread can still
block in TLS cleanup; do not hold runtime/UI locks it needs. External producers
must close admission and actually join before fence READY. Output `close` must
join callbacks, not merely pause them. The first fixture must not rely on any
of these absent services. Deadline expiry reports retained failure; it must not
cancel, longjmp, force-free, or publish successful completion.

## Concrete blockers to Apple / real-game use

1. **Earlier terminal child cleanup can prevent retirement.**
   `winshim.c:thread_release_resources/thread_unmap` retains failed stack/TEB
   allocations. `d2r_thread_group_join_barrier` performs actual native joins but
   returns INCOMPLETE while either allocation remains. A terminal arena rejects
   ordinary region cleanup, so this can block the runtime before primary
   `take_arena` is legal. W60 does not prove recovery here. A separate winshim
   owner must design terminal allocation-authority settlement after actual joins,
   including group/member bookkeeping, before claiming whole-graph cleanup.
2. **Earlier terminal media cleanup is unproved.**
   `dsound_adapters.c:d2r_dsound_try_shutdown` retains failed VirtualFree records
   and requires unmapping its fixed page. `game_audio_try_close` stays pending;
   media-session resources never run until that closes. Output callback joining
   alone does not settle these allocations. Gfx/cine/service owners need their
   own terminal contracts too. No blanket terminal repair is established here.
3. **Apple resources has exclusive ownership, not a transfer API.**
   `apple_resources.h` explicitly makes memory/image caller borrows. Do not copy
   `resources.memory` into the proposed owner and declare it unique. Assign the
   resources owner `apple_resources.c/.h` plus its checks to add a narrowly
   documented move operation (proposed `d2r_apple_resources_take_arena`) consuming
   memory plus attached-image ownership, leaving a disabled/empty source only on
   success. Verify failed moves leave authority unchanged and no later resource
   destructor touches moved aliases. Until that exists, the next host accepts
   raw uniquely owned authored resources only; production resource transfer is
   a blocker, not an implicit struct edit.
4. **No verified reachable cooperative guest closure.** Pin the exact PE bytes
   loaded, all generated bodies/certificates, supplements/replacements, import
   contracts and actual final registrar/override order. Every reachable direct
   target, indirect target, import thunk, child entry, resolver and native-to-
   guest callback must have the correct ABI and ordinary-return cleanup. Check
   loops and post-call stop propagation in actual compiled bodies; address-only
   certification, target-table presence, preflight import counts, PE hashes and
   a `-ns` flag do not prove this. Unsupported capability currently traps rather
   than safely unwinding. USER32 still uses ordinary `d2r_register_shim`; the
   dispatch header explicitly excludes unaudited USER32/production CRT. A real
   path reaching these cannot inherit fixture acceptance. Native replacements
   and media target unions must be audited as actually installed.
5. **Product control/capture/save policy is missing.** Assign a later Apple
   owner `app_main.c:SDL_AppInit/import_finished/poll_completion/SDL_AppIterate/
   SDL_AppQuit` and proposed `apple_game_runtime.c/.h`. One owner must replace
   direct Apple lifecycle control in every started/quit/forced-exit path, freeze
   imported files, verify loaded-byte identity, supply sandbox/save routing and
   preserve pending dependencies. Rendering needs a real guest-side stable-pixel
   capture/present boundary; this primary adapter supplies none. Background pause
   and guest-wide safe points are absent, and `save_on_suspend` returns -1.
   Forced platform termination is not checked cleanup or restart acceptance.
   CMake remains gated until these are separately proven on the target platform.

For the next slice, enforce no reachable child creation, media, unresolved imports,
callbacks, suspension, native waits, escaping traps or nonlocal exits. Those
restrictions are why a media-free authored owner is implementable now and why
it is not a playable-game claim. Do not silently promote those assumptions into
product guarantees or mark certificates merely to suppress admission traps.

## Acceptance for the next worker

Exercise the new owner functions, not another test-local composition, with an
authored PE/entry and same compiled-body certificates. Cases: natural RETURNED
with EAX; STOPPED with first-wins code; primary setup failure; prepare failure
before/after runtime acquisition; adoption/pthread-create failure and abort;
repeat-start rejection; actual primary join/TLS-destructor delay and join error;
healthy release; primary-region terminal rollback; repeated arena destroy
failure then success; result retention and token busy until resource discharge;
exactly-once attached metadata and runtime-owned session destruction. An
unstarted failure must never enter the guest. Track real joins separately from
done notifications; each test needs a watchdog and normal-return cleanup.

Use a unique `build/<assigned-lane>/verify-*` directory, serial nice 10, C11
`-Wall -Wextra -Werror`, GCC and Clang plus ASan/UBSan, bounded compile/run
timeouts and fixture alarm. Freeze/hash exact source inputs and outputs and
report live drift. Do not build a shared archive, boot Game.exe, add global
registrations, change the shell, or enable media in this task. A follow-up child
or media fixture must explicitly leave terminal-retirement rejection visible
until those separate owners are repaired; it cannot declare resource READY.

## This research's executed verification

Only source inspection and a small authored source-observation audit ran. The
audit checks anchors/absence and records their line numbers, not C semantics or
behavior. No compiler/runtime fixture, W60 rerun, boot, device, binary analysis,
export, shared archive, aggregate build, git write, agent or schedule was used.
The task's bounded research scope overrides FLEET's aggregate-build default.

Commands (from repository root):

```sh
nice -n 10 timeout 30 python3 build/w61-primary-host-integration/audit.py > build/w61-primary-host-integration/audit.log
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

Actual audit output (exit 0):

```text
RUN=build/w61-primary-host-integration/review-9ve3m39t
INPUTS_SHA256=5fc1ecf6ffbc90034209a81a83fec48df5bb0a674d6e117fafff910f02937469
AUDIT_SHA256=4f57b2b1cdd3609314c0840f816003c92caa2d07bb8d3f4172a1bb9c400b291a
PASS source observations: 14/14; frozen inputs: 37
LIVE_DRIFT=[]
```

Exact reviewed key hashes:

```text
acd3d817b592b9e88f412ce20aaa2a3bfc864c6a96fd889a77b7fd311074982e  platform/host/game_primary.c
940f14499c565836e67285b97374b11a6f08b5c8f28a1268192ccf15ad3cc473  platform/host/game_primary.h
257a96a3526ca9f03e223b4d3fcccc5593020015c48fd878d60dad56e5df846d  platform/host/game_runtime.c
a8e19967f663e7f244c7b4d5ddd297df1d631d7e20aa21dc4f0b4260a9a16250  platform/host/game_runtime_session.c
9b31922f43974080a73628cf354cdbdbeb973a2e23ef97aefb0c219fa927ac85  platform/apple/app_main.c
0854e2de00d0112d9e8fb85bec2e3d0362c5af1c8c2850f4e9a12b3957f206e7  platform/apple/apple_resources.h
```

The private snapshot contains all 37 source inputs, full manifest and audit
results. Re-running creates a fresh directory/hash; it does not overwrite this
evidence. Status/outbox record final document verification and repository guard.
