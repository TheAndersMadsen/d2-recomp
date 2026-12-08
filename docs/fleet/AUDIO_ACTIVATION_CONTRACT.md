# Audio activation: remaining host contract

2026-10-07, w38-audio-activation-plan. Plan and bounded authored composition
only; production audio remains blocked. Production files were read-only. The
accepted gameplay closure, private seals and canonical inputs were not changed.
Wave38 gameplay remains the sole boot owner and must keep its accepted frozen
runtime; this document does not request adoption into that run.

## What is already established

The catalogue accepts exactly `dsound.dll` #1 (stdcall, three arguments/12 bytes)
and #2 (stdcall, two/8), returning 32-bit HRESULT. Enumeration takes a guest
callback with four arguments/16 bytes. `tools/recomp/build_game.py:emit_contracts`
emits identity/convention/stack size, not HRESULT signedness. Regenerate and link
that table deliberately for a future audio closure; changing JSON does not
replace a table in an existing archive. Keep contract enforcement enabled.
[Wave34 evidence](DSOUND_CONTRACT_ACTIVATION.md) remains the provenance authority;
this task does not reverify bundled DLLs or Windows loaded-DLL identity.

The existing wave26 binding, wave29 gfx/Bink composition and wave31 asynchronous
session tests cover ownership primitives. They are not replayed here. Their
fixtures do not compose the **generated production ordinal catalogue with the
real binding and PCM mixer**. That is the narrow new test described below.
Historical wave29 statements about unknown ordinal metadata are superseded by
wave34 metadata acceptance, not by production playback acceptance.

## Exact startup and table ordering

1. The future launch/resource owner verifies the loaded image and complete
   generated target closure, including every accepted recovery supplement.
   `build_game.load_inputs`/the supplement-manifest path produce the complete
   game table before any host audio merge. The current accepted gameplay chain
   has seven overlays; this task neither reconstructs nor promotes that chain.
   Do not union an older base table or silently drop overlapping entries.
2. Call `d2r_game_audio_merge_targets(complete_targets, count, &union, &count)`
   with NULL output, retain allocation/count, and abort on collision, unsorted
   input or failure. This does not install targets or initialize DSOUND.
   Give this exact union to `d2r_game_launch_spec.targets` before
   `d2r_game_runtime_prepare`, or to the direct host's `d2r_dispatch_init`.
   Give the same union to `d2r_d2gfx_install` afterward. Gfx adds its targets and
   remembers this borrowed base; `d2r_d2gfx_uninstall` reinstalls that base.
   Never call `dispatch_init` after gfx install: it would lose gfx targets.
3. Runtime preparation installs dispatch, PE and contracts before its 14 lanes:
   memory, process, files, sync, text, advapi, USER32, GDI32, misc, audio_stub,
   import_gap, boot, socket_stub, winsock. It does **not** initialize/register
   DSOUND. After successful prepare, initialize the binding in MIX against the
   same arena, before guest entry. Check every return value; runtime's process
   token and binding's separate `active` pointer are not a joint transaction.
4. Finish any additional competing registrations, then call
   `d2r_game_audio_register(binding, D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)` once.
   `d2r_register_audio_stubs` installs broad named Bink/Smacker/DDraw entries;
   it does **not** install DSOUND ordinals. Its separate
   `d2r_register_audio_stub_dsound_ordinals(1,2)` does compete. The real binding
   installs both names and ordinals and invalidates cached bindings. Names do
   not substitute for ordinals. Keep Bink lifecycle/provider ownership intact;
   do not replace the broad lane with DSOUND alone.
5. Choose exactly one output owner. Direct host: `d2r_game_audio_attach_sdl`
   acquires/releases its own SDL audio subsystem reference. Apple:
   `d2r_apple_session_open_audio(..., d2r_apple_audio_sdl_hooks(), NULL)` owns
   output/pause, but neither initializes the SDL audio subsystem nor owns the
   binding/arena. App must acquire a subsystem reference and retain it until
   session output has closed. Do not also attach through the binding or render
   manually while attached. Open on SDL main before session start.

