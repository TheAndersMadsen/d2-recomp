# status — w73-registration-parity

2026-10-08T10:29Z

Current task: re-pin `tests/glm_wave66/registration_test.py` to the W70
runner convention (serving `docs/fleet/outbox/w70-build-metadata.md`);
details in `docs/fleet/W73_REGISTRATION_PARITY.md`.

Last verified results (all commands run 2026-10-08, exact output in the W73
doc):

- `nice -n 10 python3 -B tests/glm_wave66/registration_test.py` ->
  `RUNNER_PARITY ['test-apple-resource-transfer', 'test-primary-host']:
  single_pass + representatives(fixture source), not external/covered, in
  --list defaults, scheduled exactly once per default run` ... `LIVE_DRIFT=[]`
  `PASS focused registration` (run `verify-up1r_wou`; previously failed
  `AssertionError: test-primary-host` at the old line-212 pin)
- `tests/test_test_registration.py` 20 OK; `tests/astra_wave37/
  test_registration_census.py` 9 OK; `tests/astra_wave61/
  registration_test.py` PASS (LIVE_DRIFT=[]); `tests/astra_wave25/
  test_ci_lane_contract.py` 16 OK; `tests/astra_wave35/
  test_ci_media_lanes.py` 28 OK
- `tools/check_doc_links.py` clean (0 broken); `tools/repo_guard.py tree`
  clean (0 violations)

READY TO COMMIT — files (complete and green):

- `tests/glm_wave66/registration_test.py`
- `docs/fleet/W73_REGISTRATION_PARITY.md`
- `docs/fleet/status/w73-registration-parity.md`
- `docs/fleet/outbox/w73-registration-parity.md`

Verify commands for the orchestrator:

```sh
python3 -m py_compile tests/glm_wave66/registration_test.py
nice -n 10 python3 -B tests/glm_wave66/registration_test.py
python3 tools/check_doc_links.py
python3 tools/repo_guard.py tree
```

Notes: depends on the uncommitted W70 metadata change in
`tools/check_all.sh` being committed (the gate asserts the new convention;
it fails against the pre-W70 runner by design). No requests to others;
nothing blocking.
