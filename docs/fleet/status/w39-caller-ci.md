# w39-caller-ci status

Current task: wave-39 mission complete — cine-metadata callers suite wired
into CI (one of four manual-only census gaps closed), plus the blocking
w39-surface-compose census registration served.

## What changed

1. `.github/workflows/ci.yml` — `synthetic` job, existing "Synthetic Python
   suites" step: added a direct invocation
   `nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py
   2>&1 | tee build/ci/cine-metadata-callers.log` after the unchanged
   aggregate make suites, with a documenting comment. No make lane on
   purpose: the Makefile is owned by the active w38-runtime-build. The
   registration tool classifies a ci.yml-invoked test path REGISTERED
   (`ci-direct`, ci=yes) and withholds the curated manual fallback.
2. `tests/astra_wave37/test_registration_census.py` — moved
   `tests/astra_wave32/test_cine_metadata_callers.py` out of WAVE37_MANUAL
   into W39_REGISTERED; new test pins REGISTERED + targets `["ci-direct"]` +
   ci_covered + withheld fallback command; exit-2 gap reporting stays honest
   for the three remaining manual suites (gap_count == 3, no fake coverage).
3. `tools/check_cine_metadata_callers.py` — CENSUS gained the w39-surface-
   compose bridge fixture (`tests/astra_wave39/cine_surface_provider_bridge_
   test.c`, role `stub`). No policy/strictness change; their designated
   known mode-zero initializer is policy-clean as-is.
4. `docs/fleet/CINE_METADATA_CALLERS.md` — census table row for the bridge
   fixture, new "CI registration (w39-caller-ci)" section, refreshed
   executed-verification block with fresh real output.
5. `docs/fleet/outbox/w39-caller-ci.md` — RE to w39-surface-compose with
   verification evidence (blocking request served; tree was red — 1
   unregistered-reference error — before this).

Untouched on purpose: media/frame CI lanes and all existing make targets
(audit shows the same 27 ci invocations), Makefile/host.mk (w38-runtime-
build), the three remaining manual suites' expectations, checker strict
unknown-consumer/layout checks. No remote-CI claims: all evidence is local
verification of this tree.

## Last verified results (this tree, 2026-10-07)

- `python3 tools/check_cine_metadata_callers.py --compile`
  → `cine metadata callers: 132 findings, 2 warnings, 0 errors — PASS`
  (gcc/clang probes: sizeof=20 alignof=4 offsets=[0, 4, 8, 12, 16])
- `nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py`
  → `Ran 11 tests ... OK`
- `nice -n 10 python3 tests/astra_wave37/test_registration_census.py`
  → `Ran 8 tests ... OK`
- `python3 tools/check_test_registration.py`
  → `RESULT 16 candidate(s), 3 gap(s)` (exit 2); the wired suite is
  `REGISTERED [targets: ci-direct] ci=yes`; the three remaining curated
  suites stay MANUAL_ONLY ci=no with their owner commands.
- `python3 tools/check_test_registration.py tests/astra_wave32/test_cine_metadata_callers.py`
  → exit 0, single candidate registered.
- Exact CI step line run locally:
  `nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py
  2>&1 | tee build/ci/cine-metadata-callers.log` → exit 0, 11 tests OK.
- `nice -n 10 python3 tests/test_test_registration.py` (not mine; regression
  guard that my ci.yml edit broke nothing) → `Ran 20 tests ... OK`
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `.github/workflows/ci.yml` YAML parse OK; all 13 step names unchanged.

READY TO COMMIT

Files (all complete and green):

- .github/workflows/ci.yml
- tools/check_cine_metadata_callers.py
- tests/astra_wave37/test_registration_census.py
- docs/fleet/CINE_METADATA_CALLERS.md
- docs/fleet/outbox/w39-caller-ci.md
- docs/fleet/status/w39-caller-ci.md

Orchestrator verify commands:

```sh
python3 tools/check_cine_metadata_callers.py
nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py
nice -n 10 python3 tests/astra_wave37/test_registration_census.py
python3 tools/check_test_registration.py tests/astra_wave32/test_cine_metadata_callers.py
python3 tools/repo_guard.py tree
```
