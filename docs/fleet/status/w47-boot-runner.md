# w47-boot-runner

STATUS: done. READY TO COMMIT.

Exact complete file list:
- tools/recomp/run_boot.py
- tests/astra_wave47/boot_dependencies_test.py
- docs/fleet/W47_BOOT_RUNNER.md
- docs/fleet/status/w47-boot-runner.md
- docs/fleet/outbox/w47-boot-runner.md

Verify: `nice -n 10 python3 -B tests/astra_wave47/boot_dependencies_test.py`
Result: 2 tests OK in 39.241s; GCC/Clang each default 32-unit and duplicate-extra
34-unit links; zero warnings and unfrozen dependencies; no source drift.
Four missing-input subcases and eight negative omitted-object links passed.
Evidence: build/w47-boot-runner/dependencies-p_td7wgk/; verification.log in lane root.
Scoped git diff --check passed. No guest execution or archive writes.
No proposals blocking integration. Boot owner retains independent frozen runner.
