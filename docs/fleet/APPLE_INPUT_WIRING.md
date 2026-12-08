# Apple SDL input wiring — wave32

The real `apple_input_sdl.c` bridge had two demonstrated defects. Negative
subpixel window coordinates were truncated toward zero, admitting a touch just
outside the top/left window edge. Matching finger-up/cancel events with nonfinite
coordinates or a failed window-size query were discarded, leaving touch held.
The owned bridge now floors bounded window coordinates and releases the matching
primary touch source at its last position when release geometry is unusable.
Overlay/gamepad ownership remains independent; failed sink delivery still retries
through the existing controls flush. No controls, mapper, USER32, session, or
application implementation was changed.

## Evidence

`tests/astra_wave32/apple_input_wiring_test.c` calls public init/event/tick/destroy
functions, actual controls functions and the actual shared SDL pointer mapper.
It creates a real hidden resizable SDL window on Linux's dummy backend, authors
SDL_Event values, and observes pointer/key/keyboard sink callbacks. The sink can
reject delivery. No SDL functions or production mapping functions are mocked.
Passing NULL as the bridge window deliberately exercises real SDL query failure;
it is not a claim that an Apple window disappears this way in normal operation.
Events are delivered directly to the bridge, not through SDL_PollEvent or the
application callback queue.

108 checks cover:

- Negative subpixel top/left and half-open right/bottom window boundaries;
  nonfinite presses; the shared mapper's one-pixel outside top/left rejection at
  2x letterboxing; valid coordinates and outside releases.
- Matching versus unrelated finger up/cancel with NaN coordinates and failed
  window lookup; independent overlay hold preservation and unchanged cursor;
  rejected cancel delivery followed by successful tick/flush.
- Focus loss and will-enter-background release all control sources and keyboard;
  both return zero so the caller can also notify USER32; late motion stays idle.
- Actual window resize plus authored resize event leaves the old published view
  intact. Explicit view publication fixes mapping during a held touch. A later
  0.5x resize and outside release use the new geometry.

Commands executed from the repository root:

```sh
python3 build/w32-apple-input-wiring/verify.py before
python3 build/w32-apple-input-wiring/verify.py after
python3 tools/repo_guard.py tree
```

Before changes, frozen `build/w32-apple-input-wiring/before-ksnfxtb9/` compiled
with GCC (exit 0) and the fixture exited 1:

```text
apple_input_wiring_test: 108 checks, 16 failures
live input drift: []
```

After changes, frozen `build/w32-apple-input-wiring/after-_n2dpm2u/` has nine
successful builds and nine successful executions: new wiring fixture, existing
`platform/apple/checks/sdl_controls_test.c`, and existing wave31 controls fixture,
each with GCC, Clang, and Clang ASan/UBSan. Output in each lane:

```text
apple_input_wiring_test: 108 checks, 0 failures
apple SDL controls: PASS (finger cancel, virtual gamepad hotplug, buttons/trigger, disconnect releases)
apple_controls_test: 115 checks, 0 failures
live input drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The sequential runner uses one nice10 compiler at a time, C11/O1/g and
`-Wall -Wextra -Werror`. Sanitizers use address/undefined, no recovery, frame
pointers and `ASAN_OPTIONS=detect_leaks=1`; no diagnostics occurred. Installed
SDL3 is 3.4.16. Each run records source/header and read-only caller snapshots in
`frozen/`, SHA256s in `manifest.json`, exact argv in `*.command`, outputs in
`*.log`, exits in `results.json`, and live-input comparison in `drift.json`.
Installed SDL headers/libraries are external dependencies, not frozen inputs.

Portable focused reproduction (run in an isolated snapshot for concurrent work):

```sh
mkdir -p build/w32-apple-input-wiring
apple_run=$(mktemp -d build/w32-apple-input-wiring/recheck-XXXXXX)
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror \
  $(pkg-config --cflags sdl3) -Iplatform/apple -Iplatform/host \
  tests/astra_wave32/apple_input_wiring_test.c \
  platform/apple/apple_input_sdl.c platform/apple/apple_controls.c \
  platform/host/sdl_input.c $(pkg-config --libs sdl3) -lm -pthread \
  -o "$apple_run/test"
SDL_VIDEODRIVER=dummy "$apple_run/test"
```

Repeat with clang; add `-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer` for its sanitizer lane. Initialization failures exit 2,
not a passing skip.

## Exact caller proposal (not implemented)

`SDL_AppIterate` in `platform/apple/app_main.c` drains queued events by calling
`handle_event` before its later `d2r_sdl_video_get_view` /
`d2r_apple_controls_view` publication. `d2r_sdl_video_get_view` fits the current
logical window size to the current game surface. Meanwhile the touch bridge
queries the current logical window size immediately. A resize therefore allows
new window dimensions to be paired with a stale view. The fixture demonstrates
800x600 -> 1800x1400: normalized (.25,.25) maps to (450,350) with the stale
native view versus (175,125) after the fitted 2x view is published.

The app owner should insert this immediately before each queued `handle_event`
call in `SDL_AppIterate`, after unlocking `events_lock`:

```c
d2r_host_view event_view = {0};
d2r_sdl_video_get_view(app->video, &event_view);
d2r_apple_controls_view(&app->controls, &event_view);
handle_event(app, &queued.event);
```

Keep the existing post-session-pump view publication, since a submitted frame
can change game geometry before the tick. Do not add another SDL poller. This
aligns each touch with the bridge's current-size semantics, including the first
event before the first iterate publication. Historical resize/touch queue
geometry would need a separate queue design; this proposal does not reconstruct
past window dimensions. Require a caller-level regression after integration.

No change to the existing focus/background USER32 cancellation calls is proposed:
`apple_user32_input_cancel` already clears controls and the attached host state.
The bridge's zero return on these events remains intact.

## Limits and ownership

Linux C proof only. No Apple SDK/device/simulator, physical touch/controller,
HiDPI renderer, UIKit coordinates, OS focus/capture delivery, application event
queue, guest USER32 messages, session startup, game assets or gameplay was run.
Only the existing SDL controls fixture uses a virtual gamepad. Multi-window and
multiple touch-device routing were not established. No installs, git writes,
nested agents, canonical build or global aggregate. `make poc test runtime`
remains the aggregate owner's responsibility. Registration of the new fixture
belongs to w29-build-register / w31-fixture-extension; Apple CMake remains with
w28-identity-repair. The inherited untracked owned bridge/header are included in
the handoff; all non-owned dirty files were left untouched.
