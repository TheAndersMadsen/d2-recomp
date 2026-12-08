# w26-input-path — diagnostic complete, production gap open

Owned test/report/status/outbox only. Read fleet guidance and wave24/25/26;
no applicable AGENTS.md found in repository/ancestors. Preserved other work.
No git writes, installs, delegation, scheduling, canonical or boot builds.
One nice10 compiler at a time using frozen inputs and unique private outputs.

FILES:
- tests/astra_wave26/game_input_path_test.c
- docs/fleet/GAME_INPUT_PATH.md
- docs/fleet/status/w26-input-path.md
- docs/fleet/outbox/w26-input-path.md
- private build/w26-input-path/ (not for commit)

Actual verification (full compile/reproduction recipe in GAME_INPUT_PATH.md):
`build/w26-input-path/run-73z3qt1f/test-gcc --core`
`build/w26-input-path/run-73z3qt1f/test-clang --core`
`ASAN_OPTIONS=detect_leaks=1 build/w26-input-path/run-73z3qt1f/test-san --core`
Each: `game_input_path_test: 1840 checks, 0 failures (core)`, exit0.
Same three commands without --core:
`game_input_path_test: 1858 checks, 4 failures (all contracts)`, exit1.
Each reports two failed !peek assertions and two outside_clicks==1 failures.
No sanitizer diagnostics. 51-file frozen manifest checked: no live input drift.
`python3 tools/repo_guard.py tree`:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Findings: scaled top/left letterbox edge admits a guest click through signed
truncation. Real executable input startup not connected as described in report;
world-play is a separate scripted backend, not physical SDL proof. Delivered
outside up and focus release tested; no real window/capture/gameplay claim.

STATUS: partial product acceptance; authored diagnostic and actionable handoff
complete. Fix requires non-owned platform/host/sdl_input.c and startup ownership.
READY TO COMMIT: none under the fleet's green-only rule; default regression is
intentionally failing against current production. Root may review the four
listed text/source deliverables as a diagnostic, but must not label them green
or register the default fixture as passing. Re-run both core and full-contract
commands after an authorized production edge fix; full reproduction is portable
from tracked files and existing SDL3, no private game assets required.
NEXT: input owner corrects original-window bounds test, then runs all contracts;
startup/world owner separately integrates and validates real-window input.
