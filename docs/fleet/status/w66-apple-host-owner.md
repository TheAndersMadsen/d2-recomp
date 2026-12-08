# w66-apple-host-owner

Task complete: opt-in checked Apple resource move into accepted primary host.
READY TO COMMIT (orchestrator only):

- platform/apple/apple_primary_host.c
- platform/apple/apple_primary_host.h
- tests/astra_wave66/apple_primary_host_test.c
- tests/astra_wave66/recipe.py
- docs/fleet/W66_APPLE_HOST_OWNER.md
- docs/fleet/status/w66-apple-host-owner.md
- docs/fleet/outbox/w66-apple-host-owner.md

Verify from repository root:

```sh
nice -n 10 timeout 850 python3 tests/astra_wave66/recipe.py
nice -n 10 timeout 30 python3 build/w66-apple-host-owner/verify-k9bbn1k1/audit.py
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

Passed 14 integration scenarios in GCC, Clang and both ASan+UBSan lanes;
real checked move/prepare/start/stop/poll/abort/destroy, actual join and
exactly-once arena/image release. Raw and acquired-host branches retain cleanup
across repeated refusals. All frozen/live/generated/output hashes checked;
LIVE_DRIFT=[]; repo_guard clean. Exact hashes and real output in
W66_APPLE_HOST_OWNER.md. Private evidence: build/w66-apple-host-owner/verify-k9bbn1k1/.
No dependencies, app_main or CMake changes; no forbidden orchestration/builds.
No API blocker. Next: independent review, no app activation claim.
