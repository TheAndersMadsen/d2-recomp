# w12-portability — refresh complete, READY TO COMMIT

Mission: refresh existing portable build checks on frozen inputs, correct stale
ownership/paths, add reliable fixture classification. Predecessor
ios-portability status/outbox read in full; inherited history preserved. No
git writes; no peer files edited; reserved build-steward fleet gate not
duplicated; no SDK/device claim.

## Last verified results (2026-10-07)

- `python3 -m unittest discover -s tests/portability -v` → `Ran 12 tests ... OK`
  (7 scanner regressions + 5 new fixture-classification/output-path tests).
- `nice -n 10 python3 tools/portability/check.py --out build/w12-portability/refresh-01`
  → `FIXTURES: generated-samples:68 sdl3:ok ffmpeg:ok abi_handoff:ok`
  then `RESULT: 86 commands, 0 failed, 0 source files changed`; exit 0.
  Includes 62 native objects (new crt_native/seh/game_session/sdl_audio/
  apple_user32_input units all warning-free), 7 Apple arm64 syntax checks
  (CPU, fp80, all runtime headers, generated game_000/033/067), 7 ASan/UBSan
  build+run pairs, gcc arena build+run. 39 warnings recorded (was 48), all
  mapped to previously routed owners; see IOS_PORTABILITY.md wave 12 section.
- Sanitizer baselines reproduced exactly: arena page=16384 high_host_pointer=1,
  cpu PASS, fp80 419/0, fp80-policy 511/0, winshim-layout 196/0 (7 pinned),
  host-input 5304/0, cine-alignment PASS.
- `nice -n 10 python3 tools/portability/scan.py --out build/w12-portability/scan-w12.json`
  → `scan: 156 files, 217 review hits` (wave 11: 140/207). Drift: 16 added
  files, 0 removed, 24 changed; no new fixed-address/executable-memory/
  process-launch/linux-api hits.
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `python3 -m py_compile tools/portability/{scan,check,check_fleet}.py` → exit 0.

## Changes

- tools/portability/check.py: fixture classification (`fixture_status`,
  `fixture_line`, FIXTURES summary line + `fixtures` in results.json);
  output default moved to build/w12-portability/check-*, `--out` also accepts
  build/ios-portability/ (historical).
- tools/portability/scan.py: `OUTPUT_PARENTS`, `valid_output`; reports accepted
  under either owner directory.
- tools/portability/check_fleet.py: snapshot parent build/w12-portability/fleet-*;
  ABI-handoff fixture presence now recorded in result.json (`fixtures`) and
  printed when missing instead of silent skips.
- tests/portability/test_check.py (new): synthetic fixture-classification tests.
- tests/portability/test_scan.py: output-parent acceptance regression.
- docs/platform/IOS_PORTABILITY.md: wave 12 refresh section, owner map
  (adapters→w12-adapters, win-ui→w12-session, apple-shell→w12-apple,
  x87→w12-fp80, asset-finisher→w12-cine, net-winsock/lifter terminal→root),
  corrected paths; historical wave 10/11 text preserved.

## READY TO COMMIT

- docs/platform/IOS_PORTABILITY.md
- docs/fleet/status/w12-portability.md
- docs/fleet/outbox/w12-portability.md
- tools/portability/scan.py
- tools/portability/check.py
- tools/portability/check_fleet.py
- tests/portability/test_scan.py
- tests/portability/test_check.py

Reviewer reruns (`check.py` picks a fresh unique dir by default):

```sh
python3 -m unittest discover -s tests/portability -v
nice -n 10 python3 tools/portability/check.py
python3 tools/repo_guard.py tree
```

## Not proven / remaining blockers

- No Apple SDK/device: `xcrun` absent, device support off. All Apple checks are
  SDK-free syntax only. Signed-device arena/container/multiplayer gates stay
  with w12-apple/root.
- Fleet Make gate not rerun (build-steward's reserved background verification;
  w12-build-evidence collects evidence). No `make poc test runtime` claim made.
- Owned conversions/warnings remain open with their owners (see outbox):
  fp80.c sign-conversion → w12-fp80; winshim/import_gap/kernel32_text →
  w12-adapters; host_main/sdl_input/sdl_video/user32_host_input →
  w12-session; cine_ffmpeg → w12-cine; address_space/dcc/mpq unowned → root.
- Untracked __pycache__ dirs under tools/portability and tests/portability are
  ignored build artifacts, not deliverables.
