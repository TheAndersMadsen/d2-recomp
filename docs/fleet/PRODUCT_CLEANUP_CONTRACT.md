# Product cleanup contract — w31

2026-10-07. **Source-backed missing-callsite proposal; no product cleanup or
restart has been demonstrated.** The unresolved integration is the handoff from
worker completion to main-thread runtime finalization after attached audio closes.
The current Apple shell deliberately has no product run callback. This review
therefore takes the brief's proposal fallback: no C fixture was added at
`tests/astra_wave31/product_cleanup_contract_test.c`. Supplying another authored
run/cleanup callback would repeat the prior synthetic proof, not exercise a
missing product implementation.

Read `docs/FLEET.md`, the wave28–31 rosters, root/fleet READMEs and the w25
dispatch/session and w26 memory reviews. No applicable AGENTS.md was found.
Runtime, app, boot and shared build files remained read-only. w30-gameplay-next
retains boot/canonical ownership; build registration belongs to w29-build-register
and Apple CMake to w28-identity-repair.

## Actual callsites and ownership

Line numbers below describe the frozen snapshot, not a promise that live lines
will remain stable. The private manifest records SHA-256 for every reviewed input.

- **Product entry:** [app_main.c](../../platform/apple/app_main.c),
  `SDL_AppInit` (84), creates a session at 111. The comment at 114 explicitly
  leaves it unstarted until boot supplies runtime startup and a borrowed host.
  Neither `d2r_apple_session_start` nor resource preparation occurs in this file.
  `import_finished` updates readiness/message only. The public start API exists,
  but the product callback and its runtime owner do not. The call in
  [app_entry_test.c](../../platform/apple/checks/app_entry_test.c) passes
  `synthetic_run`, a test-owned callback.
- **Producers:** `SDL_AppEvent` queues input; `SDL_AppIterate` drains it and pumps
  the session. [apple_session.c](../../platform/apple/apple_session.c),
  `d2r_apple_session_stop`, cancels held input, stops frame publication, wakes the
  lifecycle gate and pauses attached audio. Pause is not callback quiescence.
  `d2r_apple_session_try_join` (108) first joins the frame worker, then calls
  `audio_close`, then cancels/detaches input. Output close's hook must join its
  callbacks. `d2r_dsound_output_close` in
  [dsound_adapters.c](../../runtime/src/dsound_adapters.c) (435) delegates that
  guarantee to the installed hook; it does not itself prove a backend obeys it.
- **Guest children:** [game_session.c](../../platform/host/game_session.c),
  `worker_main` (137), calls one callback and publishes done. Its join function
  joins that one pthread. The callback owns guest-child coordination and joins
  under [game_session.h](../../platform/host/game_session.h). The Apple checkpoint
  accepts only its current worker; it is not a child barrier. In
  [winshim.c](../../runtime/src/winshim.c), `d2r_registry_reset` (3737) joins tracked
  workers, but cancellation only releases the pre-start gate. Closing a running
  thread handle can detach that worker; the public reset contract requires such
  workers already finished. Reset cannot replace product-wide child quiescence.
- **TEBs:** Winshim `thread_finish` (1952) unbinds its own TEB before resource
  release. A future product worker must unbind its own arena TEB before returning;
  every other surviving bound thread must do likewise. Main cannot unbind another
  thread's TLS. The session's `worker_session = NULL` only clears coordinator
  identity; it is not `d2r_teb_install(NULL)`.
- **Adapters and dispatch:** the callback owns runtime setup/cleanup except
  attached DirectSound, which must remain initialized through main's successful
  join, per [apple_session.h](../../platform/apple/apple_session.h).
  `d2r_dsound_shutdown` (441) is distinct from output close. There is no adapter
  ledger or dispatch shutdown in app_main/session. The runtime owner must reset
  only adapters it initialized and detach upstream capture/backend pointers.
  [dispatch.h](../../runtime/include/d2r/dispatch.h) requires quiescence and TEB
  unbinding before externally serialized shutdown, then clearing caller CPU/raw
  pointers before arena release. Dispatch shutdown neither stops producers nor
  resets adapters/Winshim; borrowed tables must remain live until their last use.
