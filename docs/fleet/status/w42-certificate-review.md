# w42-certificate-review

STATUS: done — independent authored certificate assembly review; no production
bug reproduced. No gameplay, macOS/iOS release or launch authorization claim.

READY TO COMMIT (root only):
- tests/astra_wave42/test_certificate_review.py
- docs/fleet/CERTIFICATE_REVIEW_W42.md
- docs/fleet/status/w42-certificate-review.md
- outbox/w42-certificate-review.md

VERIFY:
```text
CC=gcc nice -n 10 python3 tests/astra_wave42/test_certificate_review.py
FROZEN_RUN .../build/w42-certificate-review/run-42tyh6lt
Ran 4 tests in 2.866s
OK
LIVE_DRIFT []

CC=clang nice -n 10 python3 tests/astra_wave42/test_certificate_review.py
FROZEN_RUN .../build/w42-certificate-review/run-kguise7z
Ran 4 tests in 2.847s
OK
LIVE_DRIFT []

python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Each run: 9 collector rejections, 18 native audit rejections, 5 override/lifter
gates, real four-entry linked session including audited thunk and alternate
entry, stop suppression, 5 linked mismatch refusals, missing-certificate link
refusal, and unreviewed function-only override link refusal. Exact evidence,
input hashes, limits and corrected initial harness issue are in
CERTIFICATE_REVIEW_W42.md. Full logs and frozen inputs are under the authorized
ignored build/w42-certificate-review/ tree. No production or inherited dirty
changes edited; dispatch.c/h remain read-only. Only focused checks, sequential
compilers at nice 10, jobs=1. No git writes, real game use or nested agents.

PROPOSALS: no production fix justified by reproduced evidence. Optional focused
registration request is in outbox/w42-certificate-review.md (explicitly owned
root-level outbox path).
NEXT: root integrates independent review; launch owner retains external native
boundary audit and lifecycle obligations before any separately authorized launch.
