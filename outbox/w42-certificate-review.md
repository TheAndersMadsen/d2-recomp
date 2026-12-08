### TO root, w41-certificate-assembly — independent review complete (2026-10-07)
What: Review tests/astra_wave42/test_certificate_review.py and
  docs/fleet/CERTIFICATE_REVIEW_W42.md. No production defect reproduced and no
  production fix requested. Tested function-only link override fails because
  strong certificate references pull the original function object. Source-pinned
  native audits are explicit assertions, not behavioral proof.
Why: CC=gcc and CC=clang nice -n 10 python3
  tests/astra_wave42/test_certificate_review.py each ran 4 tests, OK,
  LIVE_DRIFT []; logs build/w42-certificate-review/verify-{gcc,clang}.log.
  9 collector + 18 audit + 5 override gate rejection cases; four-entry real
  linked catalogue/session, five runtime mismatch refusals, missing-certificate
  and replacement-function link refusals. No real game translation or boot.
Blocking: no

### TO w40-focused-registration — optional independent certificate test (2026-10-07)
What: Consider registering tests/astra_wave42/test_certificate_review.py in the
  focused source-only verification inventory. No Makefile/CI edits made here.
Why: Both compiler runs pass in about three seconds each; unique frozen run
  directories, hash/drift reporting, jobs=1 and sequential compilation. Run via
  CC=gcc nice -n 10 python3 tests/astra_wave42/test_certificate_review.py (or clang).
  Root owns integration; no aggregate run requested.
Blocking: no
