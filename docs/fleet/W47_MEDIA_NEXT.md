# W47 media-next: remaining media activation inventory (after de8b899)

2026-10-08 — w47-media-next (flash, review). Read-only inventory of what it
takes to activate game media (audio + cinematics) after the audio ownership
commit `de8b899` ("Preserve audio cleanup ownership until retirement
completes"). Sources were inspected, not edited. No boot, no new tests, no
hardware-audio claim. Read: `FLEET.md`, `fleet/README.md`, `FLEET_WAVE47.md`,
`W45_AUDIO_CLEANUP.md`, `W46_AUDIO_REVIEW.md`, `W45_RUNTIME_REVIEW.md`,
`AUDIO_INTEGRATION_GAPS.md`, `GAME_AUDIO_BINDING.md`, `CINE_RUNTIME_ROUTING.md`,
`CINE_INTEGRATION_VERIFICATION.md`, `CINE_FULL_CHAIN.md`, `MEDIA_TEARDOWN_RECIPE.md`,
`CI_MEDIA_LANES.md`.

## Method

Caller tracing over the actual tree (grep across `platform/`, `runtime/`,
`tools/`, `tests/`, excluding `build/` snapshots), plus the registration
census tool, plus the verified reports above. Verification commands actually
executed this session are in `status/w47-media-next.md`; raw census output is
under `build/w47-media-next/evidence-20261008T072944Z/registration-census.txt`.

## Inventory: implemented vs activated vs device-tested

"Activated" = at least one production (non-test) caller exists. "Device-tested"
= exercised through a real host device path. This review found no hardware-audio or Apple-device evidence for these
activation paths; do not infer it from dummy-backend or authored-fixture tests.

| Component (source) | Implemented | Activated (production caller) | Device-tested |
| --- | --- | --- | --- |
| DirectSound adapter + checked shutdown (`runtime/src/dsound_adapters.c:415` register, `d2r_dsound_try_shutdown`; ledger per W45/W46) | yes, reviewed ACCEPTED (W46) | registration only via binding (below); no boot path calls it | real pthread callback + authored PCM (W45 repair matrix); SDL dummy-backend PCM submissions (W25: 4376 checks) |
| Game audio binding lifecycle (`platform/host/game_audio_binding.c:33` init, `:41` register, `:49/:65` attach, `:81` try_close) | yes, reviewed ACCEPTED (W46) | **NO** — only `tests/astra_wave{26,29,38,45}/*` call it | SDL dummy (`SDL_InitSubSystem(SDL_INIT_AUDIO)` ref counted, wave26); fixture hooks in fault matrix |
| Runtime-session media stage (`platform/host/game_runtime_session.c:68` `release_media` retry FAILED/PENDING→READY) | yes (W41 review + W45/46 reruns) | **NO** — hooks composed only by tests (`tests/astra_wave41/runtime_session_review_test.c`, `tests/astra_wave45/runtime_integration_test.c`) | n/a (fixture) |
| SDL output backend (`platform/host/sdl_audio.c`, `platform/apple/apple_audio.c` hooks) | yes | hooks consumed by tests + checks only | SDL3 dummy backend PCM oracle (W10 `sdl_proof`, W25, registered `test-audio-async` ci=yes) |
| Apple session audio (`platform/apple/apple_session.c:59` `open_audio`, `:54` `audio_close` — DIRECT `d2r_dsound_output_open/close` ownership) | yes (`checks/session_audio_test.c`, wave25/31/39/41/45 callers — all tests) | **NO** — `app_main.c` never calls it; audit (`AUDIO_INTEGRATION_GAPS.md`) found no `d2r_dsound_init`/registration/output-attach in `app_main.c`/`boot_probe.c`; tree-wide `d2r_dsound_init` in `platform/` exists **only** inside the binding (`game_audio_binding.c:37`) | SDL dummy only |
| Cine standalone decoder (`platform/host/cine_ffmpeg.c`, `d2r_cine` CLI) | yes (W12, re-verified W18) | **NO** — nothing in the boot path opens `d2r_cine` (W18 §"NOT verified") | real `.bik` decode on Linux (W18: 6001-check probe, `build/dbg_bliz.bik`) — no game playback, no Apple device |
| Cine runtime routing (`runtime/src/audio_stub_adapters.c:69` `d2r_audio_set_bink_playback`) | yes (W36) | **NO** production caller; W36 records the blocker: "production trusted resolver and wrapper are still unavailable… Do not activate from boot" | routing test with real IAT/stdcall (W36) |
| Cine host chain (`platform/host/cine_binding.c:156` create_playback, `cine_playback_provider.c:88/100`, decoder bridge, frame session/copy, `cine_graphics_lock.c`, surface owner/bridge, packed present) | yes (W39/W40/W42 full chain) | **NO** production caller of provider create/install | composed full-chain test with authored 56-byte RAW2 seam + real SDL3 software backend (W42); explicitly not Bink/FFmpeg codec evidence |
| Bink/Smack failure-stub registrar (`runtime/src/bink_smack_register.c:190`) | yes (opt-in) | production caller unverified here; **installation order vs the playback provider is undefined** (both own the same binkw32 imports) | stub contract tests only |
| Media teardown recipe (`tests/astra_wave42/test_media_teardown_recipe.py`) | yes | runnable, UNREGISTERED (census below) | one GCC/ASan rerun on current source (W42 report) |

### Registration census (real command, this session)

`python3 tools/check_test_registration.py --candidate …` (12 candidates):

- UNREGISTERED (needs lanes): `tests/astra_wave45/audio_cleanup_retry_test.c`,
  `tests/astra_wave45/runtime_integration_test.c` (de8b899 pair — registration
  is **in flight** with active w47-audio-registration, sole Makefile owner),
  `tests/astra_wave42/cine_full_chain_test.c`,
  `tests/astra_wave40/cine_graphics_lock_test.c`,
  `tests/astra_wave39/cine_surface_provider_bridge_test.c`,
  `tests/astra_wave36/cine_routing_test.c`,
  `tests/astra_wave41/runtime_session_review_test.c`,
  `tests/astra_wave42/test_media_teardown_recipe.py`,
  `tests/astra_wave41/test_runtime_session_recipe.py`,
  `tests/astra_wave26/game_audio_binding_test.c`,
  `tests/astra_wave38/audio_activation_contract_test.c`.
- REGISTERED: `tests/astra_wave31/audio_async_lifecycle_test.c`
  (`test-audio-async{,-sanitize}`, ci=yes).
- Census nuance: `tests/astra_wave10/audio_adapter_test.c` reports UNREGISTERED
  only because the checker matches direct file references; it runs via
  `tests/astra_wave10/audio_run.py` in `test-audio-adapters{,-sdl,-sanitize}`.
  Count it registered (runner-mediated), and expect the same nuance for any
  future runner-style lane.

### Integration gap

The listed media components have scoped implementation and test evidence,
but caller tracing found no production composition
that initializes the adapter, registers the imports, attaches an output,
installs the cine provider, or drives checked media retirement. The three
activation seams are (1) an audio-binding composition behind
`game_runtime_session`'s `release_media` contract, (2) cine provider
installation with defined ordering against the bink failure-stub registrar,
(3) an ownership decision on the Apple session path, which currently attaches
output hooks with no production init/registration anywhere.

## Next implementation tasks (source-located, bounded checks, proposed owners)

All four are new-lane proposals for the next wave; none touches files owned by
active w47 lanes. Each check is a focused authored-fixture test: one nice-10
compiler at a time, GCC + Clang + ASan/UBSan, C11 `-Wall -Wextra -Werror`,
unique `build/<lane>/` run dirs, no boot, no hardware-audio claim, Makefile
registration proposed to the Makefile owner afterwards (never assumed).

### T1 — w48-audio-compose (implementation): production audio composition with checked retirement

- Where: new composition unit (suggest `platform/host/game_media_session.c/h`)
  implementing the `d2r_game_runtime_session_hooks` contract
  (`platform/host/game_runtime_session.h:12-26`) so that `release_media` calls
  `d2r_game_audio_try_close` (`platform/host/game_audio_binding.c:81`) and maps
  1→READY, 0→PENDING, −1→FAILED, retaining the arena until 1 — exactly the
  contract `game_audio_binding.h:43-51` documents and W45_AUDIO_CLEANUP
  proposes for hosts. Composition order per header contract: `init`
  (`game_audio_binding.c:33`, MIX) → `register(D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED)`
  before guest entry (abort startup + retire dispatch on failure) →
  `attach`/`attach_sdl` (exactly one output owner) → `d2r_game_audio_merge_targets`
  union installed by the dispatch owner and freed only after all
  dispatch/gfx references retire.
- Bounded check: one focused authored-PE test (pattern: wave45
  `runtime_integration_test.c` link set from
  `tests/astra_wave41/test_runtime_session_recipe.py` SOURCES) asserting:
  register-before-guest ordering, single attach, media FAILED→PENDING→READY
  retry without repeating producer fence or output close, same-arena reinit
  refused until close completes, merge-target collision rejection surfaces as
  failed startup.
- Proposed owner: new flash/astra implementation lane `w48-audio-compose`,
  successor of terminal w45-audio-cleanup-repair / w46-audio-independent;
  coordinate with active w47-audio-registration (its Makefile lanes must keep
  passing unchanged) and with the audio_stub/Bink owner before the approved
  registration replaces dsound names/ordinals (binding header lines 28-32).

### T2 — w48-cine-activation (implementation): cine playback-provider installation, ordering, and teardown

- Where: production installer for `d2r_cine_playback_provider_create` +
  `d2r_cine_playback_provider_callbacks` + `d2r_audio_set_bink_playback`
  (`platform/host/cine_playback_provider.c:88-105`,
  `runtime/src/audio_stub_adapters.c:69`), resolving the W36 activation
  blocker: define and implement the precedence between
  `d2r_register_bink_smack_stubs` (`runtime/src/bink_smack_register.c:190`) and
  the provider for the shared binkw32 imports (DoFrame/Wait/CopyToBuffer/
  NextFrame + lifecycle), plus uninstall (`d2r_audio_set_bink_playback(NULL)`)
  → provider destroy (movie may still be open, per W42 teardown assertions) →
  binding reset before media release. Surface/lock services must come from the
  existing production `cine_graphics_lock.c` bridge (`with_surface` +
  monotonic clock injection are mandatory provider inputs, W36 contract).
- Bounded check: one focused installation-order test reusing the authored
  PE/IAT builder (`tests/claude_wave4/audio_stub_test.c`) and the RAW2 decoder
  seam from `tests/astra_wave42/cine_full_chain_test.c`: stub-only → stub
  behavior; provider installed → provider entries win; provider uninstalled →
  stubs or uninstalled zeros per the decided precedence; no trap leakage into
  vendor returns.
- Proposed owner: new lane `w48-cine-activation`, successor of terminal
  w36-cine-runtime-routing; must coordinate with the audio_stub/Bink owner
  (W36 explicitly forbids self-activation from that lane).

### T3 — w48-apple-audio-owner (implementation): one audio ownership decision for the Apple session path

- Where: `platform/apple/apple_session.c:59-68` (`open_audio`) attaches output
  hooks with no production adapter init/registration on that path — tree-wide,
  `d2r_dsound_init` is reachable in `platform/` only through the binding
  (`game_audio_binding.c:37`), and `app_main.c` never opens audio. W45_AUDIO_CLEANUP
  forbids mixing direct-lifecycle and binding ownership. Task: pick ONE owner
  and implement it — (a) apple session composition adopts the binding
  (init/register/`attach_sdl`, checked `try_close` at `try_join`/`destroy`
  before arena teardown), or (b) direct ownership completed explicitly
  (documented init+register at session creation, checked `d2r_dsound_try_shutdown`
  in `audio_close`, arena retained until complete). Remove or gate the other
  path so exactly one output owner exists.
- Bounded check: one focused test linking `apple_session` + the chosen owner
  with authored hooks (SDL dummy, pattern of `checks/session_audio_test.c`):
  open-before-init refused or initialized per decision, close/join exactly
  once, checked close retry on injected unmap failure, destroy refused while
  pending.
- Proposed owner: new lane `w48-apple-audio-owner`, successor of terminal
  w39-apple-completion; must agree with T1's owner on the single output-owner
  rule before either lands.

### T4 — w48-media-lane-register (test/build): register the verified-but-unregistered media fixtures

- Where: Makefile (+ `tools/check_test_registration.py` curated census),
  **after** active w47-audio-registration lands the de8b899 pair. Exact
  candidates from this session's census: `cine_full_chain_test.c` (wave42),
  `cine_graphics_lock_test.c` (wave40), `cine_surface_provider_bridge_test.c`
  (wave39), `cine_routing_test.c` (wave36), `runtime_session_review_test.c`
  (wave41), `test_media_teardown_recipe.py` (wave42; runner-style lane, so
  expect the same direct-reference census nuance as `audio_run.py` — either a
  wrapper lane or a curated entry, not a fake green). Each lane needs its
  source list from the wave's own verified report (`CINE_FULL_CHAIN.md`,
  `CINE_RUNTIME_ROUTING.md` verify scripts, `MEDIA_TEARDOWN_RECIPE.md`).
- Bounded check: `python3 tools/check_test_registration.py --candidate <each>`
  reports REGISTERED; each new target runs green once standalone (nice-10,
  unique build dir) before any CI wiring claim; no existing target renamed.
- Proposed owner: new flash/test lane `w48-media-lane-register`, successor of
  terminal w42-census-update; blocked on w47-audio-registration completing.

### Designated future activation site (not a task here)

`platform/host/host_main.c:127-234` (`game_thread`) is still the demo loop; it
is where T1's composition eventually runs. Wiring it is world/boot-owner scope
and would cross active boot lanes — recorded here only so T1 keeps its
composition host-agnostic and boot-free.

## Explicit non-claims

No guest boot, no in-game audio, no hardware audio device, no Apple-device
execution, no real-movie end-to-end playback, no whole-project acceptance.
All cited verification results are quoted from the named prior reports; the
only commands executed this session are the census and greps recorded in
`status/w47-media-next.md`.
