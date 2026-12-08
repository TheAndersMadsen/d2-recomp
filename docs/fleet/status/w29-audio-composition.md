# w29-audio-composition

STATUS: DONE for bounded authored composition; production activation remains gated.

READY TO COMMIT:
- tests/astra_wave29/audio_composition_test.c
- docs/fleet/AUDIO_COMPOSITION.md
- docs/fleet/status/w29-audio-composition.md
- docs/fleet/outbox/w29-audio-composition.md

Verification from repository root:

```
nice -n 10 python3 build/w29-audio-composition/verify.py
compile exit 0
audio composition: PASS real dispatch, cached import retention, Bink lifecycle, gfx union/collision/uninstall, PCM and output-before-arena (374 checks)
wrong-base exit 1 FAIL line 171: found && found->fn==audio[i].fn
Source drift: []
python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Final frozen closure: build/w29-audio-composition/run-o32xfy9p; 62 inputs,
Clang 22.1.8 ASan/UBSan. One compiler at a time, nice10, 15-second executable
timeouts. The report includes a portable recipe independent of the private
runner. Initial run-rrqckoso compiled but failed our mistaken reference-count
expectation; live buffers retain the parent device. Corrected test only.

Real PE thunks/dispatch/COM, cine binding and gfx installation share one arena.
Unrelated cached imports remain callable through replacement and teardown.
Audio table retained through gfx install/uninstall. Concrete audio/gfx target
collisions rejected. Wrong-base negative detects loss of COM targets. Explicit
synchronous output observes valid PCM and mapped arena during close, before
adapter and arena destruction. Not an asynchronous join/device test.

No production import catalogue installed in the authored fixture. No ordinal
acceptance, actual media, boot, canonical/aggregate, Apple, decoder edits,
installs, git writes, nested agents or schedules. Other dirty work preserved.
The active cine.h/FFmpeg metadata interface is excluded; existing cine_binding
and audio_stub interfaces are frozen and hashed. No runtime files changed.

NEXT: Root/build owner review fixture registration; boot owner retain the
same merged table and close-order invariant if later audio activation is
separately authorized and the production ABI gate resolved.
