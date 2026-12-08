# Product runtime startup and ownership contract

2026-10-07 — w32-product-runtime-contract. Design complete; product startup,
cleanup and restart remain unimplemented/unaccepted. This is a source review,
not a boot run. Production files were read-only. This brief's current ownership
supersedes older documents: **w31-town-exit owns boot/canonical**, w31-cine-bridge
owns decoderbridge, w28-identity-repair owns Apple CMake, w29-build-register owns
Makefile/check_all, w31-fixture-extension owns the portable runner, and
w31-headers-next owns the public-header checker. No applicable AGENTS.md was
found in the repository or physical ancestor directories.

## Decision and existing boundary

Extract the **loaded-PE-to-prepared-process transaction** from
`platform/host/boot_probe.c:main` into proposed
`platform/host/game_runtime.c` and `game_runtime.h`. It must actually initialize
this game's dispatch/contracts, process configuration and exact registrar set,
record acquisitions, and retire them; it must not be a wrapper around arbitrary
caller-supplied init/run/cleanup callbacks. Keep PE verification/loading in
`apple_resources`, worker/frame transport in `game_session`, and attached audio
close in `apple_session`. A small Apple owner then composes these concrete pieces.
The first extraction can be implemented without enabling Apple guest execution.

Current callsites explain the split:

- `app_main.c:SDL_AppInit` creates an unstarted session. `import_finished` only
  changes readiness/message. `retained_arena` is an arena capability-probe cleanup
  handle, not loaded product resources. Never substitute it for a resource owner.
- `apple_resources_prepare` scans the installation, verifies the same PE bytes it
  subsequently loads, then reserves/maps memory. It owns memory and attached PE
  records together; it opens no persistent MPQ handles. A failed destroy retains
  CLEANUP_REQUIRED. Its owner must survive even failed preparation.
- `boot_probe.c:main` loads PE, initializes dispatch/contracts, optionally installs
  native gfx, sets process paths/registry, registers lanes, sets cwd/input,
  performs import preflight, sets up the main guest CPU and calls `d2r_call_guest`.
  It installs process diagnostics/watchdog/atexit and has no runtime finalizer.
  Those process-only facilities do not belong in the product seam.
- `game_session.c:worker_main` marks done only when its callback returns. Join
  covers that pthread alone. `apple_session_try_join` then closes attached output
  and detaches input. Main-thread runtime retirement belongs after that boundary,
  before `app_main.c:poll_completion` publishes cleanup completion.

[PRODUCT_CLEANUP_CONTRACT](PRODUCT_CLEANUP_CONTRACT.md) identifies that missing
handoff. [AUDIO_ASYNC_LIFECYCLE](AUDIO_ASYNC_LIFECYCLE.md) demonstrates callback
quiescence on return from real SDL close using an authored Linux dummy-driver
fixture. Neither establishes guest-wide quiescence or an actual product callback.

## Accepted launch to preserve, with its limits

Read-only predecessor evidence is
`build/w29-world-gameplay/exit-route-i23f2vv6/command.txt` and
`frozen/build/exit/report.json`; the exact argv, registry records, provenance and
manifest are kept privately, not copied as vendor-derived content into this doc.
The w31-town-exit status/outbox paths were absent at review; this is the available
accepted predecessor, not a claim about that owner's newest run.

The report records entry `0x006854f2`, zero explicit guest arguments, command line
`Game.exe -w -ns`, guest module `C:\Diablo II\Game.exe`, cwd `C:\Diablo II`,
installer-seeded registry plus a private full-state save copy, and a sandbox root.
It uses the default game gfx path (no `--d2gfx native`), no added workaround,
and no requested extra registrar. Status is `guest-exit`, rc 0, not timed out;
strict acceptance is false with reason `status guest-exit`. The predecessor
status reports ExitProcess(0), unresolved 0, still level 1, with no town exit or
combat claim. Canonical archive identity in its manifest starts `7fcfcedf741c`;
seven supplements and the accepted frozen runtime closure are also dependencies.
A library filename or matching PE alone does not identify that complete closure.

