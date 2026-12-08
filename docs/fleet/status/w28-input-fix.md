# w28-input-fix — done

Fixed original-coordinate half-open bounds before scaled division in sdl_input.c.
Preserved clamped pointer outputs, accepted outside releases, focus-loss handling,
negative-origin views and signed virtual guest coordinates. No git writes,
installs, nested agents, schedules, boot/canonical/aggregate runs or game assets.
Other owners' dirty work preserved. No applicable AGENTS.md found.

READY TO COMMIT:
- platform/host/sdl_input.c
- tests/astra_wave26/game_input_path_test.c
- docs/fleet/GAME_INPUT_PATH.md
- docs/fleet/status/w28-input-fix.md
- docs/fleet/outbox/w28-input-fix.md
Private only: build/w28-input-fix/verify.py and unique run directories.

VERIFY (exact builds/logs and portable recipe in GAME_INPUT_PATH.md):
`python3 build/w28-input-fix/verify.py` executed before/fix/expanded snapshots.
Before run-e65f__oc, original fixture: GCC/Clang/ASan+UBSan each
`game_input_path_test: 1858 checks, 4 failures (all contracts)`, exit1.
Two !peek and two outside_clicks==1 failures; core1840 passed each.
After run-v5inln0w, identical fixture: each1858 checks/0failures, exit0.
Final run-y3x3ncv0: GCC/Clang/ASan+UBSan each:
`game_input_path_test: 1840 checks, 0 failures (core)`
`game_input_path_test: 2091 checks, 0 failures (all contracts)`
`host_input_test: 5304 checks, 0 failures`
`user32_host_input_test: 4625 checks passed`
All exit0, no sanitizer diagnostics, leak detection enabled. One nice10 compiler
at a time; unique frozen sources and SHA256 manifest; no live input drift.
`python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

STATUS: done within ownership. No whole-game/capture/startup readiness claim.
PROPOSALS: build owner may register default full fixture; startup/real-window
integration remains separately owned, as recorded in original wave26 report.
NEXT: root reviews this green package; build owner includes it in its own lane.
