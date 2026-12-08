# status — w75-preflight-build-registration

2026-10-08T13:05Z

Current task: register the two accepted wave-71 lanes as focused Make
targets and classify them in the fleet runner — `test-excel-preflight`
(tests/astra_wave71/recipe.py, landed cfaded1, W72 hash-bound review) and
`test-apple-primary-library-build`
(tests/astra_wave71/apple_library_build_test.py, landed 93c51dc) — plus a
new stdlib text/probe gate tests/glm_wave75/registration_test.py. Full
details in `docs/fleet/W75_ACCEPTED_CHECK_REGISTRATION.md`.

Last verified results (all commands run 2026-10-08, exact output in the W75
doc):

- `bash tools/check_all.sh --list` before/after (HEAD bytes vs changed;
  build/w75-registration/list-{before,after}.txt): defaults gain exactly
  `test-excel-preflight`; the external opt-ins line gains
  `test-apple-primary-library-build` (explicit opt-in: Linux GNU wraps,
  CMake >= 3.24, system SDL3/zlib/bzip2, heaviest matrix — zero default
  executions).
- `nice -n 10 python3 -B tests/glm_wave75/registration_test.py` ->
  accepted-byte seals (live == `git show cfaded1/93c51dc` == sealed sha256
  for all three lane files), invoke/failure/dry-run probes exact,
  census REGISTERED to own lanes with ci_covered=false, ordinary `make -n
  test` clean, `RUNNER_PARITY ['test-apple-primary-library-build',
  'test-excel-preflight']: single_pass + representatives(fixture source);
  ['test-excel-preflight'] in --list defaults;
  ['test-apple-primary-library-build'] external explicit opt-in; scheduled
  exactly once per run`, `LIVE_DRIFT=[]`, `PASS focused registration`
  (run `build/w75-registration/verify-7law19ne/`; first run verify-4edhk889
  caught a real exactly-once modeling bug — external lanes schedule zero
  times per default run — fixed and rerun green).
- Prior gates stay green after the shared-file edits:
  `tests/astra_wave61/registration_test.py` PASS (LIVE_DRIFT=[]),
  `tests/glm_wave66/registration_test.py` PASS (RUNNER_PARITY unchanged),
  `tests/test_test_registration.py` 20 OK,
  `tests/astra_wave37/test_registration_census.py` 9 OK,
  `tests/astra_wave25/test_ci_lane_contract.py` 16 OK,
  `tests/astra_wave35/test_ci_media_lanes.py` 28 OK,
  `tests/test_doc_links.py` 27 OK.
- `python3 tools/repo_guard.py tree` clean (0 violations);
  `python3 tools/check_doc_links.py` clean (0 broken).
- Neither accepted recipe was executed (no compilers/CMake/boot; accepted
  matrices not repeated); `--execute` exists in the gate, off by default,
  unexercised.

READY TO COMMIT — files (complete and green):

- `Makefile` (wave-75 block only; pure addition)
- `tools/check_all.sh` (external + single_pass + two representatives +
  comments)
- `tests/glm_wave75/registration_test.py`
- `docs/fleet/W75_ACCEPTED_CHECK_REGISTRATION.md`
- `docs/fleet/status/w75-preflight-build-registration.md`
- `docs/fleet/outbox/w75-preflight-build-registration.md`

Verify commands for the orchestrator:

```sh
bash -n tools/check_all.sh
python3 -m py_compile tests/glm_wave75/registration_test.py
bash tools/check_all.sh --list
nice -n 10 python3 -B tests/glm_wave75/registration_test.py
nice -n 10 python3 -B tests/astra_wave61/registration_test.py
nice -n 10 python3 -B tests/glm_wave66/registration_test.py
python3 -B tests/test_test_registration.py
python3 -B tests/astra_wave37/test_registration_census.py
python3 -B tests/astra_wave25/test_ci_lane_contract.py
python3 -B tests/astra_wave35/test_ci_media_lanes.py
python3 tools/check_doc_links.py
python3 tools/repo_guard.py tree
```

Notes: commit together with (or after) the Makefile + check_all.sh changes —
the gate asserts the new runner classification and fails against a runner
without it by design. Optional heavy follow-up for a Linux host with the
published dependencies (replays the accepted matrices through the new
lanes; not run by this task):

```sh
nice -n 10 python3 -B tests/glm_wave75/registration_test.py --execute
```

