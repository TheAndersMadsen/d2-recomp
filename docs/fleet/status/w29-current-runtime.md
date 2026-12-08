# w29-current-runtime — done, bounded acceptance

READY TO COMMIT:
- docs/fleet/CURRENT_RUNTIME_ACCEPTANCE.md
- tests/astra_wave29/test_runtime_acceptance_manifest.py
- docs/fleet/status/w29-current-runtime.md
- docs/fleet/outbox/w29-current-runtime.md

Runtime/shared build/other-owner files read-only; dirty work preserved. No git
writes, installs, nested agents, schedules, boot/canonical or aggregate runs.
Private runner/evidence: build/w29-current-runtime/verify.py and run-l6hre1gh/.

VERIFY:
`nice -n 10 python3 build/w29-current-runtime/verify.py`
Four selected portable link sets, one sequential nice10 Clang ASan/UBSan lane
per component, frozen sources, leak detection, all compile/run exit0:
- memory admission integration: flat PASS and arena PASS, 5 scenarios each;
  both setter forms reject same/changed pair, explicit catch retirement.
- bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset,
  stale object, arena cleanup).
- game audio binding: PASS, 196 checks.
- game_input_path_test: 2091 checks, 0 failures (all contracts).
68 current copied inputs unchanged. Only excluded decoder baseline differs:
platform/host/cine.h and platform/host/cine_ffmpeg.c. Baseline bytes copied from
reviewed real-ktf4mi97 and checked against its hashes; neither file compiled.
Manifest SHA256 e753b00dbcaa3c36548e9b0beef0135ca195477acf23e7a43feb231b1e43fe2a.
All selected C inputs match prior owner frozen acceptance; common header/source
intersections match too. Full manifest and exact limits in report.

`nice -n 10 python3 tests/astra_wave29/test_runtime_acceptance_manifest.py`
Ran 11 tests in 0.016s; OK.
`python3 tests/astra_wave29/test_runtime_acceptance_manifest.py --verify-root build/w29-current-runtime/run-l6hre1gh/frozen`
{"accepted_input_mismatches": [], "excluded_decoder_drift": []}
`python3 tests/astra_wave29/test_runtime_acceptance_manifest.py --check-current .`
{"accepted_input_mismatches": [], "excluded_decoder_drift": ["platform/host/cine.h", "platform/host/cine_ffmpeg.c"]}
`python3 tools/repo_guard.py tree`
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

STATUS: done for selected bounded regressions, not combined-session acceptance.
PROPOSALS: host cleanup must retire recovery scopes, join audio before arena
release, uninstall Bink callbacks and honor retryable cleanup, retain merged
COM targets through gfx uninstall/dispatch retirement. No runtime fix proposed.
NEXT: separately review wave29 composed audio/Bink/gfx and real-window input
fixtures; then test explicit resource cleanup after a guest memory escape.
Do not infer combined failure-path coverage or production metadata acceptance.
