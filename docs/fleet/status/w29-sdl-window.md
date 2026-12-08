# w29-sdl-window — done

READY TO COMMIT:
- tests/astra_wave29/sdl_window_input_test.c
- docs/fleet/SDL_WINDOW_INPUT.md
- docs/fleet/status/w29-sdl-window.md
- docs/fleet/outbox/w29-sdl-window.md

VERIFY: `python3 build/w29-sdl-window/verify.py`
Final unique frozen run: build/w29-sdl-window/run-w6fs71gc/.
GCC, Clang, Clang ASan/UBSan, each dummy and offscreen:
`sdl_window_input_test: dummy: 276 checks, 0 failures`
`sdl_window_input_test: offscreen: 276 checks, 0 failures`
All six exit0; all three builds exit0; live input drift []; no sanitizer reports.
One nice10 compiler at a time. Portable source/link recipe in SDL_WINDOW_INPUT.md.
`python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

STATUS: done within ownership. Actual SDL window/queue/public POLLED bridge to
real guest MSG. Authored resize/scaled bounds/release/focus, not device proof.
Resize does not update bridge view automatically; fixture asserts stale view,
then explicit publish and corrected bounds. Desktop/Apple startup gaps documented.
Earlier fixture-setup failures retained and explained in report. No production,
boot/canonical, shared build/CI edits, installs, git writes or nested agents.
Private runner/logs only under build/w29-sdl-window/. No applicable AGENTS.md.
PROPOSALS: build owner can register focused optional SDL lane; application owner
must compose backend lifetime and geometry with one SDL consumer.
NEXT: review fixture, then separately validate visible-device release delivery.