`platform/host/boot_probe.c:main` currently installs original `g_d2r_targets`
into both dispatch and gfx, iterates generated boot lanes, logs registrar
results without aborting on every negative result, and has no binding/output
owner. `tools/recomp/run_boot.py:gen_lanes_c` appends requested extra registrars
**after** primary lanes. A `--call-registrar d2r_register_dsound_adapters` alone
cannot provide initialization, COM union or output ownership. Its default
command line is `Game.exe -w -ns`. Removing `-ns` alone is not activation.
These are future boot-owner changes, not instructions to modify the active run.

## Lifetime seam that still blocks activation

Retain binding, union, generated contracts and strings, loaded PE, arena,
callback contexts, input/gfx/cine owners and SDL reference through their last
borrower. Registration failure can leave a partially changed global registry;
abort before entry, retire dispatch, and close any initialized binding. Closing
the binding alone does not roll back registrations. If runtime preparation
fails with a non-RETIRED owner, retain its full dependency graph and retry on
its owner thread; do not release resources or begin a replacement session.

The required successful teardown order is:

1. Stop new guest work, obtain primary-worker completion, close child admission
   and actually join admitted native children (including TLS cleanup), and fence
   non-group native/cine/input callbacks. No producer may still invoke COM or
   gfx. BUSY/INCOMPLETE means retain and retry, not cleanup.
2. Close/join the chosen output owner while binding and arena remain live.
3. Close the binding; detach gfx/cine backends and uninstall gfx while the mode
   table and retained union are live. Respect the cine owner's separate lease/
   callback protocol; never merely clear its callback pointer over a live session.
4. Retire runtime adapters/imports/dispatch, then free the union. Release remaining
   CPU/TEB, image and arena resources with checked results. Only after successful
   caller resource release, destroy the runtime handle/token on its owner thread.

There is currently **no public safe intermediate runtime boundary for step 1**.
`d2r_game_runtime_retire` closes admission, joins/ends its child group, and then
immediately resets adapters and shuts down dispatch. Calling gfx uninstall
first is unsafe if that call to retire is the only child barrier. Calling gfx
uninstall afterward republishes `g.base_targets` after dispatch has cleared
its targets. Skipping uninstall retains gfx global state and its allocation.
The opaque runtime does not expose its group token for an external workaround.

Apple has another explicit ownership constraint. `apple_session.h` requires the
run callback to join children before returning and describes worker-owned
runtime init/cleanup. `apple_session.c:try_join` joins the **primary** callback,
then closes output and detaches input; it does not join a runtime group.
`game_runtime` prepare/retire/destroy all require the same host owner thread;
`destroy` is only permitted after caller resources are released. Thus simply
preparing on the worker and destroying on SDL main after output close is
invalid. A session stop flag, primary join or successful `retire` alone does not
satisfy every dependency above.

## Concrete changes for root to assign (not implemented)

- `platform/host/game_runtime.{h,c}`: factor the existing admission/join/end
  prefix into an idempotent owner-thread quiesce operation that retains runtime
  tables, config and adapters. Keep primary/native completion an external
  prerequisite. Make `retire` reuse that operation. Expose real BUSY/INCOMPLETE
  results without exposing mutable group internals. Test retained tables on
  pending/error and no duplicate joins on subsequent retire. This supplies the
  needed media-cleanup interval without adding DSOUND to all 14 baseline lanes.
- `platform/apple/apple_session.{h,c}`: for the future runtime-backed mode, add
  an explicit opt-in completion fence after primary native join but before
  `audio_close`/input detach. Its resource-owner callback invokes runtime quiesce;
  pending/error retains audio/input/dependencies and propagates a retryable
  result. Preserve existing fixture/default session behavior. Update the header's
  worker ownership contract for that opt-in mode. Tests must include a primary
  that has returned while an admitted child remains active.
- `platform/apple/app_main.c`: hold the runtime, binding, union/count, loaded
  resource owner and SDL audio reference in the app resource owner on SDL main.
  Prepare there; worker owns CPU/guest execution, not runtime destruction. Wire
  the completion fence above into `poll_completion`, quit and startup rollback.
  After the fence and session output close, perform binding/gfx/cine cleanup,
  runtime retire, checked resource release and owner-thread destroy. Keep forced
  shutdown retention until every required fence has succeeded. Existing shell
  creates an unstarted session, offers no runtime launch, and has no audio open
  call: the generic launch/resource integration remains a prerequisite.
