# w50-apple-audio

STATUS: done; READY TO COMMIT (root owns commits).

Explicit borrowed-audio mode preserves legacy API and leaves checked adapter
retirement with the binding owner. Producer-fence READY and audio READY latch
separately; pending shutdown retains input/result and refuses destruction.
W48 composition/activation consumers and app_main are untouched.

VERIFY:
- `python3 tests/astra_wave50/apple_audio_recipe.py` — exit 0; all nine
  GCC/Clang/ASan+UBSan legacy/binding/coordination runs PASS; LIVE_DRIFT=[].
- `git diff --check -- platform/apple/apple_session.c platform/apple/apple_session.h platform/apple/checks/session_audio_test.c`
  — exit 0, no output.
- `python3 tools/repo_guard.py tree` — exit 0:
  `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Evidence: build/w50-apple-audio/verify-_rg52t0u (frozen source, hashes, exact
commands, empty compile logs, actual run outputs). Read-only owner drift=[].
Full report: docs/fleet/W50_APPLE_AUDIO.md.
No Mac/iOS device, hardware audio, gameplay, boot or aggregate claim.

READY TO COMMIT exact files:
- platform/apple/apple_session.c
- platform/apple/apple_session.h
- platform/apple/checks/session_audio_test.c
- tests/astra_wave50/apple_audio_recipe.py
- docs/fleet/W50_APPLE_AUDIO.md
- docs/fleet/status/w50-apple-audio.md
- docs/fleet/outbox/w50-apple-audio.md

PROPOSALS: optional focused recipe registration; no blocking external edit.
NEXT: review ownership contract, then future Apple activation/device validation.
