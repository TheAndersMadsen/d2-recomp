# boot-lead status — wave11 terminal handoff

Updated 2026-10-07. Base HEAD inspected: 80c922e. No git writes, installs,
external messages, new agents, watchers or canonical library rebuilds.
Predecessor outbox did not exist; predecessor status and inherited source were
read and preserved. Inherited present capture, registry/install/state and input
code are included in this bounded package, not discarded.

## Outcome

DONE: reproduce menu, deliver a scripted Single Player transition to the hero-class
creation screen. `verified-2/menu.png` shows the complete 800x600 main menu;
`verified-2/hero.png` shows Select Hero Class / Barbarian. Both are under ignored
`build/boot-lead-wave11/`. No gameplay, character save, network connection,
Apple device execution or determinism claim.

- `reproduce-1`: 192506025 imports, 876 presents; 12/12 script steps; complete,
  stable frozen source provenance; blocked rc=4 at the 45-second watchdog.
- `verified-1`: interrupted before report completion; excluded from evidence.
- `verified-2`: 193416457 imports, 881 presents; 12/12 steps, shots at presents
  300/366/566; complete frozen provenance; concurrent winshim.c drift detected.
  Result applies to frozen inputs, pending root integration acceptance. Watchdog
  remains blocked rc=4, not success. No new trap or unresolved import on this path.
- Canonical library SHA256 unchanged:
  aa714de278e07336fd9cda377a4e30d637788361352a9350d51a9f1f4490e89d
- Frozen probe SHA256:
  bdc391f2b9af3a78bcfb6d788b0badf43cdaae21b132cacc583952b9b1ec895b
- Complete source/library/image/frame hashes: verified-2/milestone-hashes.json.
  Final source hashes: verified-2/final-source-hashes.json. Runner changed after
  measured boot only for path-summary return-contract correction; raw report
  retained. Reclassification: 366 requests, 69 failed returns (not blockers),
  versus inherited misleading 144 count; paths-reclassified.json retains details.

## Changes and limits

Completed inherited capture/input/install plumbing, bounded parser to 4096 expanded
steps, rejected malformed coordinates/extra arguments/overlong lines; added
regressions. Automatic install-cache reuse verifies complete filenames, hashes and
pinned patch archive. Sandbox copied assets have hashes in report. Path summary
uses LSTATUS/HRESULT/Boolean/handle contracts, not stale LastError.

Default guest setup remains unchanged without opt-in install/state/input options.
Trace-all remains off. Present scripts order events; they do not eliminate timing
or rendering differences. Native D2Gfx capture remains best effort. Persistent
state is an overlay and does not reconcile deletions. No broad live-tree tests
were run during peer edits. Root must run final integration checks after peers
finish. Current inherited library may predate pending lifter improvements.

## Verification actually run

Commands from worktree root unless specified:

```
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 45 --install-data auto --input metadata/boot/single-player.txt --out build/boot-lead-wave11/verified-2
# build: ok; 0 warnings (0 in probe/lanes)
# [entry] entry 0x006854f2: blocked (rc=4)
# input: INPUT-STATS steps=12 executed=12
# frame: written width=800 height=600 presents=881 source=gdi-present
# live drift: runtime/src/winshim.c

nice -n 10 python3 -B build/boot-lead-wave11/tests-final/tests/claude_wave4/boot_runner_test.py
# Ran 15 tests in 25.172s
# OK

(cd build/boot-lead-wave11/tests-frozen && nice -n 10 python3 -B tests/glm_wave1/boot_probe_test.py)
# Ran 24 tests in 55.506s
# OK

nice -n 10 gcc -std=c11 -O1 -Wall -Wextra -Werror -I build/boot-lead-wave11/verified-2/inputs/d00_include -c build/boot-lead-wave11/verified-2/inputs/d01_host/boot_probe.c -o build/boot-lead-wave11/probe-gcc.o
nice -n 10 clang -std=c11 -O1 -Wall -Wextra -Werror -I build/boot-lead-wave11/verified-2/inputs/d00_include -c build/boot-lead-wave11/verified-2/inputs/d01_host/boot_probe.c -o build/boot-lead-wave11/probe-clang.o
# both rc=0, no diagnostics
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Test snapshots have manifest.json and live-drift.json. Peers changed cpu.h,
user32shim.{h,c}, winshim.c and related tests, USER32 host input, and pcodelift.py
since the frozen tests. Exact 10-file drift list is in each live-drift.json.
The owned final source/test files match tests-final. These are frozen dependency
results, not a declaration that pending peer integration is green.

NEXT: root accepts package with a fresh frozen tree; next boot task clicks a class,
enters a name and captures creation form before attempting save/world entry.
No newly identified runtime blocker; remaining class/name/save steps are unmeasured.

## READY TO COMMIT

Exact package (root alone stages/commits):

- platform/host/boot_probe.c
- tools/recomp/run_boot.py
- tests/claude_wave4/boot_runner_test.py
- metadata/boot/single-player.txt
- docs/reversing/BOOT_RUNNER.md
- docs/reversing/BOOT_PROGRESS.md
- docs/fleet/status/boot-lead.md
- docs/fleet/outbox/boot-lead.md

Re-run the exact frozen commands above for package evidence. After integration,
freeze a new root-owned snapshot and run its boot_runner_test.py and
boot_probe_test.py, plus the two C11 compiler checks. For a fresh actual boot
(boot-lead ownership still applies), use the verified-2 command with a new --out;
expect a bounded timeout plus inspectable menu/hero-class shots, not exit success.
Run `python3 tools/repo_guard.py tree` and root's required final integration checks.
