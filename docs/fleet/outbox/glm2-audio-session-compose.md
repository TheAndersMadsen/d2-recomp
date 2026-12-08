# glm2-audio-session-compose — outbox (wave 44)

## FILES

- `tests/glm_wave2/audio_session_compose_test.c` — new; guest-authored
  buffer through the real COM/DSOUND adapter chain via real dispatch
  (DirectSoundCreate -> CreateSoundBuffer -> Lock/Unlock -> Play/Stop/
  GetStatus/GetPosition), drained by the SDL3 dummy-driver callback through
  the adapter mixer (wave-31 `d2r_dsound_output_open` ownership, wave-44
  single-consumer accumulation, close join fence). Analytic oracles from
  the authored input (bit-exact memcmp + FNV), play/stop/position lifecycle
  checks, drain-before-play and double-stop negatives, alarm(60). 157
  checks.
- `docs/fleet/AUDIO_SESSION_COMPOSE.md` — composed pipeline, pin comparison
  across production/bridge/session lanes, honesty notes, proposals
  (80 lines).
- `docs/fleet/status/glm2-audio-session-compose.md` — lane status.

## VERIFY

`build/glm2-audio-session-compose/run-xHxmql7C`, GCC 16.1.1 + Clang 22.1.8
(aarch64); link set = test + `runtime/src/{dsound_adapters,mixer,winshim,
dispatch,cpu,pe_image,address_space,user32shim,palette}.c` +
`platform/apple/apple_audio.c` + `platform/host/sdl_audio.c` +
`$(pkg-config --libs sdl3) -pthread -lm`:

```text
gcc compile exit 0 / clang compile exit 0
audio session compose: PASS guest COM buffer -> DSOUND adapters -> mixer -> SDL3 dummy callback, analytic FNV oracle, lifecycle + negative controls (157 checks)
gcc run exit=0 / clang run exit=0
```

`--print-hashes`: `compose_guest_mono 0e02a725`, `compose_guest_silence
76efddc5`, `stop_guest_tail 38699dc5` — asserted equal to the in-run
analytic oracle. Also green: 10 repeat runs; `-O1` ASan+UBSan
(`detect_leaks=1`) clean teardown (no live threads/allocations);
sensitivity control `negctl-wazPevca` exits 1 naming the oracle checks.
Aggregate gates at close of work: `make poc test runtime` exit 0;
`python3 tools/repo_guard.py tree` -> clean (0 violations).

## NEXT

Boot-lane owners: the composed order this lane proves — COM play before
output open (cursor determinism), one output owner via
`d2r_dsound_output_open(d2r_apple_audio_sdl_hooks(), NULL)`, COM objects
retained past output close, `d2r_dsound_shutdown` before dispatch/arena
teardown — is the exact integration shape named in
AUDIO_ACTIVATION_CONTRACT.md; a Makefile lane for this test is proposed in
the doc and needs only the build-rules owner.
