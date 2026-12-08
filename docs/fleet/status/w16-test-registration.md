# w16-test-registration — status

Updated: 2026-10-07T17:45Z

Current task: deliverable complete — read-only audit of new focused tests vs
existing build/CI registration; stdlib checker + synthetic tests + gaps doc +
precise outbox routing. No Makefile/CI edits (w15-build active), no aggregate
run, no git writes. One compiler (gcc, nice10) for the single C re-run.

## Last verified results

- `nice -n 10 python3 tests/test_test_registration.py` → `Ran 17 tests … OK`
  (synthetic fixture trees only; live tree never written, never scanned
  wholesale; running the checker twice is byte-identical and changes nothing
  in the fixture).
- `nice -n 10 python3 tools/check_test_registration.py` →
  `RESULT 6 candidate(s), 4 gap(s)`, exit 2 (gaps exist → not green).
  4 manual-only with exact owner-published commands; 2 candidates
  (memory_access_test.c, test_third_party.py) were REGISTERED by the build
  owner's live edits mid-audit — detected, not assumed.
- `--scan` (heuristic, labelled): 111 test-looking files, 29 with no textual
  reference in Makefile/host.mk/ci.yml at snapshot; includes fresh w16/wave17
  peer deliverables and one known runner-mediated case
  (audio_adapter_test.c via audio_run.py) that must not be called missing.
- All four manual-only commands re-run, all pass: save_header 16 OK,
  doc_links 27 OK, mapview 25 OK, drlg 9 OK;
  memory_access C command: `memory_access: PASS (214 nontrapping queries)`
  (gcc only; Clang evidence stays w15-memory's frozen publication).
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- Audit basis pinned by SHA256 (Makefile/host.mk/ci.yml + candidates) in
  docs/fleet/TEST_REGISTRATION_GAPS.md; frozen tool outputs copied to
  build/w16-test-registration/audit-{default,scan}.txt.

## READY TO COMMIT

- tools/check_test_registration.py
- tests/test_test_registration.py
- docs/fleet/TEST_REGISTRATION_GAPS.md
- docs/fleet/status/w16-test-registration.md
- docs/fleet/outbox/w16-test-registration.md

Ignored scratch (not for commit): build/w16-test-registration/**

Verify commands for the orchestrator:

```sh
nice -n 10 python3 tests/test_test_registration.py   # expect: OK (17 tests)
nice -n 10 python3 tools/check_test_registration.py  # expect: RESULT 6 candidate(s), 4 gap(s), exit 2
python3 tools/repo_guard.py tree                     # expect: clean
```

(If the build owner registers more suites between now and commit, the gap
count legitimately drops; the tool output is the truth, not this doc.)

## Honest limitations

- Textual audit over Makefile, platform/host/host.mk, .github/workflows/ci.yml
  only; runner-script-mediated and generated rules are invisible (documented
  in the tool docstring and the gaps doc).
- Makefile/CI were changing under the audit; the doc pins a snapshot hash and
  timestamp instead of claiming a stable tree.
- No gameplay, boot, Apple, determinism, or aggregate-green claim of any kind.
  No false "all tests are auto-inferred" claim: unregistered files get no
  invented commands, and MANUAL_ONLY commands come only from owner-published
  provenance.

## Next concrete step

w15-build/root registers the four remaining manual-only suites (exact
commands and lane options in my outbox); owners of scan-appendix hits confirm
intended lanes. No further action from this task.
