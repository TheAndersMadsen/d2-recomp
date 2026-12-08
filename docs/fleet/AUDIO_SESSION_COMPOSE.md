# Audio session compose: guest buffer to dummy sink

2026-10-08, wave 44 `glm2-audio-session-compose`. Composes the three landed
audio lanes in one process: a GUEST-AUTHORED buffer flows through the real
COM/DSOUND adapter chain (wave 31 shape) and is drained by the SDL3
dummy-driver callback through the production mixer. 157 checks, alarm(60).

## The composed pipeline

```
test: LCG s16 PCM written into a LOCKED guest span (arena + real dispatch)
 -> DirectSoundCreate -> CreateSoundBuffer(3) -> Lock(11) -> Unlock(19)
    -> Play(12)/Stop(18) -> GetStatus(9)/GetPosition(4)
 -> d2r_dsound_output_open(test hooks) -> SDL3 dummy stream (paused)
    -> start -> SDL audio thread (ONLY renderer): d2r_dsound_render_callback
    -> mixer -> test sink -> null sink
```

Single consumer: cursors advance only inside `d2r_dsound_render` (first
post-open pull == authored frame 0); content is read only after
`d2r_dsound_output_close` joins the audio thread (wave-31 lifetime fence).

## Oracles — computed from the authored input, not frozen

Buffers are 48000 Hz (adapter `prepare()` step == 1<<32, frac == 0): the
mixer consumes each authored s16 once, output float = `s16 *
(1.0f/32768.0f)` at unity gains, mono duplicated. The test computes that
reference and requires bit-exact memcmp + FNV-1a: compose_guest_mono
`0e02a725` (4096 frames == oracle), compose_guest_silence `76efddc5`
(512 post-end frames == zeros), stop_guest_tail `38699dc5` (2048-frame
tail after Stop == zeros). Negatives: drain-before-play -> exact-0.0f
silence; natural completion -> status 0 + cursor reset; double Stop
idempotent; stop freezes the cursor across 8k+ further drained frames.
Flipping the oracle gain 1e-7 in a private copy exits 1.

## Pin comparison across the landed lanes

| lane             | inputs                     | oracle form           | result |
|------------------|----------------------------|-----------------------|--------|
| production (w42) | authored WAV, main render  | frozen FNV pins       | pinned |
| SDL bridge (w44) | same WAVs, SDL pulls       | same frozen FNVs      | exact  |
| wave-31 session  | constant 8192 via real COM | exact float == 0.25   | exact  |
| this lane        | LCG PCM, real COM + SDL    | analytic memcmp + FNV | exact  |

Constants differ by construction (different inputs); the comparable
property — bit-exactness vs an independently computed reference — holds.

## Exact link set and reproduction (repository root)

Shipped sources only — the wave-31 audio lane's runtime set minus the
apple-session objects (SDL3 dev files present, pkg-config sdl3 = 3.4.16):
the test + `runtime/src/{dsound_adapters,mixer,winshim,dispatch,cpu,
pe_image,address_space,user32shim,palette}.c` + `platform/apple/
apple_audio.c` + `platform/host/sdl_audio.c`; exact compile block in the
test header (`-std=c11 -O0 -g -Wall -Wextra -Werror -ffp-contract=off`,
sdl3 cflags/libs, `-pthread -lm`, `timeout 60s`).
Executed 2026-10-08 (`build/glm2-audio-session-compose/run-xHxmql7C`, GCC
16.1.1 + Clang 22.1.8, aarch64): PASS from both, 10 repeats, `-O1` ASan+
UBSan (`detect_leaks=1`) clean — teardown = close fence -> shutdown ->
region-free check -> teb unbind -> dispatch -> `d2r_mem_destroy` == 0
(wave-31 closure order); waits bounded (5 s), alarm(60).

## Honesty notes

The SDL3 **dummy** driver pulls to a null sink: callbacks, pacing and byte
pulls are real; nothing reaches a speaker and no device is claimed; device
output remains the Apple shell's job (`d2r_apple_session_open_audio`,
AUDIO_ACTIVATION_CONTRACT.md). The apple_session worker is not exercised
here (that is wave-31's). No DLL export evidence.

## PROPOSALS (files this lane does not own; exact diffs on request)

1. `Makefile` (build-rules owner): a `test-audio-session-compose` lane with
   the exact link set above, `timeout 60s` (mirrors `test-audio-async`).
2. Boot-lane integration (AUDIO_ACTIVATION_CONTRACT.md ordering): after
   `d2r_dsound_init(mem, D2R_DSOUND_MIX)`, open the output once on the
   owner thread; keep COM objects alive until after output close; then
   `d2r_dsound_shutdown()` before dispatch/arena teardown. One output
   owner; never render manually while attached. (Natural-completion pins
   complement the wave-31 held-callback stop/natural cases.)
