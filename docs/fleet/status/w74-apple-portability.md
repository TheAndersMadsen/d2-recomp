# w74-apple-portability

Task: independent source/configuration review of 93c51dc optional Apple host libraries.
State: DONE — no confirmed blocker; Apple SDK compilation/linkage unavailable locally.

Last verified: 11 closure targets, 47 production C files, unique owners; game114b coexistence unchanged; 51 production source/build files match commit; Apple socket conditional and local Clang language probes passed; LIVE_DRIFT=[]; repo_guard clean.

READY TO COMMIT:
- docs/fleet/W74_APPLE_LIBRARY_PORTABILITY.md
- tests/astra_wave74/apple_portability_test.py
- docs/fleet/status/w74-apple-portability.md
- docs/fleet/outbox/w74-apple-portability.md

Verify from repository root:
```sh
nice -n 10 timeout 150 python3 tests/astra_wave74/apple_portability_test.py --socket-header build/w74-apple-portability/xnu-8792.61.2-socket.h
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```
The socket header is retained public Apple OSS source, not an SDK. Omit the optional argument when unavailable; that omits only the header conditional probe. Full evidence: build/w74-apple-portability/review-5tycov93/. Read the report for exact output and limitations. No production edits, git writes, nested agents, binary inspection, game build/launch or aggregate rerun.
