# w47-audio-registration — status

Lane: w47-audio-registration (flash, implementation). Sole Makefile owner,
succeeding terminal w46-excel_register. FLEET_WAVE47 brief.

## Current task

Register the two committed de8b899 audio regression tests as focused
Make lanes with a reproducible recipe/sanitizer, preserving the inherited
38-line Excel block and all other inherited edits.

State: COMPLETE — all deliverables green. READY TO COMMIT.

## Deliverables (exact files)

- `Makefile` — additive registration block (78 insertions, 0 deletions vs
  HEAD; inherited Excel block byte-exact). Four new .PHONY lanes:
  `test-audio-cleanup-retry(-sanitize)`,
  `test-audio-runtime-integration(-sanitize)`, each naming its committed
  test file + recipe as prerequisites and running exactly one committed
  test through the recipe.
- `tests/glm_wave47/audio_recipe.py` — new portable recipe: AST-reads the
  wave41 portable SOURCES (W46_AUDIO_REVIEW provenance), freezes inputs into
  unique `build/w47-audio-registration/run-<ns>/` trees, honest
  DEPENDENCY_MISSING for SDL3, nice-10 sequential compiles (C11 -O1 -g
  -Wall -Wextra -Werror), 180s compile / 25s run bounds, LIVE_DRIFT report,
  ASan/UBSan twin with leak detection.
- `tests/glm_wave47/audio_registration_test.py` — new registration gate
  (10 tests: structure, provenance, asset-free honesty, sanitizer twin,
  Excel-block preservation + additive-only diff, focused gcc/clang/san
  make runs, failure propagation, registration census).
- `docs/fleet/W47_AUDIO_REGISTRATION.md` — lane report.
- `docs/fleet/status/w47-audio-registration.md`, `docs/fleet/outbox/w47-audio-registration.md`.

No test fixture modified; both registered tests are the exact de8b899 bytes.

## Last verified results (2026-10-08)

- 5/5 recipe lanes rc=0, LIVE_DRIFT=[], gcc + clang + clang ASan/UBSan:
  cleanup-retry 15 PASS lines, runtime-integration 6 PASS lines
  (byte-identical to W46_AUDIO_REVIEW frozen evidence).
- `make test-audio-runtime-integration` wiring check rc=0.
- `python3 tests/glm_wave47/audio_registration_test.py` → `Ran 10 tests … OK`.
- `python3 tools/check_test_registration.py --candidate <both tests>` →
  both REGISTERED, `RESULT 2 candidate(s), 0 gap(s)`.
- `python3 tools/repo_guard.py tree` → clean (0 violations).
- `git diff --check Makefile tests/glm_wave47/...` → clean.
- `make -n` parse checks: test, runtime, test-excel-compile, 4 new lanes → ok.
- `git diff --numstat Makefile` → 78 insertions, 0 deletions.

## Verify commands for the orchestrator

```sh
python3 tests/glm_wave47/audio_registration_test.py
nice -n 10 make test-audio-cleanup-retry
nice -n 10 make test-audio-runtime-integration-sanitize
python3 tools/check_test_registration.py --candidate tests/astra_wave45/audio_cleanup_retry_test.c --candidate tests/astra_wave45/runtime_integration_test.c
python3 tools/repo_guard.py tree
git diff --check Makefile
```

Private evidence: build/w47-audio-registration/ (ignored).