The generated `boot_lanes.c` order is kernel32_memory, kernel32_process,
kernel32_files, kernel32_sync, kernel32_text, advapi, user32, gdi32, misc,
audio_stub, dsound (no primary registrar), import_gap, kernel32_boot,
socket_stub, winsock. The real functions use `d2r_register_audio_stubs` and
`d2r_register_socket_stubs`; do not synthesize singular function names.
All 14 callable registrars return int. Check their documented negative-failure
convention and record partial attempted registration; the probe currently logs
results and continues, which must not become product error policy.

This launch disables sound with `-ns`. It supplies no acceptance for enabling
DSOUND ordinals, native gfx, decoderbridge, Apple rendering or latest mutable
runtime sources. A portable product cannot inherit process `exit()` as success:
`kernel32_process_adapters.c:process_exit` defaults to host exit. Its existing
`d2r_kernel32_process_set_exit_hook` requires a **nonreturning** hook. Returning
from that hook traps; `pthread_exit` on the session worker also bypasses the
session done publication. Both would break the proposed lifecycle.

## Concrete proposed types and file responsibilities

Names in this section are proposed APIs, not existing symbols or tested code.

`platform/host/game_runtime.h` exposes an opaque `d2r_game_runtime` and a typed
`d2r_game_launch_spec`. The spec contains borrowed game target/count and import
contract/count pairs, entry VA/argument vector/count, command line, guest module,
Windows cwd, host sandbox root, and typed registry seed records. Validate counts,
identity/provenance and strings before global mutation; copy launch strings and
registry data into runtime-owned storage. Product configuration supplies these
facts; do not parse boot-probe CLI strings in the runtime. Preserve the full
32-bit guest exit code separately from host setup/cleanup errors.

The private runtime struct has borrowed `memory`/`image`, owned CPU storage,
owned optional game/audio target union and count, installed-table flags,
per-lane attempted/initialized bits, optional `d2r_game_audio_binding *audio`,
optional gfx-installed state, exit-request/result storage, child-group state,
and explicit phase. Proposed phases are NEW, PREPARING, PREPARED, RUNNING,
GUEST_QUIESCENT, RETIRED, FAILED_RETAINED. Only one process-global runtime may
hold the initialization token, including during a resource-release retry.

Concrete functions:

- `d2r_game_runtime_prepare(d2r_game_runtime **out, d2r_memory *memory,
  d2r_pe_image *image, const d2r_game_launch_spec *spec, char *error, size_t n)`:
  main owner only; requires `*out == NULL` and no other process. Performs the
  actual setup sequence below, never guest entry or TEB binding. On failure,
  returns 0 and keeps a non-NULL owner whenever retirement is still required.
  Record attempted stages before calls that can partially mutate global state.
- `d2r_game_runtime_run(d2r_game_runtime *runtime)`:
  session worker only; initializes its own guest CPU/TEB, enters the concrete
  launch entry, handles the agreed nonreturning exit boundary, joins all guest
  children, detaches capture, unbinds its TEB, and returns a host status. This
  signature does not imply the missing exit/child/safe-point machinery exists.
- `d2r_game_runtime_retire(d2r_game_runtime *runtime, char *error, size_t n)`:
  main owner only; succeeds only before worker creation or after worker/children
  and audio callbacks are known quiescent. Resets owned runtime state and clears
  borrowed references; never destroys the caller's arena. Idempotent stage bits
  make retry safe. Do not accept a caller-supplied `quiescent=true` as evidence.
- `d2r_game_runtime_destroy(d2r_game_runtime **runtime)`:
  frees a RETIRED owner and releases the global process token only after its
  enclosing resource owner has successfully released memory. Clears the handle.

Proposed `platform/apple/apple_game_runtime.c/.h` contains
`d2r_apple_game_runtime`: embedded `d2r_apple_resources resources`, the runtime
handle, owned `d2r_u32_host *host`, owned SDL audio-reference flag, borrowed
`d2r_apple_session *session`, owned GDI bridge if used, worker-started/joined
flags, saved callback result and separate cleanup status/error. App stores this
owner independently of `session_completed`. Do not copy either live owner.