- `platform/apple/CMakeLists.txt`: the current `d2rapple_audio` links SDL output,
  DSOUND and mixer but not `game_audio_binding.c`; no game_runtime integration
  is wired there. Add the owned binding/runtime link closure only with the above
  app integration. A build lane is not itself runtime startup acceptance.
- Future authorized direct boot host (`boot_probe.c:main`, `run_boot.py` build
  closure): own union/MIX/output, check all registrations, install DSOUND last,
  preserve actual supplementary targets, and implement the same quiescence and
  cleanup ordering. Root must assign this separately from w38's frozen gameplay.
  Audio stub deferred descriptions still say unknown ordinals; update that
  diagnostic text under its owner using wave34 metadata, without enabling calls.

These are proposals, not accepted APIs or production changes. Root must assign
owners for app/session and runtime lifecycle work; the current runtime reviewer
and exit implementer do not implicitly own those integration changes.

**Core-exit work is not completed quiescence.** Wave38's opt-in CPU/dispatch/
process propagation and generated guards do not join the primary, children or
SDL callbacks; do not validate legacy generated code or unaudited native
USER32/CRT paths; and do not supply the runtime/media interval above. Do not
mark DSOUND or enumeration's guest callback cooperative-capable by assumption.
No sound-enabled game path, actual fallback HRESULT handling, 3D/EAX, Bink movie
audio, device/Apple playback or complete game shutdown has been accepted here.

## New evidence and reproduction

`tests/astra_wave38/audio_activation_contract_test.c` supplies an inert authored
PE with two ordinal imports, a stdcall enumeration callback and stereo PCM.
It links real PE/CPU/dispatch/Winshim, broad/ordinal stubs, game_audio_binding,
DSOUND and mixer plus SDL output code (no device opened). The actual emitter
produces the full current catalogue. Cached NODRIVER ordinals are replaced with
real enumeration/device creation; COM Lock/Unlock/Play yields exact float
samples `(0.125, -0.25)`, and aggregation refusal preserves HRESULT `0x80040110`.
Every invoked import/COM entry checks ESP/EIP recovery. Broad stub re-registration
preserves DSOUND; deliberately late ordinal stub registration fails the callback
assertion. No async/session suite or gameplay is repeated.

Exact invocation from repository root:

```sh
nice -n 10 python3 -B build/w38-audio-activation-plan/verify.py
python3 tools/repo_guard.py tree
```

The retained verifier freezes source/header/catalogue/emitter and reviewed host
inputs into a unique directory, writes hashes, emits contracts there, and runs
GCC then Clang at nice 10 with C11, Wall/Wextra/Werror, ASan/UBSan and 60-second
per-command limits. It saves compiler identities, argv, outputs and live drift.
It is an ignored local reproduction helper, not a tracked portable test runner.
Exact standalone compilation is also recoverable from each compile.command.json;
it requires existing SDL3 development files and compilers (nothing installed).
The tracked C fixture requires a generated `contracts.c`, not private game bytes.
No global aggregate is authorized while core sources are changing.

Final frozen output: `build/w38-audio-activation-plan/verify-7nw95zk6/`.
GCC 16.1.1 and Clang 22.1.8 both reported:

```text
compile exit 0
PASS audio activation: generated DSOUND ordinals, cached replacement, stdcall callback, real COM PCM, HRESULT (84 checks)
late-stub exit 1 FAIL line 167: invoke(enumerate,ea,2)==0 && callbacks==1
```

The negative control deliberately exits at the assertion; it proves sensitivity
to late ordinal replacement, not negative-path cleanup. Both positive runs
completed under ASan/UBSan. This is not a 14-lane runtime or Apple integration
test. The broad lane check concerns DSOUND retention, not active Bink decoding.

```text
Source drift: ["tools/recomp/pcodelift.py"]
Handoff drift: ["tools/recomp/pcodelift.py"]
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The active exit owner's emitter module changed while testing. Both compilers
used the same retained frozen inputs and generated contracts. This is a pass
for that frozen closure only, not the changing live tree. No retranslation was
performed. Initial `verify-oi9iwrpm` also passed with drift `[]`; the final run
strengthened the initial stub-enumeration result assertion and included the
Apple session header and boot generator in the reviewed snapshot. All outputs
are retained; no accepted seal was regenerated or modified.
