# w26-audio-wiring — DONE scoped binding, 2026-10-07

Read fleet rules/protocol, latest wave24/25/26 rosters, w25 audio check/report,
w15 session/audio ownership, active Bink outbox and live boot/session/runtime
sources. No applicable AGENTS.md found. Preserved inherited dirty work; only
owned module/header/test/report/status/outbox and private build path edited.
No git writes, installs, nested delegation, schedules, canonical/boot builds
or aggregate suites. Compilers used nice10, sequential lanes, frozen inputs,
unique output directories. Production wiring remains a world-owner proposal.

## READY TO COMMIT

- platform/host/game_audio_binding.c
- platform/host/game_audio_binding.h
- tests/astra_wave26/game_audio_binding_test.c
- docs/fleet/GAME_AUDIO_BINDING.md
- docs/fleet/status/w26-audio-wiring.md
- docs/fleet/outbox/w26-audio-wiring.md

Explicit init/register/attach/detach/close with SDL reference ownership, sorted
COM union and collision rejection. No implicit import replacement: approval
required, partial failure forbids retry and requires startup abort. No whole
registry reset. One output owner; session-owned hooks remain an alternative.

## VERIFY

Executed from repository root:

```sh
python3 build/w26-audio-wiring/verify.py
python3 build/w26-audio-wiring/negative.py
python3 tools/repo_guard.py tree
```

Final matrix snapshot `build/w26-audio-wiring/run-m88nam8_` has input SHA-256,
verbatim compile commands and logs. GCC, Clang, Clang ASan/UBSan/leaks each
exit 0 with no diagnostics, printing:

```text
game audio binding: PASS merge, explicit cached import precedence, SDL failure/retry, PCM, close/reopen, two arena cycles (196 checks)
drift: []
```

Negative snapshot `build/w26-audio-wiring/negative-8i16ahmo` uses the prior
functional-identical test snapshot `run-6ahvsw22` (only PE comment corrected
since). Actual output:

```text
implicit-registration exit 1 FAIL line 162: d2r_game_audio_register(b,D2R_GAME_AUDIO_REGISTRATION_UNDECIDED)==-1
sdl-zero exit 1 FAIL line 186: atomic_load(&bad_samples)==0
negative controls: PASS (2/2 rejected)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Final frozen/live hash comparison: `[]`; owned whitespace and published recipe
`bash -n`: PASS. Initial attempt failed GCC unused-variable check; fixed by
asserting actual loaded PE thunk count. No hidden failing lane.

For independent fresh-checkout reruns use the complete frozen-copy recipe in
GAME_AUDIO_BINDING.md; local private drivers are evidence, not dependencies.
The verify driver creates a fresh closure/output directory each invocation.

## Limits / NEXT

Authored name/ordinal import, COM and exact stereo SDL dummy submissions only.
No gfx composition execution, production import contracts, Bink, Apple SDK,
hardware, acoustic output, real game or race-detector claim. Runtime shutdown
cannot expose unmap errors; caller retains responsibility for arena cleanup.
The three-second callback deadline is load-sensitive. Shared peer sources were
not changed or accepted beyond the frozen focused closure.

NEXT: sole world owner adopts opt-in call sites after explicit precedence
agreement. Crucial: pass game+audio base into d2gfx_install, retain it until
both gfx/dispatch retirement, close output/adapter before arena destruction.
