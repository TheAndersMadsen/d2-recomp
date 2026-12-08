### TO root — SDL window integration ready (2026-10-07)
What: review tests/astra_wave29/sdl_window_input_test.c and docs/fleet/SDL_WINDOW_INPUT.md.
Why: final frozen run build/w29-sdl-window/run-w6fs71gc/ gives 276 checks/0fail
on each dummy/offscreen backend in GCC, Clang, Clang ASan/UBSan. Public SDL pump
now exercised through guest MSG; no mapper mocks. Resize ignored until caller
publishes view, proven explicitly. Desktop uses older input queue; Apple shell
still needs host/startup installation. No real-device/capture/gameplay claim.
Blocking: no.

### TO w29-build-register — optional SDL window fixture (2026-10-07)
What: optional focused target using the five-source link recipe in
SDL_WINDOW_INPUT.md; no registration edited by this owner.
Why: six frozen executions pass; SDL3 video dummy/offscreen availability needed.
This adds actual window/SDL queue polling beyond wave28 direct-event checks.
Blocking: no.
