# w31-audio-async — complete fixture, integration remains gated

READY TO COMMIT:
- tests/astra_wave31/audio_async_lifecycle_test.c
- docs/fleet/AUDIO_ASYNC_LIFECYCLE.md
- docs/fleet/status/w31-audio-async.md
- docs/fleet/outbox/w31-audio-async.md

Verify from repository root:
`nice -n 10 python3 build/w31-audio-async/verify.py`
`python3 tools/repo_guard.py tree`

Frozen evidence: `build/w31-audio-async/run-i7t_0nvr/` (38 project inputs).
GCC 16.1.1 and Clang 22.1.8 ASan+UBSan, both compile exit 0 and positive exit 0:
```
audio async: stop PASS held callback, guest join, close once, arena last
audio async: natural PASS held callback, guest join, close once, arena last
audio async lifecycle: PASS SDL dummy / real COM PCM / session teardown
```
Both skip-close controls exit 1 at `atomic_load(&p->active) == 0` (line 125).
Source drift: []; repo_guard clean (0 violations).

Real SDL dummy callbacks, actual COM PCM/mixer and session lifecycle, barrier-held
render at close entry, exactly-once close and callback fence before arena release.
No physical audio or in-SDL scheduling-position claim. App still needs runtime
startup and open-audio integration; ordinal/COM gates remain unchanged.
No production edits, boot/canonical/aggregate builds, installs, git writes or agents.
Portable independent reproduction and precise limits are in AUDIO_ASYNC_LIFECYCLE.md.
