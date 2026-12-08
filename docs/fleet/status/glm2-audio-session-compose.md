# glm2-audio-session-compose — lane status (wave 44)

Owner: glm2-audio-session-compose (flash). Composition lane; dsound_adapters/
mixer/dispatch/sdl_audio/apple_audio production sources read-only; no git
writes, no boot, no Blizzard bytes in tracked files.

## Delivered

`tests/glm_wave2/audio_session_compose_test.c` — the guest-to-speaker-shaped
path, dummy sink: synthetic PCM authored INTO GUEST MEMORY and pushed
through the real DirectSound COM chain with real dispatch
(DirectSoundCreate -> CreateSoundBuffer -> Lock -> guest writes -> Unlock
-> Play), then drained by the SDL3 dummy-driver callback through the
adapter's mixer exactly like the wave-44 bridge lane, via
`d2r_dsound_output_open` with the wave-31 hook-forwarding shape. Oracles
are analytic — computed from the authored input through the documented
mixing semantics (48000 Hz buffers, frac-0 interpolation, unity gains,
`s16 * (1/32768)`) — asserted bit-exact (memcmp) plus FNV-1a. Lifecycle
per the async-lifecycle contract: play cursor advances with drained
frames, natural completion resets status/cursors, explicit stop freezes
the cursor and yields exact silence, double-stop idempotent; negative
drain-before-play scenario drains only exact 0.0f. Single consumer (SDL
audio thread), content read only after the close join fence,
alarm(60)-guarded, 157 checks.

`docs/fleet/AUDIO_SESSION_COMPOSE.md` — composed pipeline diagram, pin
comparison across the three landed lanes, honesty notes, proposals
(80 lines).

## Verification (2026-10-08, build/glm2-audio-session-compose/run-xHxmql7C)

GCC 16.1.1 and Clang 22.1.8, aarch64 Linux, `-std=c11 -O0 -g -Wall -Wextra
-Werror -ffp-contract=off` + pkg-config sdl3, link set = test +
runtime/{dsound_adapters,mixer,winshim,dispatch,cpu,pe_image,address_space,
user32shim,palette}.c + apple_audio.c + sdl_audio.c:

```text
gcc compile exit 0 / clang compile exit 0
audio session compose: PASS guest COM buffer -> DSOUND adapters -> mixer -> SDL3 dummy callback, analytic FNV oracle, lifecycle + negative controls (157 checks)
gcc run exit=0 / clang run exit=0
```

`--print-hashes`: compose_guest_mono `0e02a725`, compose_guest_silence
`76efddc5`, stop_guest_tail `38699dc5` (input-relative; the assertion is
equality with the in-run analytic oracle). Also green: 10 repeat runs, and
`-O1` ASan+UBSan (`detect_leaks=1`) — zero leaks at teardown (output close
join fence -> `d2r_dsound_shutdown` -> DSOUND region free ->
`d2r_teb_install(NULL)` -> `d2r_dispatch_shutdown` -> `d2r_mem_destroy`
== 0). Sensitivity control (oracle gain flipped 1e-7 in a private copy,
`build/glm2-audio-session-compose/negctl-wazPevca`) exits 1 naming the
memcmp and FNV checks. Aggregate gates at close of work: `make poc test
runtime` exit 0; `python3 tools/repo_guard.py tree` -> clean (0 violations).

## Status

Done at the test layer: guest-authored bytes now demonstrably reach the
SDL dummy sink through the exact COM/dispatch shape the game uses, with
bit-exact oracles and the wave-31 lifecycle/teardown order. Unchanged:
dummy-driver output is a null sink; guest DSOUND activation stays behind
the activation contract's owners; the apple_session worker composition is
wave-31's; no device playback, boot, or gameplay claim.
