# Apple queued-input geometry order — w33

`SDL_AppIterate` now publishes a zero-initialized `event_view` through
`d2r_sdl_video_get_view` and `d2r_apple_controls_view` after releasing the queue
mutex and immediately before each `handle_event`. The existing post-session-pump
publication remains before input tick. This is a six-line insertion into the
inherited dirty application; launch gates, session/completion handling, text
ownership, cancellation and renderer paths are preserved.

The touch bridge queries current logical window dimensions during delivery.
Previously a queued touch could use these new dimensions with the previous
controls view, including before the first normal iterate publication. The
wave32 authored resize fixture demonstrates 800x600 -> 1800x1400: (.25,.25)
maps to (450,350) with the stale view and (175,125) after publication. Each
event now gets current geometry; historical geometry at enqueue time is not
reconstructed. Publication after the pump is still needed because a submitted
frame can change game dimensions.

## Failure behavior inspected

The real video getter returns without writing for a null video/output. With a
video it initializes window dimensions to zero, queries SDL, and clears the
output if fitting fails (including invalid surface/window dimensions).
Zero-initialization of the event-local view makes the no-write path defined.
Controls reject invalid/zero views and retain their last valid geometry: this
change does not promise invalid geometry clears old controls state. The caller
harness tests a no-write third query after two valid publications. The inherited
post-pump local view is unchanged; normal app initialization requires a video.

## Verification

Run from the repository root:

```sh
python3 tests/astra_wave33/apple_geometry_order_test.py
python3 tools/repo_guard.py tree
```

The Python stdlib runner freezes C sources, local headers and itself under a
unique `build/w33-apple-geometry/verify-*` directory, records SHA256s, exact
compiler/executable argv (`*.command`), output (`*.log`), return codes and final
live-input drift. It uses one nice10 compiler at a time. GCC and Clang use
C11/O1/debug plus `-Wall -Wextra -Werror`. SDL execution sets
`SDL_VIDEODRIVER=dummy`; installed SDL3 3.4.16 headers/libraries are external and
not frozen. No installation, global aggregate, canonical or generic private
build is performed.

Three complementary checks:

- Source assertions check zero-initialized, unconditional publication inside
  the dequeue loop after unlock, and the retained pump/publication/tick order.
- A compiled harness executes the actual extracted queue loop and application
  struct with real SDL mutexes and real controls. Scripted getter and handler
  verify first/every-event publication, view changes between consecutive events,
  a no-write query, text relocation, ring wrap, empty queue and overflow cancel.
  A negative control removes only the three new publication statements and
  must exit 1. This is a queue-loop harness, not full SDL_AppIterate execution.
- The unchanged wave32 real-SDL wiring fixture runs all 108 checks, including
  actual window resizing and actual bridge/controls/mapper calls. Full
  `app_main.c` compiles to an object separately in its Linux shell configuration;
  it is not linked or launched by this verification.

Passing frozen run: `build/w33-apple-geometry/verify-90b8_qo8`.
Both compilers emitted these results (output excerpts):

```text
source order: PASS (unlocked per-event publication; post-pump publication retained)
caller queue: PASS (first/every event, no-write view, text, wrap, empty, overflow)
apple_input_wiring_test: 108 checks, 0 failures
live input drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

All eight builds exited 0; both negative controls exited 1 as expected, and
both fixed caller and both resize runs exited 0. Negative controls report
`FAIL: gets == deliveries` and stale/uninitialized controls geometry.

Initial run `verify-jemvz71h` failed four harness builds because SDL_main's
callback implementation collided with test main; the standalone generated
harness now omits SDL_main.h and uses SDL_MAIN_HANDLED. Production macros are
unchanged. Both initial shell object builds and real-SDL tests passed; initial
drift was also empty. This failure is retained in the frozen evidence.

No Apple SDK/device/simulator, full callback execution, physical input, HiDPI,
guest startup, gameplay, sanitizer or aggregate claim. No applicable AGENTS.md
was found on inspected ancestor/owned paths. All non-owned files are read-only.
