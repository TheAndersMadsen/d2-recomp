# build-steward — wave 11

Updated: 2026-10-07T16:58Z

Current task: DONE — isolated runner finished (wave-11 roster ownership,
hash-drift reporting, wave-11 output root), Make/CI wiring completed
(keep-going group targets, SDL audio targets, synthetic CI lane), both known
global blockers coordinated to their wave-11 owners and verified fixed, one
bounded final gcc+clang core+affected-sanitizer snapshot fully green.

## Last verified results

Final snapshot (both compilers, 23/23 PASS, exit 0, no skips):

    ./tools/check_all.sh --target poc --target test --target runtime --target host \
      --target runtime-sanitize --target test-kernel32-sync-sanitize \
      --target test-kernel32-files-sanitize --target test-audio-adapters \
      --target test-audio-adapters-sanitize --target test-audio-adapters-sdl \
      --target test-audio-adapters-sdl-sanitize

Run: build/build-steward-wave11/20261007T164205Z-k6dmm5mg/ (logs, summary.tsv,
results.json, source-sha256.json, fixture-sha256.json, drift.json).

- gcc: poc 0.18s, test 81.43s (0 skips), runtime 11.25s (22 modules),
  host 1.17s, runtime-sanitize 14.75s, sync/files-sanitize 6.9/7.1s,
  audio lanes 0.9/3.6/1.4/4.2s — all PASS
- clang: same 11 targets all PASS (test 83.87s, 0 skips)
- python repo-guard: PASS
- audio evidence: `audio adapters: PASS (12916 checks, 0 failures)` (+12946
  with SDL), `WAV proof: PASS (4800 stereo frames; every PCM sample exact)`
  in every configuration; gcc -O1 mixer maybe-uninitialized is gone.
- Fixtures: 3/3 present, 0 hash drift. Sources vs preceding 16:38Z run:
  29 changed / 11 added, all accounted for (my build-tool edits + concurrent
  owner work); exact lists in drift.json.

Runner-logic verification (before the snapshot):

- ./tools/check_all.sh --list — correct target discovery incl. the two new SDL
  targets; external opt-ins listed, not counted as passes.
- ./tools/check_all.sh --cc gcc --target test-net --no-sanitize —
  PASS + repo-guard PASS; wave-11 run dir; DRIFT lines printed
  (build/build-steward-wave11/20261007T163837Z-ta56bkna/).
- Ownership spot-check (script logic vs docs/FLEET_WAVE11.md): mixer.c /
  sdl_audio.c→media-maintenance; the two IOCP test files→adapter-tests (EXCEPT
  carve-out honored); Makefile/host.mk/ci.yml/check_all.sh→build-steward;
  winshim.c→adapters; dispatch.c→boot-lead; cpu.c→lifter; unassigned files
  labeled orchestrator/unassigned.
- Keep-going groups, private source copy build/build-steward-wave11/makecheck:
  `make test-kernel32-sync` ran BOTH members (sync OK 12215 shim calls; race
  PASS) — aggregate exit 0 with adapter-tests' fix; `make -n` expansions of
  all/host/cine/test/audio-sdl verified.

## Coordinated fixes (owner-attributed)

- adapter-tests: stale sync/files table expectations — fixed and verified
  (their frozen-snapshot gcc/clang + ASan/UBSan evidence; my makecheck + final
  snapshot confirm in-tree).
- media-maintenance: gcc O1 mixer.c:504 maybe-uninitialized — fixed
  (zero-init s[2]/t[2]); their -O0/-O1/-O2/-Os matrix + my four audio rows
  confirm.
- Winshim IOCP regression (wave 10): adapters' fix still holds — `runtime`
  builds and runs winshim_test on both compilers, PASS.

## READY TO COMMIT

Files (complete and green as verified above):

- Makefile
- platform/host/host.mk
- .github/workflows/ci.yml
- tools/check_all.sh
- docs/BUILD.md
- docs/fleet/FLEET_STATUS.md
- docs/fleet/status/build-steward.md
- docs/fleet/outbox/build-steward.md

Commands for the orchestrator to re-run (isolated, both compilers):

    ./tools/check_all.sh --target poc --target test --target runtime --target host \
      --target runtime-sanitize --target test-kernel32-sync-sanitize \
      --target test-kernel32-files-sanitize --target test-audio-adapters \
      --target test-audio-adapters-sanitize --target test-audio-adapters-sdl \
      --target test-audio-adapters-sdl-sanitize
    # expect: RESULT 23 passed, 0 failed/incomplete; exit 0
    ./tools/check_all.sh --list   # discovery self-check
    python3 tools/repo_guard.py tree

Commit order note: land together with (or after) adapter-tests'
tests/claude_wave4/kernel32_sync_test.c + tests/glm_wave1/files_adapter_test.c
and media-maintenance's runtime/src/mixer.c + platform/host/sdl_audio.c
packages; without them `test`/`runtime` fail on the old expectations and the
audio-sdl targets cannot build their backend.

## Honest limitations

- The snapshot copies uncommitted sources at run start; concurrent owner edits
  during the ~5-minute run are possible and pinned only by source-sha256.json.
- Bounded scope per brief: no cine/Apple-CMake/winsock/xcheck/net/portability
  lanes and no boot probe in the final snapshot (boot-lead owns the boot);
  wave-10 runs under build/build-steward/ remain the evidence for those lanes.
- CI changes are syntax/discovery-verified only; no GitHub Actions execution
  was observed from this machine.
- makecheck/ and the 16:38Z test run are my ignored scratch; only the final
  snapshot and its hashes should be cited as evidence.

## Next concrete step

For the next steward round: run one full default suite (adds cine, Apple
portable CMake via --cmake, winsock/xcheck/net/portability) after the current
owner churn settles, and refresh this dashboard; boot-lead's probe-1
reconciliation stays with root.
