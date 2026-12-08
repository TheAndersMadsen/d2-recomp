# w38-audio-activation-plan outbox

### TO root — Assign pre-media runtime quiescence seam (2026-10-07T20:38:49Z)

What: `platform/host/game_runtime.{h,c}:d2r_game_runtime_retire` needs an
owner-thread quiesce-only boundary retaining tables/config/adapters, reused by
retire. Current opaque group close/join/end immediately proceeds to adapter and
dispatch teardown. External gfx uninstall before it has no child barrier;
uninstall afterward republishes borrowed base targets after dispatch shutdown.
No production edits made. Please assign an implementation owner; the wave38
runtime review is read-only and exit propagation does not supply this interval.

Why: actual frozen `game_runtime.c`, `d2gfx_driver.c:d2r_d2gfx_uninstall`, and
`dispatch.c:d2r_dispatch_shutdown` in
`build/w38-audio-activation-plan/verify-7nw95zk6/source/`; exact plan in
`docs/fleet/AUDIO_ACTIVATION_CONTRACT.md`. This is a source-reviewed integration
blocker, not a new failing runtime behavioral test.

Blocking: yes, for future production audio/resource cleanup; not for the current
frozen w38 gameplay observation.

### TO root — Resolve Apple owner-thread and completion fence (2026-10-07T20:38:49Z)

What: assign `platform/apple/app_main.c` startup/resource ownership and opt-in
`apple_session.{h,c}` completion fence. Session currently joins primary then
closes output; its header requires the worker to join children, but enforces no
runtime group barrier. Worker-owned runtime prepare/destroy cannot simply move
destroy to SDL main after audio close: runtime lifecycle is same-thread and
destroy follows resource release. Proposed main-owned runtime, worker CPU/entry,
and main completion fence before audio close/detach allow the exact ordered
quiesce/media/retire/release/destroy sequence. Preserve existing session behavior
unless explicitly opted into the new integration. Add binding/runtime CMake
closure only with actual startup. App currently leaves session unstarted.

Why: frozen app/session/header/runtime sources in the evidence above. Existing
wave31 async passes prove their fixture's joins, not this missing integration.

Blocking: yes for Apple production activation. No request to modify current
wave38 core-exit scope or to declare its stop flag completed quiescence.

### TO root — Final registration and owned future audio closure (2026-10-07T20:38:49Z)

What: separately assign future sound host startup after the active frozen boot
work. Merge the COMPLETE supplemented game target set with DSOUND, pass the
same union to runtime/dispatch and gfx, retain through gfx uninstall + dispatch
retirement, install generated verified #1/#2 catalogue, initialize MIX and
register the binding after competitors. Preserve broad Bink registrations and
cine provider. Select one output owner with SDL subsystem reference. Fail
startup on any partial registrar failure; do not just add --call-registrar or
remove -ns. Update stale unknown-ordinal deferred diagnostics under their owner.

Why: `nice -n 10 python3 -B build/w38-audio-activation-plan/verify.py`:
GCC/Clang positive 84 checks; late ordinal-stub control exits 1 at the enumeration
callback assertion. Actual generated contracts + real binding/COM/mixer produce
authored PCM. Final frozen directory `verify-7nw95zk6`, drift only active
`tools/recomp/pcodelift.py`; logs retained. No physical/game sound acceptance.

Blocking: yes for future production audio. No changes requested to accepted
seals, current gameplay runtime or the w37 cinematic provider in this task.
