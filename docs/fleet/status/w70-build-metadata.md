# status — w70-build-metadata

Task: fleet maintenance — check_all.sh runner representatives + single-pass
for the accepted wave-62 lanes (`test-primary-host`,
`test-apple-resource-transfer`); correct the wave-37 registration-census
expectation (verified pre-existing `AssertionError: 15 != 13`, re-grounded
in the curated table via W40_REGISTERED, not blanket-weakened); minimal
broken-reference formatting fix in docs/fleet/outbox/glm2-dt1-v41.md:29.
Scope kept to lightweight text/probe validation; no compilers, no boots, no
CI/Makefile edits, no production C, no git writes.

Last verified results (2026-10-08):

- `bash -n tools/check_all.sh` -> OK; `python3 -m py_compile
  tests/astra_wave37/test_registration_census.py` -> OK
- `python3 tests/astra_wave37/test_registration_census.py` -> `Ran 9 tests
  ... OK` (was 8 tests / 1 failure: `AssertionError: 15 != 13`)
- `python3 tools/check_doc_links.py` -> `broken: 0 ... clean` (was exit 2,
  `glm2-dt1-v41.md:29: ([u32 len]) — undefined reference id`)
- `python3 tools/repo_guard.py tree` -> clean
- `bash tools/check_all.sh --list` before/after -> byte-identical
  (build/w70-build-metadata/runner-defaults-{before,after}.txt); default
  target list unchanged — the two lanes were already public auto-discovered;
  my change only stops their duplicate execution on the second CC pass
  (each self-matrixing recipe now runs once per default run, first CC pass)
  and attributes their rows to the roster owner of the wave-62 fixture
  source (probe: build/w70-build-metadata/attribution_probe.py; fixture
  paths currently resolve to `orchestrator/unassigned` because no roster in
  wave_files (<=42) claims tests/astra_wave62; previously the Makefile
  fallback attributed them to w42-build-integration)
- Known cross-file consequence (proposed, not mine):
  `tests/glm_wave66/registration_test.py` fails only its pre-adoption pin
  `assert target not in runner` (line 212, `AssertionError:
  test-primary-host`); all its other checks pass. Request sent to
  w66-focused-registration in my outbox.
- Regression suites around the touched files: tests/test_test_registration.py
  20 OK; tests/astra_wave25/test_ci_lane_contract.py 16 OK;
  tests/astra_wave35/test_ci_media_lanes.py 28 OK; tests/test_doc_links.py
  27 OK.

READY TO COMMIT
- tools/check_all.sh (single_pass set + two representatives + comments only)
- tests/astra_wave37/test_registration_census.py (W40_REGISTERED/W40_LANES,
  grounded REGISTERED count 12+1+2, new pin test, docstring note)
- docs/fleet/outbox/glm2-dt1-v41.md (line 29 backtick code span only)
- docs/fleet/W70_BUILD_METADATA.md
- docs/fleet/status/w70-build-metadata.md (this file)
- docs/fleet/outbox/w70-build-metadata.md

Verify commands for the orchestrator:
1. python3 tests/astra_wave37/test_registration_census.py
2. python3 tools/check_doc_links.py
3. python3 tools/repo_guard.py tree
4. bash tools/check_all.sh --list
5. python3 build/w70-build-metadata/attribution_probe.py
6. (post w66-gate owner update) nice -n 10 python3 -B
   tests/glm_wave66/registration_test.py

Known not-green (not my files): tests/glm_wave66/registration_test.py line
212 pin — update owned by w66-focused-registration (see my outbox).
