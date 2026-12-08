# w21-aggregate — wave-21 build owner

Updated: 2026-10-07T18:39Z

Current: the one fresh frozen aggregate is COMPLETE and published. Run
`build/w21-aggregate/aggregate/20261007T182637Z-jw8ri_8q/` — **93 PASS / 2
INCOMPLETE** (95 lanes, exit 1). No duplicate aggregate existed when I checked
(only a peer's bounded `build/w18-build/xcheck-recheck` re-run, 18:05Z freeze,
which finished before my freeze). Both wave-18 blockers are resolved in this
snapshot: test-recomp ×2 (root's `_flag_facts` `for v in op["out"] or ()`
fix, verified present at line 2462 of the frozen copy) and test-xcheck ×2
(DC6 flip expectations) now PASS on gcc and clang. The 2 INCOMPLETE rows are
`test-save-header` ×2 — structural, not a regression: 3 of 16 cases skip
because the authored `FleetHero.d2s` fixture is game bytes and is never copied
into frozen snapshots (repo policy); 13/16 ran, `OK (skipped=3)`, exit 0.

Served the two unserved registration requests with focused proof BEFORE the
freeze, then 8/8 frozen PASS rows: `test-async-preflight{,-sanitize}`
(w19-async-preflight: exact link set winshim.c + address_space.c, `-pthread`,
320 checks 0 failures ×4 runs) and `test-seh-activation{,-sanitize}`
(w20-seh-activation: links only seh_activation.c, `seh activation: PASS` ×4
runs; bookkeeping only, no control transfer). Registration audit stays
`0 gap(s)`. check_all.sh ownership parsing now reads the wave-19/20/21/22
rosters so attribution matches the active fleet.

## Last verified results

- `tail -1 build/w21-aggregate/aggregate/console.log` →
  `RESULT 93 passed, 2 failed/incomplete; .../20261007T182637Z-jw8ri_8q/summary.tsv`
- Non-PASS rows are exactly: gcc/clang `test-save-header` INCOMPLETE
  (skipped=3, missing game-bytes fixture by policy).
- `python3 -c "import json;d=json.load(open('build/w21-aggregate/aggregate/20261007T182637Z-jw8ri_8q/results.json'));rs=d['results'];print(sum(r['status']=='PASS' for r in rs),'/',len(rs),'PASS')"`
  → 93 / 95
- Snapshot stability: freeze 18:26:37Z; frozen `source/Makefile` and
  `source/tools/check_all.sh` contain this wave's registrations (grep counts
  6 and 3); frozen `source/tools/recomp/pcodelift.py:2462` carries root's
  fix; all verdicts bind to `source-sha256.json`.
- Live drift after the freeze (recorded, NOT claimed green): 16 files already
  differ from the frozen manifest — `runtime/src/winshim.c`,
  `runtime/include/d2r/winshim.h`, `runtime/include/d2r/seh_activation.h`,
  `runtime/src/audio_stub_adapters.c`,
  `runtime/include/d2r/audio_stub_adapters.h`,
  `runtime/include/d2r/video_driver.h`, `platform/apple/apple_session.h`,
  `tools/recomp/build_game.py`, `tools/recomp/test_build_game.py`, plus fleet
  bookkeeping — and 119 files were added (wave-23/24 rosters/outboxes). The
  live tree is NOT aggregate-green; the newest winshim/audio-stub/
  seh_activation/build_game edits are for the NEXT aggregate.
- Drift vs the wave-18 17:53Z baseline: sources 871 unchanged / 25 changed /
  94 added / 0 removed; fixtures 3/3 unchanged.
- `nice -n 10 python3 tools/check_test_registration.py` →
  `RESULT 6 candidate(s), 0 gap(s)`.
- `PATH="$PWD/build/apple-shell/tools-venv/bin:$PATH"` used for the run;
  apple-core PASS ×2 (gcc 1.72s, clang 1.52s); repo-guard clean.

## READY TO COMMIT

My delta only (inherited prior-wave edits in the same files belong to root
integration and are preserved unchanged; `test-save-header` and friends were
already registered by w18-build — I did not duplicate them):

- `Makefile` — wave-20/21 standalone block after `test-mapview`:
  `test-async-preflight{,-sanitize}` and `test-seh-activation{,-sanitize}`
  with the owners' exact link sets, C11 `-O1 -Werror`, sanitizer twins.
- `tools/check_all.sh` — `representatives` entries for the two new lanes;
  `roster_entries`/`wave_files` extended to parse the wave-19/20/21/22
  rosters (newest wave wins). Note: this file also carries a predecessor's
  final attribution pass (wave-15 roster parsing plus representatives for
  test-memory-access and the four manual-only suites) that landed while this
  task started; it is build-owner content, verified by this aggregate.
- `docs/BUILD.md` — wave-20/21 registrations paragraph + roster-parse note.
- `docs/fleet/FLEET_STATUS.md` — rewritten as the wave-21 dashboard; wave-18,
  wave-15 and wave-11 content preserved as history.
- `docs/fleet/status/w21-aggregate.md`, `docs/fleet/outbox/w21-aggregate.md`
  — this file and the served requests (protocol-owned).

Verify commands:

- `tail -1 build/w21-aggregate/aggregate/console.log` → RESULT 93 passed, 2
  failed/incomplete
- `awk -F'\t' 'NR>1{print $3}' build/w21-aggregate/aggregate/20261007T182637Z-jw8ri_8q/summary.tsv | sort | uniq -c`
  → 93 PASS, 2 INCOMPLETE
- `nice -n 10 make test-async-preflight test-seh-activation CC=gcc BUILD_DIR=build/w21-aggregate/verify`
  → `320 checks, 0 failures` + `seh activation: PASS`
- `nice -n 10 python3 tools/check_test_registration.py` → 0 gap(s)
- `./tools/check_all.sh --list | grep -E "async-preflight|seh-activation"` →
  4 lanes
- `python3 tools/repo_guard.py tree` → clean, 0 violations

Not claimed: gameplay, boot, canonical builds, Apple devices, determinism,
Host/Join, full real-save compatibility, guest SEH resume, or any live-tree
greenness after 18:26:37Z. No probe was run. No `.github` edits (CI wiring
proposed to w22-ci-lanes in my outbox). No git writes, installs, delegation,
schedules, canonical/boot builds, or game-byte handling.
