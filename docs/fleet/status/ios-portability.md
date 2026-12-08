# ios-portability — wave 10 (2026-10-07)

State: audit/tooling task list exhausted and re-audited as owners landed changes. Own deliverables are ready. Overall iPhone readiness remains PARTIAL: signed-device validation unavailable, renderer/native-stack/fp80 integration requests open, and the full fleet Make gate fails owner test contracts. No git writes; no production file edited by ios-portability.

## Last verified results

- `python3 -m unittest discover -s tests/portability -v` → `Ran 7 tests ... OK`.
- `nice -n 10 python3 tools/portability/check.py --samples 0 --out build/ios-portability/audit-03` → `RESULT: 75 commands, 0 failed, 0 source files changed`; exit 0. Includes 54 native C objects, Apple ABI/CPU/fp80/header checks, seven ASan/UBSan tests, gcc arena test. Conversion warnings remain recorded and routed; this is not warning-free or SDK/device certification.
- `nice -n 10 python3 tools/portability/check.py --stage apple --out build/ios-portability/apple-final` → `RESULT: 8 commands, 0 failed, 0 source files changed`; exit 0. Includes generated game_000.c, game_033.c, game_067.c. Original native sample builds passed in audit-01/02.
- `python3 tools/portability/scan.py --out build/ios-portability/scan-final.json` → `scan: 140 files, 207 review hits` (heuristics, not 207 bugs).
- `nice -n 10 python3 tools/portability/check_fleet.py` → latest snapshot `build/ios-portability/fleet-obp4i6oz`, `make -j3 poc test runtime: exit 2`. Existing generated ABI handoff copied; no missing-handoff skips. winshim IOCP test now PASS. New kernel32_sync_test expected-27 contract mismatch segfaults; files_adapter_test reports 269 checks, 1 failure. Exact evidence make.log:271-297. Adapters/build-steward notified.
- `python3 tools/repo_guard.py tree` → `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`. New authored portability files additionally checked against guard content/path rules.
- `python3 -m py_compile tools/portability/scan.py tools/portability/check.py tools/portability/check_fleet.py` → exit 0.
- `nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -Iruntime/include -Iplatform/host -c tests/portability/cine_alignment_test.c -o build/ios-portability/cine-alignment-test-gcc.o` → exit 0. Arena C test also built/runs under gcc and clang -Wall -Wextra -Werror via checker. Apple-only static assertions compile under target clang, not host gcc.

Important results:
- Actual host pages 16384; arena high_host_pointer=1. Unaligned/cross-page access, neighboring guest permissions, top guest byte and fp80 storage PASS under ASan/UBSan.
- CPU PASS; fp80 419 checks/0 failed; fp80 policy 511/0; winshim layout 196/0 (7 pinned deviations); host input 5304/0.
- Cine unaligned byte-source regression initially failed UBSan. Asset-finisher changed loads to memcpy; independent audit-02/03 sanitizer runs PASS. Outbox request marked DONE.
- New Apple arena diagnostic independently linked and run: `Arena check: reserve=4 GiB page=16384 commit=ok release=ok errno=0`. Extended VA default-OFF option and Local Network purpose keys verified in owner source; device behavior still unverified.
- T3 device_list: `Device support is off.` xcrun absent. No Apple SDK/signing/device claim.

## READY TO COMMIT

Exact completed file list (no build artifacts or __pycache__):

- docs/platform/IOS_PORTABILITY.md
- docs/fleet/status/ios-portability.md
- docs/fleet/outbox/ios-portability.md
- tools/portability/scan.py
- tools/portability/check.py
- tools/portability/check_fleet.py
- tools/portability/freestanding/math.h
- tools/portability/freestanding/stdio.h
- tools/portability/freestanding/stdlib.h
- tools/portability/freestanding/string.h
- tools/portability/freestanding/time.h
- tests/portability/test_scan.py
- tests/portability/arena_test.c
- tests/portability/apple_abi.c
- tests/portability/cine_alignment_test.c

Reviewer reruns (default output directories are unique):

```sh
python3 -m unittest discover -s tests/portability -v
nice -n 10 python3 tools/portability/check.py
python3 tools/repo_guard.py tree
```

The checker has tested green stages but deliberately exits nonzero if sources
change mid-run or a future diagnostic test fails. `check_fleet.py` is also
complete; its known exit 2 reports failures in other owners' tests. Do not use
this READY list to claim the full fleet gate passes. Build-steward independently
verified the synthetic test target and owns Make integration.

NEXT: adapters fixes sync-table test expectations/bounds; rerun isolated Make
gate. win-ui/adapters establish main-thread rendering and native stack budgets;
lifter integrates full-exponent fp80; apple-shell performs signed-device
reservation/container/lifecycle and multiplayer tests when Apple tools are enabled.
