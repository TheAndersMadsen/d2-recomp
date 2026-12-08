# w71-apple-library-build

Task complete: actual Apple CMake owner updated with default-off authored host
library graph; existing dependencies reused, no app linkage or game gate change.

READY TO COMMIT (root only):
- platform/apple/CMakeLists.txt
- tests/astra_wave71/apple_library_build_test.py
- docs/fleet/W71_APPLE_LIBRARY_BUILD.md
- docs/fleet/status/w71-apple-library-build.md
- docs/fleet/outbox/w71-apple-library-build.md

Verification (serial nice10, private frozen sources, no live drift):
```sh
nice -n 10 timeout 850 python3 tests/astra_wave71/apple_library_build_test.py
nice -n 10 timeout 30 python3 build/w71-apple-library-build/audit.py
nice -n 10 timeout 30 python3 tools/repo_guard.py tree
```

GCC/Clang library builds and transitive W66 consumer links passed; 14 authored
scenarios each; default-off core build passed; missing resources/MPQ refused.
Unique source ownership and libraries-only standalone graph verified. All builds
warning-free; D2R_APPLE_GAME default/full launch gate identical to c16a41c.
FROZEN_INPUT_HASHES=OK; LIVE_DRIFT=[]; repo_guard clean (0 violations).
Evidence: build/w71-apple-library-build/verify-yshz3lws/ and verify/audit/guard logs.
Apple SDK/device builds unavailable on Linux; no native Apple claim. No aggregate
builds, production C edits, existing recipe changes, git writes or activation.
See W71_APPLE_LIBRARY_BUILD.md for exact commands, output and limitations.
