# SDL window event-pump integration — wave29

The authored [fixture](../../tests/astra_wave29/sdl_window_input_test.c) passes
276 checks on each of Linux SDL3's `dummy` and `offscreen` video drivers with
GCC, Clang, and Clang ASan/UBSan. This creates a real SDL window object and runs
the existing public SDL polling route. It is **synthetic backend evidence, not
real-device, visible-window, OS capture, or gameplay proof**.

Unlike the wave28 direct event-handler tests, this fixture initializes SDL video,
creates a hidden resizable window with a nonzero window ID, changes its actual
size with SDL_SetWindowSize, reads the size back, and enqueues authored events
with SDL_PushEvent. Delivery runs through:

`SDL queue → d2r_u32_host_pump → SDL_PollEvent → production translation and
 d2r_host_map_pointer → host ring → installed USER32 backend → PeekMessageA
 → 28-byte MSG in the real guest memory arena`.

No mapper, queue, or resize math is mocked. A terminal WndProc callback returns
success for window construction; input messages are inspected, not dispatched
to a translated game procedure. No renderer or framebuffer is involved.

## Contracts exercised

- Before polling, queued mouse events have not reached the guest queue; after
  polling, the relevant SDL event types are absent and expected guest messages
  have the correct HWND, message, flags, signed lParam coordinates and MSG.pt.
- Native 800×600 input works. Actual window resize to 1800×1400 plus an authored
  resize event does **not** update the bridge's view: `(99,300)` still maps as
  native `(99,300)` until the owner explicitly publishes the new fitted view.
  This is a tested integration requirement, not an automatic-resize claim.
- Publishing the production fitted view yields content `[100,1700)×[100,1300)`.
  Presses at `(99,700)`, `(900,99)`, `(1700,700)`, `(900,1300)` are rejected;
  subsequent inside releases produce no guest button message. outside_clicks
  is exactly four. Top-left and last-inside-pixel clicks remain accepted.
- An accepted `(901,701)` down maps to `(400,300)`; the matching delivered
  release at `(99,700)` maps to clamped `(0,300)` and clears held state.
  Async state changes at host translation; GetKeyState changes on MSG removal.
- Authored focus loss while held yields button-up, inactive activation, then
  kill-focus in order. Both held-state APIs clear; a late physical up yields no
  duplicate message. Focus regain yields activation then set-focus.
- A second actual resize to 400×300 and explicit view publication maps
  `(200,150)` to `(400,300)`. No drops or wrong-mode calls occur; exactly one
  held input is released by focus loss.

## Verification and reproducibility

Executed on 2026-10-07 with existing SDL3 `3.4.16`:

```sh
python3 build/w29-sdl-window/verify.py
python3 tools/repo_guard.py tree
```

Final frozen run: `build/w29-sdl-window/run-w6fs71gc/`. `manifest.json` records
SHA256 of all copied source/header inputs and read-only app-wiring snapshots;
`*.command` contains each exact nice10 compile argv relative to `frozen/`;
`*.build.log`, six backend logs, `results.json`, and `drift.json` retain evidence.
One compiler ran at a time. All builds used C11/O1/g/Wall/Wextra/Werror; the
sanitizer lane additionally used address/undefined sanitizers, no recovery,
and `ASAN_OPTIONS=detect_leaks=1`. All builds and all six executions exited 0,
with no sanitizer diagnostics. Actual output for each compiler lane:

```text
sdl_window_input_test: dummy: 276 checks, 0 failures
sdl_window_input_test: offscreen: 276 checks, 0 failures
live input drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The private runner is not required to reproduce. A portable GCC lane from the
repository root (repeat with clang, adding sanitizer flags for that lane):

```sh
sdl_run=$(mktemp -d build/w29-sdl-window/recheck-XXXXXX)
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror \
  $(pkg-config --cflags sdl3) -Iruntime/include -Iplatform/host \
  tests/astra_wave29/sdl_window_input_test.c \
  platform/host/user32_host_input.c platform/host/sdl_input.c \
  runtime/src/user32shim.c runtime/src/address_space.c \
  $(pkg-config --libs sdl3) -pthread -o "$sdl_run/test"
"$sdl_run/test" dummy
"$sdl_run/test" offscreen
```

A driver/window initialization failure exits 2, not a passing skip. Earlier
private attempts are retained: `run-pk0e3i01` had two fixture setup assertion
failures in every lane (missing WndProc); `run-_sao4ly0` aborted every execution
because the initial terminal callback deliberately aborted and window creation
invoked it. These were fixture construction errors, not production failures.
`run-uwqze1qc` passed all six cases; the final run above also includes the
corrected callback comment. No wave28 2,091-check rerun is substituted here.

## Read-only application wiring findings

Frozen source supports these bounded findings:

- [host_main.c](../../platform/host/host_main.c) creates `d2r_host_input`, publishes
  the video view each loop and calls `d2r_host_input_pump`. It consumes the older
  host queue; it does not install `d2r_u32_host` into USER32. The fixture supplies
  the missing composition explicitly; it does not establish executable wiring.
- [user32_host_input.c](../../platform/host/user32_host_input.c) has no resize
  translation case. The app owner must update the view before polling input
  against new geometry. The polled bridge consumes the global SDL queue and
  does not filter by window ID; this one-window fixture cannot establish
  multi-window routing or preservation of unrelated SDL events.
- [sdl_video.c](../../platform/host/sdl_video.c) gets logical window size and
  calls the same fit helper. This fixture uses that helper with SDL_GetWindowSize
  directly; it does not execute the video adapter or validate HiDPI rendering.
- [app_main.c](../../platform/apple/app_main.c) initializes guest input with a
  NULL host and explicitly leaves its session unstarted. Its callback input
  path is Apple controls/virtual snapshots. [apple_session.c](../../platform/apple/apple_session.c)
  attaches a borrowed host on start but does not install the USER32 backend.
  Startup remains the owning agent's work; no Apple changes were made.
- [boot_probe.c](../../platform/host/boot_probe.c) installs its scripted
  `g_input_backend`; its guest-coordinate input is separate from this SDL route.
  No boot execution or canonical build was performed.

Next application work: establish one SDL consumer, install/uninstall the chosen
backend around guest lifetime, and publish geometry at the correct point.
Callback-driven apps must forward events through their pushed/virtual route,
not add a competing SDL poller. Real-window focus/capture and outside-window
release delivery need a separate visible-device test. SDL_PushEvent supplies
already-authored coordinates and focus notifications; it does not prove those
would be generated or delivered by an OS. No SetCapture/SDL_CaptureMouse behavior,
import-adapter marshalling, queue saturation, simultaneous guest thread, actual
mouse, display configuration, game assets, or full aggregate was exercised.

This fixture is not registered in shared Makefile/CI; registration belongs to
the build owner. Production code and other agents' dirty work were preserved.