Its `d2r_apple_game_prepare`, `d2r_apple_game_run` (the actual session callback),
`d2r_apple_game_start`, and `d2r_apple_game_finalize` contain concrete calls to
the existing APIs below. The Apple layer owns shell-thread operations and the
resources object; the portable runtime owns global dispatch/adapter retirement.
No new output wrapper, renderer, PE loader, session coordinator or generic
callback framework is needed. Existing session APIs remain the transport.
New files need explicit assignment by the orchestrator; this review assigns no
write permission over them or any existing owner's paths.

## Preparation and handoff order

1. Main gates launch on imported-file readiness, verified generated PE/library
   identity and a free process token. Freeze imports/root contents for the whole
   session (not just the resource scan); set platform playing state to prevent
   replacement. Prepare a host sandbox layout matching guest module/cwd/save
   paths. `d2r_apple_platform_game_root` and `save_root` are available, but passing
   the flat import folder straight to `d2r_file_set_root` does not establish that
   layout or writable-save routing. Verify exact bytes using the resources
   verifier callback. Keep the capability-probe retained arena separate.
2. Create the USER32 host on main with pushed input and the Apple-compatible
   virtual input/text policy, retaining service contexts. Prepare resources.
   Enter `runtime_prepare` with the loaded image and frozen launch spec. No
   worker or audio callback may start before adapter state is ready.
3. For the accepted silent baseline, use the game targets and existing stub
   lanes without MIX/output. For a separately approved MIX configuration,
   initialize `d2r_game_audio_init(..., D2R_DSOUND_MIX)`, merge audio/game targets
   with `d2r_game_audio_merge_targets`, then initialize dispatch with that union.
   Abort on collision or partial registration. Add the PE and install the exact
   import contracts. Optional native gfx must receive that **same union**;
   retain it through gfx uninstall and dispatch shutdown.
4. Set command line, module and file root; install persistence and import typed
   registry seeds. Register the exact lane set/order above. Set cwd only after
   the files registrar. Install the actual USER32 host backend only after user32
   registration. Freeze import precedence before any guest instruction. The MIX
   branch calls `d2r_game_audio_register(...REPLACE_DSOUND_APPROVED)` only after
   competing lanes and only after ordinal/export/contract approval. Preserve
   unrelated audio_stub/Bink entries. Current evidence does not satisfy that gate.
5. Main acquires exactly one `SDL_InitSubSystem(SDL_INIT_AUDIO)` reference for
   MIX, then calls `d2r_apple_session_open_audio(session,
   d2r_apple_audio_sdl_hooks(), NULL)`. **Session alone owns output open/close.**
   Never call game-audio attach/attach_sdl in this route and never separately
   initialize/shutdown DirectSound behind the binding. The binding owns adapter
   lifetime only. The accepted `-ns` baseline acquires no audio reference/output; this does not
   select or initialize the separate `D2R_DSOUND_SILENT` adapter mode.
6. After all preconditions, call `d2r_apple_session_start(session, host,
   d2r_apple_game_run, owner)`. Worker installs the CPU capture route, establishes
   the guest-wide execution/exit boundary, calls `d2r_thread_setup_main` on
   itself despite that API's name, then calls `d2r_call_guest` with the launch
   entry/arguments. Main keeps pumping input/completion even when backgrounded.
   Do not bind worker TEB on SDL main or run SDL renderer functions on worker.

## Guest execution is a required dependency, not a join shortcut

The accepted game gfx path needs a worker-side `d2r_gdi_bridge_pump` at a verified
post-present boundary, while guest pixels are stable. The probe's traced-call
capture is not a reusable hook. The GDI snapshot lock protects metadata/palette,
not guest pixel writes. Main-thread polling of that buffer is insufficient.
Native gfx is an optional different integration and has no acceptance inherited
from this launch.

A process child group must cover every CreateThread/_beginthreadex path and
retain execution membership independently of guest handles. Closing a handle
must not remove a running child from the group. Stop first closes admission,
wakes paused/suspended children and blocking guest waits through supported
cooperative cancellation, then waits for each child's exit and TLS cleanup.
A group count of zero must be synchronized with admission closure; sampling
handles is not enough. Existing `d2r_registry_reset` joins tracked threads but
only cancels the pre-start gate and cannot account for detached live children.
It is later resource hygiene, never the initial child barrier.

