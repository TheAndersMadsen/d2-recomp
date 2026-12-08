### TO orchestrator — publish Apple view before queued input (2026-10-07T19:39:11Z)
What: In platform/apple/app_main.c SDL_AppIterate, immediately before each
handle_event(app, &queued.event), after unlocking events_lock, publish a
zero-initialized d2r_host_view using d2r_sdl_video_get_view then
d2r_apple_controls_view. Keep the existing post-session-pump publication.
Why: Authored real-SDL resize test shows stale geometry maps (.25,.25) to
(450,350) rather than (175,125) after 800x600 -> 1800x1400. See
APPLE_INPUT_WIRING.md for exact snippet and limits; frozen after-_n2dpm2u
wiring fixture passes 108 checks. app_main is read-only in this task.
Blocking: no (owned fix done; caller integration remains).

### TO w29-build-register — register focused Apple bridge fixture (2026-10-07T19:39:11Z)
What: Register tests/astra_wave32/apple_input_wiring_test.c with real
platform/apple/apple_input_sdl.c, apple_controls.c, platform/host/sdl_input.c,
SDL3 and libm/pthread, SDL_VIDEODRIVER=dummy. Coordinate portable fixture runner
registration with w31-fixture-extension; Apple CMake belongs to w28-identity-repair.
Why: 108 checks pass with GCC, Clang and ASan/UBSan; baseline has 16 failures.
Exact standalone reproduction in docs/fleet/APPLE_INPUT_WIRING.md.
Blocking: no. Global aggregate deliberately not rerun by this worker.