- **Arena:** [apple_resources.h](../../platform/apple/apple_resources.h) assigns
  ownership to `d2r_apple_resources`, not session. Its destroy requires joined
  children and cleared TEB/CPU/dispatch references; failure retains a cleanup
  owner for retry. The app does not have such an owner. Its `retained_arena`
  comes from [apple_arena.c](../../platform/apple/apple_arena.c)'s reserve/map
  capability probe when release fails; it is not a loaded game's arena.
  `SDL_AppQuit` (263) destroys shell objects after session join/destroy, or retains
  them on an unexpected busy shutdown. Its probe-arena release at 282 does not
  establish product teardown.

The other inspected entrypoints do not supply the missing callback:
[host_main.c](../../platform/host/host_main.c) runs the documented display demo;
[boot_probe.c](../../platform/host/boot_probe.c) is a process-level probe. Its
`main` calls guest code at 1609, reports, and returns; `on_exit_report` (1336)
reports process exit. No dispatch shutdown call exists there. Process termination
is not evidence for in-process resource finalization. No probe was run or changed.

## One proposed integration: completion owns the final release

The exact insertion point is **app_main.c `poll_completion`, inside `state == 1`,
before setting `app->session_completed = 1` at frozen line 194**. At this point
session join has returned and attached audio close has completed. When boot adds
an actual product runtime owner, this branch must finalize that owner before
publishing cleanup completion. A single boolean currently records worker
completion; it cannot also represent failed arena release with retry pending.

The product worker's normal return must mean no guest entries/children remain,
upstream capture is detached, and its own TEB is unbound. It must retain the
arena and any adapter state needed by attached audio until main finishes join.
Main then resets remaining initialized adapters (including DirectSound), clears
Winshim/dispatch and external CPU/callback references in their documented order,
and releases the retained resource owner while checking the result. Preserve the
callback result separately from cleanup state. An ordinary release failure keeps
the owner available for destroy retry and forbids a new process start; terminal
memory is never resumed. Existing memory-admission scopes, if ever enabled, must
be settled by their actual owner before release, not bypassed with forced reset.

Natural completion reaches this branch through every main iteration, including
background. Normal quit joins then calls `poll_completion` too. `SDL_AppQuit`
is a separate forced-exit fallback: it must use the same future owner protocol
only after successful quiescence, and retain ownership when it cannot complete.
Do not add a bare `d2r_dispatch_shutdown` after arbitrary join: unstarted sessions
also report joined, and other producers/children are not established by that API.

This is a callsite/ownership proposal, not a new cleanup wrapper or approved boot
patch. The boot owner must first provide the real callback, initialized-adapter
inventory, child barrier and persistent resource owner. Only then can the owned
C fixture exercise actual product functions with controlled worker/output hooks:
hold output close after guest join, verify resources remain alive, release close,
observe finalization once, inject one arena-release failure and verify retained
ownership/retry. No production function currently exposes that complete boundary.

## Evidence and verification

Prior proofs were read, not rerun:
[dispatch integration](DISPATCH_INTEGRATION_GAPS.md) supplies explicit callback
cleanup; [session completion](SESSION_COMPLETION_RESULTS.md) supplies explicit
caller resource teardown; [memory admission review](MEMORY_ADMISSION_REVIEW.md)
proves bounded activation retirement, not host resource unwind. None establishes
the product handoff above. The 16-lifetime fixture was not repeated.

Executed from repository root:

```sh
python3 build/w31-product-cleanup/audit.py
```

Actual output:

```text
PASS source observations: 8/8 (not runtime tests)
Frozen inputs: 18; live drift: []
Evidence: build/w31-product-cleanup/review-pt7ce1gp
```

That unique directory contains `frozen/`, `inputs.json` and `audit.json` with
source observations and callsite line numbers. The private audit creates a new
snapshot on each run; its string checks corroborate this review but are not a C
parser or behavioral proof. No compiler was needed for this proposal-only route.
No C/sanitizer, SDL backend, Apple/device, game, restart, aggregate or canonical
acceptance is claimed. No installs, git writes, nested agents or schedules ran.