The existing process-exit hook must transfer control to a **same-thread** guest
entry boundary after publishing process stop/exit status. A child cannot longjmp
to the parent's stack. Every thread needs a valid boundary and cleanup path;
child unwinds must still execute Winshim `thread_finish`/TEB unbind, while the
primary worker must return through the Apple/game-session callback. Audit
runtime lock ownership and dispatch call state before choosing a C unwind
mechanism; do not longjmp through an arbitrary locked shim. Unexpected trap or
terminal arena failure is not restartable normal completion.

At each suspend/stop safe point the worker must drain admitted input releases,
coordinate children outside runtime locks, then call
`d2r_apple_session_checkpoint`. Children cannot call that API successfully.
The current `save_on_suspend` returns -1; it is not a live-character serializer.
Absent actual safe points, child completion and save policy, leave launch gated.
On normal return: close child admission, join all children, detach/destroy the
worker-owned capture bridge (or detach native gfx backend), unbind worker TEB
with `d2r_teb_install(NULL)`, then publish GUEST_QUIESCENT and return. Keep
DirectSound, borrowed input host, CPU owner storage and arena alive until main
has joined. No timing delay or “quiet” callback sample establishes this state.

## Error unwind and final release

Before worker creation, unwind successful/partially attempted acquisitions in
reverse dependency order. Failures in PE prepare can already retain resources;
failures in lane registration can already have replaced cached shims. Abort the
whole transaction, retire dispatch, and never retry one registrar in place.
Do not reset any other process's global state on a failed token acquisition.

If audio open fails, its hook contract rolls back the failed output attempt;
retain adapter ownership until normal unwind. If session start fails on a fresh
session, current implementation closes attached output and rolls back input.
Explicit `try_join` also closes pre-start attached output. Main verifies that
boundary, then retires runtime and releases its SDL audio reference. A rejected
second start is a caller error, not permission to finalize a running owner.

After successful start, stop/join-busy retains everything and continues pumping.
Normal completion polling or explicit stop must reach successful session join
first: worker and children done, output close returned, input detached. Preserve
the callback result even if cleanup subsequently fails. Then on main:

1. Remove global USER32/capture/cine callbacks while their contexts live; uninstall
   the USER32 host, then destroy that host. Optional cine binding reset/uninstall
   precedes decoder context destruction; w31-cine-bridge owns that implementation.
2. Uninstall native gfx if installed (restoring the still-live base union).
   Close the audio binding after session output close; it shuts down DirectSound.
   Balance only this owner's SDL audio reference. Do not call direct dsound
   shutdown as a second adapter owner.
3. Reset each initialized/attempted stateful lane while arena memory lives:
   `d2r_winsock_reset`, `d2r_socket_stub_reset`, `d2r_misc_reset`,
   `d2r_kernel32_boot_reset`, `d2r_advapi_reset`, `d2r_kernel32_text_reset`,
   `d2r_kernel32_sync_reset`, `d2r_kernel32_files_reset`,
   `d2r_kernel32_process_reset`, and `d2r_user32_reset` as applicable. Respect
   dependencies: all guest waiters must be gone before sync reset; clear exit
   hooks only after exit has been consumed. Audio-stub callback installation has
   no automatic reset and needs explicit removal. Reset counters is not cleanup.
   Stateless registrars need dispatch retirement, not invented reset functions.
4. `d2r_registry_reset` reaps remaining finished tracked threads and clears
   process shim state. Every surviving bound thread must already have unbound its
   own TEB. Call `d2r_dispatch_shutdown`, then clear all caller CPU/raw memory/
   image/callback references and the arena trap hook; free the union only now.
   Clear file-root/module configuration where their setters retain process
   state; do not infer that registry reset resets every adapter/path setting.
5. `d2r_apple_resources_destroy` releases memory and attached PE records together.
   On success destroy the RETIRED runtime owner, mark cleanup complete and allow
   shell/session disposal. On failure retain the Apple owner and process token,
   report CLEANUP_REQUIRED, retry only resource destruction; never reuse that
   arena, rerun adapters, dereference the retained image or start another game.

