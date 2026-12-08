# w42-media-teardown-check

STATUS: done — bounded source-only recipe for the existing w41 runtime/session
review test, re-proving the real partial media cleanup retry proof on the
CURRENT frozen source with its actual frozen verifier closure. No production
edits, no test rewrites, no boot/retranslation, no aggregate builds.

READY TO COMMIT:
- tests/astra_wave42/test_media_teardown_recipe.py
- docs/fleet/MEDIA_TEARDOWN_RECIPE.md
- docs/fleet/status/w42-media-teardown-check.md
- docs/fleet/outbox/w42-media-teardown-check.md

VERIFY (actually run, twice; unique frozen run dirs run-fne1mcn8, run-rng253rf):
`python3 -B tests/astra_wave42/test_media_teardown_recipe.py`
Both runs: exit 0, RESULT 0 group(s) failed; GCC 16.1.1 ASan/UBSan compile
(9.9 s), test exit 0 under leak detection, all four required PASS lines exactly
once each:
```
PASS adoption: missing hooks/allocation/foreign session/started/phase; handles and prior fence retained
PASS partial media mode 0: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation
PASS partial media mode 1: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation
PASS independent runtime/session review (authored host lifetimes only)
PASS partial media cleanup retry proof (binding close; FAILED/PENDING/READY; retry keeps fence/output-close once; wrong-thread isolation; final release)
```
Drift vs reviewed snapshot (both runs): 5 changed, 0 missing, 0 new deps —
dispatch.h + dispatch.c NEW since reviewed handoff (worker-dispatch owner);
winshim.h + winshim.c + video_driver.h already recorded by the reviewed
handoff.
`python3 -B tools/repo_guard.py tree`
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Evidence: build/w42-media-teardown-check/run-fne1mcn8/ and run-rng253rf/
(inputs.json, drift.json, deps.txt, gcc-command.json, compile.log, run.log,
result.json, gcc/sdl versions). Reviewed snapshot is embedded in the test and
byte-equal to the frozen
build/w41-session-independent-review/run-9wdwsxwi/review-inputs.json (checked).

Honest winshim note: current winshim.h/.c add the opt-in cooperative stop
binding (d2r_thread_group_begin_stop / d2r_thread_stop_binding); current
dispatch.c/h add d2r_dispatch_worker_binding. This recipe links the CURRENT
files, so the upgrades are link-compatible and do not regress the exercised
media-teardown behavior — but the new stop-binding API is not exercised here
and is NOT accepted by this PASS. Not a re-certification of the frozen w41
review; no gameplay/real-audio/Apple-device/macOS-iOS claim.

PROPOSALS: none required from others. If desired, w40-focused-registration may
register `python3 -B tests/astra_wave42/test_media_teardown_recipe.py` as a
bounded lane; it writes only under build/w42-media-teardown-check/.
NEXT: root owns integration; worker-dispatch / worker-stop-binding lanes
verify the new stop-binding surface independently.
