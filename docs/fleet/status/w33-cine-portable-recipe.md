# Status — w33-cine-portable-recipe

## Current task

Documented reproducible standalone recipe (no ignored `verify.py`) for the
completed cine lanes: frame copy (w28), frame session (w29), exact Bink rate
metadata (w31) and independent rate review (w32), plus a small recipe
regression test. DONE.

## Delivered

- `docs/fleet/CINE_PORTABLE_RECIPE.md` — four standalone lanes with explicit
  source/include/link closures, FFmpeg-as-optional-dependency handling
  (pkg-config probe; DEPENDENCY_MISSING when absent, never a silent skip),
  frozen-runner alternative for lanes 1/2, exclusions (no decoder bridge —
  actively owned by w32-cine-rate-integration; no aggregate/canonical/boot;
  no installs).
- `tests/astra_wave33/test_cine_recipe.py` — static doc↔runner-spec↔tree
  consistency regression (11 tests, no compiler needed); opt-in live lane
  via `D2R_CINE_RECIPE_LIVE=1` compiles+runs the two published runner
  fixtures (one nice-10 compiler at a time, unique dirs). No new C test.

## Last verified results (2026-10-07)

- `python3 tools/run_fleet_fixture.py --fixture cine-frame-copy
  --fixture cine-frame-session --cc gcc --cc clang
  --out build/w33-cine-portable-recipe` → run dir
  `build/w33-cine-portable-recipe/20261007T195237Z-4nyxg80o`:
  `RESULT 4 passed, 0 expected-fail, 0 failed, 0 not run (dependency/source)`.
- Portable lanes (unique mktemp dirs, gcc 16.1.1 + clang 22.1.8, plain):
  copy PASS (208 checks), session PASS (243 checks), rate PASS with
  `real clock: SKIP (no private sample supplied)`, review PASS
  (5 boundary clocks). FFmpeg probe: FFMPEG-READY.
- `python3 tests/astra_wave33/test_cine_recipe.py` →
  `Ran 11 tests ... OK (skipped=1)` (live lane opt-in);
  `D2R_CINE_RECIPE_LIVE=1 python3 tests/astra_wave33/test_cine_recipe.py` →
  `Ran 11 tests ... OK`.
- `python3 tools/repo_guard.py tree` → `clean — no Blizzard binaries/assets
  tracked (0 violations)`.
- `python3 tools/check_doc_links.py` → `clean — no broken repository links
  (0 broken)`.
- `python3 tools/check_test_registration.py` → `12 candidate(s), 0 gap(s)`.

## READY TO COMMIT

Files (complete and green):
- `docs/fleet/CINE_PORTABLE_RECIPE.md`
- `tests/astra_wave33/test_cine_recipe.py`

Orchestrator verify commands (from repo root):

```sh
python3 tests/astra_wave33/test_cine_recipe.py
nice -n 10 python3 tools/run_fleet_fixture.py --fixture cine-frame-copy --fixture cine-frame-session --cc gcc --out build/w33-cine-portable-recipe
python3 tools/repo_guard.py tree
python3 tools/check_doc_links.py
```

All four exit 0. Lane 3/4 need `pkg-config libavformat libavcodec libswscale
libswresample libavutil` on the verify machine (present here); without them
those two lanes are DEPENDENCY_MISSING by design, lanes 1/2 and the regression
test still pass.

## Not done / deferred

- No sanitizer lane re-run in this pass (published sanitizer flags are
  documented; w28/w29/w31 docs hold the sanitizer evidence).
- Test-registration curated table does not list the new Python test (no gap
  reported); adding it is a one-line proposal for the registration owner.
