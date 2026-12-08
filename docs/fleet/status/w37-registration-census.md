# w37-registration-census status

STATUS: done — curated registration census updated after the completed
wave-31 media / wave-36 cine-frame Makefile lanes (build-rules owner
w36-build-frame-lanes). Tool curated table 12 → 16 entries; the existing
twelve stay REGISTERED and CI-covered (fallback commands withheld), four
new stable authored standalone regressions added with documented owner and
expected manual status (MANUAL_ONLY = reported gap, never faked to a pass,
never counted as coverage). No Makefile/CI edit; no git writes; read-only
audit semantics preserved (existing 20-check self-test still green).

## Files (complete, green)

- `tools/check_test_registration.py` (modified: +4 curated entries, wave-37
  section; no semantic changes)
- `tests/astra_wave37/test_registration_census.py` (new: 7 checks — live
  census pins + synthetic missing-target/wrong-link-set drift)
- `docs/fleet/TEST_REGISTRATION_W37.md` (new: census doc, pinned hashes)
- `docs/fleet/status/w37-registration-census.md` (this file)
- `outbox/w37-registration-census.md` (non-blocking FYIs)

## Last verified results (2026-10-07T20:37z + re-pin after the w38-frame-ci
ci.yml wiring; inputs frozen in
`build/w37-registration-census/audit-lawesR/inputs.sha256`)

```text
$ python3 tools/check_test_registration.py
... 12× REGISTERED ci=yes ... 4× MANUAL_ONLY ci=no (owner command + evidence kind each)
RESULT 16 candidate(s), 4 gap(s)      # exit 2 = the honest gate

$ python3 tests/astra_wave37/test_registration_census.py
Ran 7 tests in 0.309s — OK

$ python3 tests/test_test_registration.py
Ran 20 tests in 1.061s — OK
```

New-candidate commands re-run (one sequential nice-10 compiler):

- `python3 tests/astra_wave21/public_header_verify.py` → `overall: PASS`
  exit 0 (10 modules, C++ link PASS(run) g++/clang++, drift none)
- `nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py` →
  10/11; the real-tree case fails on three PEER-OWNED in-flight files
  (w37-cine-provider fixture, wave-34 binding fixture, the public checker's
  new cine reference) — exact errors in the census doc + outbox FYIs
- `python3 tests/astra_wave33/apple_geometry_order_test.py` → exit 0
  (108 checks, gcc+clang lanes)
- `tests/astra_wave35/thread_membership_test.c` → gcc lane over the owner's
  published link set (`build/w37-registration-census/tmreg-nWpLdH`): return/
  exit/cleanup/close all PASS; curated command stays the owner's
  runner-mediated frozen snapshot (`evidence: runner-mediated`)

Frame-lane pins (wave-36 lanes): `tests/astra_wave28/cine_frame_copy_test.c`
→ `test-cine-frame-copy{,-sanitize}`; `tests/astra_wave29/
cine_frame_session_test.c` → `test-cine-frame-session{,-sanitize}`. Mid-
flight w38-frame-ci wired both lanes into ci.yml's Synthetic C lanes step;
the census test caught the flip (pinned ci=no failed on ci=yes) and was
re-pinned deliberately to ci=yes — re-run to confirm, never quote stale.

READY TO COMMIT

Re-run to verify:
```sh
python3 tools/check_test_registration.py                 # 16 candidates, 4 gaps, exit 2
python3 tests/astra_wave37/test_registration_census.py   # 7 tests OK
python3 tests/test_test_registration.py                  # 20 tests OK
python3 tools/repo_guard.py tree                         # clean
```

Limits: textual audit over Makefile/host.mk/ci.yml only; curated census, not
a tree-wide completeness claim; shared dirty tree — any later classification
must re-run, not quote. No boot/behaviour/parity claim.
