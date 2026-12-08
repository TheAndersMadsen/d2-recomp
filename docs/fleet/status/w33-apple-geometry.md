# w33-apple-geometry

STATUS: done within owned geometry scope.

READY TO COMMIT:
- platform/apple/app_main.c
- tests/astra_wave33/apple_geometry_order_test.py
- docs/fleet/APPLE_GEOMETRY_ORDER.md
- docs/fleet/status/w33-apple-geometry.md
- docs/fleet/outbox/w33-apple-geometry.md

App change: six inserted lines publish a zero-initialized host view after queue
unlock immediately before every handle_event. Existing post-pump publication,
all inherited dirty app edits and launch gates preserved.

VERIFY (exact commands, actual output excerpts):

```sh
python3 tests/astra_wave33/apple_geometry_order_test.py
```

Exit 0, frozen `build/w33-apple-geometry/verify-90b8_qo8`:

```text
source order: PASS (unlocked per-event publication; post-pump publication retained)
gcc-shell: exit 0 (expected 0)
gcc-caller-before: exit 1 (expected 1)
gcc-caller: exit 0 (expected 0)
caller queue: PASS (first/every event, no-write view, text, wrap, empty, overflow)
apple_input_wiring_test: 108 checks, 0 failures
clang-shell: exit 0 (expected 0)
clang-caller-before: exit 1 (expected 1)
clang-caller: exit 0 (expected 0)
caller queue: PASS (first/every event, no-write view, text, wrap, empty, overflow)
apple_input_wiring_test: 108 checks, 0 failures
live input drift: []
```

All eight sequential nice10 GCC/Clang builds exit 0 with -Wall -Wextra -Werror.
Initial run verify-jemvz71h failed harness compilation due to SDL callback main
collision; fixed only the harness's include/macro setup. See evidence doc.

```sh
python3 tools/repo_guard.py tree
```

Exit 0: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

PROPOSALS: optional focused test registration belongs to w32-build-finish;
no Makefile, CMake, startup, session or gfx edits. Invalid views retain previous
controls geometry; no clearing behavior claimed. No applicable AGENTS found.

NEXT: orchestrator reviews narrow insertion atop inherited app changes; build
owner handles aggregate registration/checks. No device/full app execution claim.
