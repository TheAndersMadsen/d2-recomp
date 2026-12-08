# w32-apple-input-wiring

STATUS: done within owned scope; caller geometry integration proposed, not applied.

READY TO COMMIT:
- platform/apple/apple_input_sdl.c
- platform/apple/apple_input_sdl.h
- tests/astra_wave32/apple_input_wiring_test.c
- docs/fleet/APPLE_INPUT_WIRING.md
- docs/fleet/status/w32-apple-input-wiring.md
- docs/fleet/outbox/w32-apple-input-wiring.md

Fix: floor bounded touch coordinates to preserve negative subpixel exclusion;
matching up/cancel clears only primary touch ownership even when coordinates or
window size are unusable. Existing source ownership and flush retries retained.

VERIFY (actual):
- `python3 build/w32-apple-input-wiring/verify.py before`: GCC compile exit 0;
  fixture exit 1, `apple_input_wiring_test: 108 checks, 16 failures`.
  Frozen run before-ksnfxtb9; live input drift [].
- `python3 build/w32-apple-input-wiring/verify.py after`: exit 0. Nine sequential
  nice10 builds and executions (GCC/Clang/Clang ASan+UBSan, three fixtures).
  `apple_input_wiring_test: 108 checks, 0 failures`
  `apple SDL controls: PASS (finger cancel, virtual gamepad hotplug, buttons/trigger, disconnect releases)`
  `apple_controls_test: 115 checks, 0 failures`
  Frozen run after-_n2dpm2u; live input drift []; no sanitizer diagnostics.
- `python3 tools/repo_guard.py tree`: exit 0,
  `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Re-run after runner and repo_guard above. Portable compiler command and exact
caller snippet are in APPLE_INPUT_WIRING.md. The before command on changed source
will pass; original failing snapshot/logs remain in before-ksnfxtb9.

PROPOSALS: app_main publishes view after queued events, while touch reads current
window size; insert publication before each handle_event, retain post-pump update.
Add focused fixture to build registration through owners. No non-owned edits.

LIMITS: Linux SDL3 dummy authored event/direct C API proof, no device, callback
queue, USER32 guest, gameplay, canonical build or aggregate claim. SDL3 3.4.16
external headers/libs not frozen. No applicable AGENTS.md found on inspected
workspace ancestor/owned paths. No installs, git writes or nested agents.

NEXT: app owner integrates and tests pre-event geometry publication; build owners
register fixture and run their aggregate.
