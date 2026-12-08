# w50-aggregate — status

Last updated: 2026-10-08 ~10:05 CEST

## Current task

Sole new W50 aggregate lane. DONE — bounded frozen-tree aggregate executed
and reported in `docs/fleet/W50_AGGREGATE.md`.

## Frozen closure

- HEAD `e8efe4616f5ef7f64f4f063b7c79f688257ef1bf` + 6 explicitly listed
  uncommitted candidate inputs (4 wave docs, kernel32_rsrc_adapters.c/.h),
  snapshot under `build/w50-aggregate/frozen-src`, 1884-file sha256 manifest
  taken BEFORE any run; frozen sources verified byte-identical after runs.
- Concurrent drift (apple_session trio, public_header_test.py, mid-run
  Makefile `257b5488…`→`6442f745…`, boot_probe.c, run_boot.py) recorded and
  NOT adopted. Evidence: `build/w50-aggregate/manifests/`.

## Last verified results (all commands nice -n 10, timeout 300 s, total 133 s/600 s)

- PASSED: repo_guard tree (0 violations); make poc; make test (135 unittest
  cases + boot-tools, rc=0); make runtime (31/31 module rows + 22 extra rows
  PASS, 0 FAIL, rc=0); test-excel-compile; public_header_test.py (overall
  PASS, drift none); test-audio-cleanup-retry (LIVE_DRIFT=[]);
  test-audio-runtime-integration (LIVE_DRIFT=[]); audio_registration_test.py
  (10/10 OK).
- FAILED (1): tests/glm_wave46/excel_registration_test.py 6/7 — test_2 trips
  on Makefile line 1111 comment "w46-excel_register" (committed-gate comment
  collision at HEAD, diagnosed read-only; one-line comment reword proposed to
  w50-media-register via outbox).
- SKIPPED (explicit): d2pal real-PL2 and dt1 real-v4.1 rows inside make
  runtime (private assets absent from frozen closure by design); private-asset
  opt-ins (tbl_portable --real, d2s-bundle real cases, cine real, excel 5-arg
  mode) not run; no boots, no relift, no archive build.

## Storage

`build/w50-aggregate/` = 53 MB (cap 1 GiB). Logs + manifests kept; nothing
pruned.

## READY TO COMMIT

- docs/fleet/W50_AGGREGATE.md (new, owned)
- docs/fleet/status/w50-aggregate.md (this file)
- docs/fleet/outbox/w50-aggregate.md (new, owned)

Verify commands for the orchestrator (from a fresh `git archive` of HEAD plus
the 6 candidate inputs — see W50_AGGREGATE.md §1 for the exact closure):

    python3 tools/repo_guard.py tree
    make CC=gcc BUILD_DIR=<private>/out/poc poc
    make CC=gcc BUILD_DIR=<private>/out/test test
    make -j3 CC=gcc BUILD_DIR=<private>/out/runtime runtime
    make CC=gcc BUILD_DIR=<private>/out/excel test-excel-compile
    python3 tests/glm_wave47/public_header_test.py
    make CC=gcc test-audio-cleanup-retry
    make CC=gcc test-audio-runtime-integration
    python3 tests/glm_wave47/audio_registration_test.py
    python3 tests/glm_wave46/excel_registration_test.py   # expected FAIL 1/7 until Makefile line 1111 is reworded

Not committable (gitignored evidence, retained on disk):
`build/w50-aggregate/{logs,manifests,frozen-src,out}`.
