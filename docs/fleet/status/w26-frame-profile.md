# w26-frame-profile

STATUS: DONE — bounded immutable report frequency analysis and read-only tool.
No CPU-time bottleneck or gameplay performance established.

READY TO COMMIT (root stages; no git writes made):
- tools/recomp/profile_boot_report.py
- tests/astra_wave26/test_profile_boot_report.py
- docs/fleet/FRAME_PROFILE.md
- docs/fleet/status/w26-frame-profile.md
- docs/fleet/outbox/w26-frame-profile.md

Verified commands:

```sh
python3 -B -m unittest discover -s tests/astra_wave26 -p test_profile_boot_report.py -v
# Ran 8 tests in 0.001s; OK
python3 -B tools/recomp/profile_boot_report.py build/w22-world-unit/gfx/run-8y84fweh/frozen/build/create-world/report.json
# rc0; count_sum=148658466, import_calls=148658466, unaccounted_calls=0,
# counts_match_total=true; tail.records=64; tail.contiguous=true; warnings=[]
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- tools/recomp/profile_boot_report.py tests/astra_wave26/test_profile_boot_report.py docs/fleet/FRAME_PROFILE.md docs/fleet/status/w26-frame-profile.md docs/fleet/outbox/w26-frame-profile.md
# rc0, no output
```

Accepted report hash matched original evidence.json:
0daf9240e6fa672c4d477ce4f37452f59b0b268ed3d1505e81ba325c75c348d6.
Copied inputs/tool/source hashes/output under private
build/w26-frame-profile/run-z6vdm282/. Accepted input unchanged after analysis.
GetTickCount/Sleep/PeekMessageA are 92.85704253130125% of import count;
terminal ring includes32 GetTickCount returns at004d9fa5 with equal ticks.
Return sites are tail-only; no timed stacks, Sleep arguments or hot whole-run
caller distribution. Presents1372 and timeout65 are not an FPS measurement.

PROPOSAL: boot owner may relax only boot_slot.calls atomic ordering after audit
and authored concurrency checks; no changes here. Benefit unmeasured.
NEXT: owner-directed isolated overhead measurement before any optimization.
No compiler, boots, runtime/canonical edits, installs, nested delegation,
schedules or aggregate suites. Other dirty work preserved.
