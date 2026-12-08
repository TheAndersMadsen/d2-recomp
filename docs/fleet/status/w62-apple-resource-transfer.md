# w62-apple-resource-transfer

STATUS: done — READY TO COMMIT (root alone commits).

Implemented checked move of unique Apple resource arena and attached-image
ownership with original-owner provenance, unchanged rejection, source clearing,
and copied-owner destruction rejection. No consumer or app integration.

Exact completed file list:
- platform/apple/apple_resources.c
- platform/apple/apple_resources.h
- tests/astra_wave62/resource_transfer_test.c
- tests/astra_wave62/resource_transfer_recipe.py
- docs/fleet/W62_APPLE_RESOURCE_TRANSFER.md
- docs/fleet/status/w62-apple-resource-transfer.md
- docs/fleet/outbox/w62-apple-resource-transfer.md

Root verification commands:
```sh
nice -n 10 timeout 480 python3 tests/astra_wave62/resource_transfer_recipe.py
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

Last verified: both exit 0. GCC 16.1.1 / Clang 22.1.8, ordinary and ASan+UBSan
builds, legacy and new authored fixture. Every run prints:
`resource transfer: PASS (rejections unchanged; unique move; source reuse; retained retry; attached image freed once)`.

Evidence: `build/w62-apple-resource-transfer/verify-cezv146h/`, 13 frozen inputs,
`INPUTS_SHA256=18cd2cecc5a40320a0969f6e297ed44b9e91672cd2b6162ae75c944fd56080c5`,
`LIVE_DRIFT=[]`. Repository guard: 0 violations. Initial four-way run also passed;
final run adds stale-copy checks after successful transfer and arena release.

API handoff only via outbox/report. Consumers must rebuild for appended struct
field. Quiescence is a caller prerequisite; original-owner identity is trusted C
bookkeeping, not anti-forgery. Terminal gate is tested by injected predicate, not
actual host rollback. No native gameplay, Apple activation, broad build, boot,
shared archive, git write, schedule, or agent creation claimed/performed.