Do this in `app_main.c:poll_completion` after state 1 and before publishing final
completion. A separate cleanup flag allows repeated polls to retry resource
release instead of returning early on `session_completed`. The quit branch must
wait for cleanup success too; it currently returns once joined. Unstarted
sessions report join success but do not justify retiring an unrelated runtime.
`SDL_AppQuit` must invoke the same finalizer only after proven quiescence. If
forced exit cannot join or release, retain the whole owner graph (including
borrowed session/lifecycle/video contexts), not just a dangling memory pointer.
The platform termination policy remains a boot/app-owner decision.

Several reset/shutdown APIs return void and discard unmap errors. Their ordered
invocation is not proof of recoverable teardown. Track final arena release and
terminal status separately; do not introduce restart acceptance or force-reset
memory-admission scopes. Those scopes, if enabled, require their actual owner's
settlement before release.

## Exact missing dependencies and one next implementation task

The missing pieces are: (1) reusable typed accepted-launch initialization plus
per-stage rollback inventory, (2) same-thread process-exit unwind with detached
child accounting and cooperative wait cancellation, (3) a verified guest-side
present/checkpoint boundary and save policy, (4) Apple sandbox/save-path and
same-bytes generated-identity wiring, and (5) product completion/final-release
state in app_main. MIX additionally needs DSOUND ordinal 1/2 DLL-export evidence,
production contract approval and explicit stub precedence. Decoderbridge is a
separate owned dependency, not silently enabled by this design. Apple CMake
currently deliberately fails game launch with “boot-owned runtime startup and
verified guest-wide safe points” missing; preserve that gate. Its current app
link also does not compose the proposed runtime/resources owner.

**One next task: boot owner extracts and adopts the real prepare/retire
transaction.** Assign proposed `platform/host/game_runtime.c/.h` to
w31-town-exit (or its explicitly assigned implementation worker) and have that
owner replace the corresponding inline boot initialization with this concrete
API, preserving exact lane order, launch configuration, accepted closure and
existing process-probe policy. Implement real partial-failure ledgers and
pre-entry retirement first. Do not add a no-op run callback, synthetic product
facade, MIX enablement, live Apple launch or CMake gate removal to that task.

Its reviewable acceptance is actual shared initialization used by the probe,
plus direct failure injection into that real API for add-image, registrar and
resource-release paths, with no residual dispatch/adapter references. Only the
boot owner may authorize/run its bounded accepted-launch comparison; only the
build owner registers checks and only the portable-runner/header owners extend
their tooling. Product run/child/exit dependencies above remain explicit blockers
after this extraction. This is a bounded implementation task that removes the
first duplication barrier, not a claim that wrapping `d2r_call_guest` ships a game.

## Verification scope

Frozen review inputs: 97 files under
`build/w32-product-runtime-contract/review-8knvt43w/source`, with SHA-256 manifest
`inputs.json`. Includes current source/contracts and the predecessor's report,
manifest, generated lane list and launch command; no executable or archive was
built/copied. The audit below checks source observations, evidence fields, local
links and live drift. It is not compilation, a C parser, a runtime test or a new
acceptance run. Historical fixture results were read, not rerun.

Commands and actual output are recorded in this task's status file. No compiler,
boot process, canonical rebuild, global aggregate, SDK/device test, installation,
git write, nested agent or schedule was used. Existing dirty files were untouched.

Observed drift: concurrent edits changed `platform/apple/apple_input_sdl.c` and
`.h` after freezing. Those files were included by the Apple source glob but are
not a basis for this startup/ownership contract. The initial audit stopped on
that drift assertion; the final audit reports drift explicitly and keeps the
original snapshot unchanged. It does not reinterpret a changed file as verified.

Eight reviewed counterpart files differ between accepted boot and current
snapshot: `platform/host/boot_probe.c`, `runtime/include/d2r/address_space.h`,
`audio_stub_adapters.h`, `cpu.h`, `seh_activation.h`, `video_driver.h`,
`winshim.h` (all latter headers in that same include directory), and
`runtime/src/winshim.c`. This is a selected-counterpart comparison, not a full
accepted-closure reconciliation. Adoption of the seam must use the boot owner's
chosen closure; this document grants no acceptance to those deltas.
