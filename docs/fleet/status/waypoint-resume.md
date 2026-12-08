# waypoint-resume — COMPLETE, partial milestone, 2026-10-11

**Grid opening NOT PROVEN. Two of two bounded boots complete; no more boots.**
No production changes or boot rebuild. Exact retained parity2 probe
`da0e816ec2ffae9153adeab83dd27d1191a1852b95e968d8bd2fdc69bcf29f43`,
PE `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.

Recovered exact client trigger: packet0x63 length21 → handler0x459db0 →
0x499760 → UI setter0x4515f0(slot0x14,open), flag0x79a898 → renderer0x499190.
No evidence yet justifies a handler fix. The prior hover-confirmed pad was
beyond the tent. A90-frame press reproduced hover but did not open the grid.
Run2's east clearance exposes the whole pad at~(635,350); subsequent predicted
(570,163) was wrong because south clearance did not move as expected, and
walked behind the tent. The candidate uses the measured pixel, UNEXECUTED.

Run1: 77/77 steps, watchdog rc4,90.087s; run2:92/92,rc4,90.062s.
Both four-file save bundles unchanged. Run1 arena discovery failed (no
observation claim). Run2 observer logs only changes: two records at0.101s
and30.243s; recorded flag/object/background values zero, allocation pointer
initializes. This does not establish uninterrupted sampling or exclude
transient state, and cannot distinguish absent packet from rejected open.

## READY TO COMMIT

- metadata/boot/single-player-waypoint-resume.txt
- metadata/boot/single-player-waypoint-resume-route.txt
- metadata/boot/single-player-waypoint-resume-candidate.txt
- docs/fleet/WAYPOINT_RESUME.md
- docs/fleet/status/waypoint-resume.md

Candidate is explicitly UNEXECUTED. First two scripts byte-equal executed
frozen inputs. Evidence, hashes, commands and scope limits in WAYPOINT_RESUME.
All private outputs: build/waypoint-resume/. No running process remains.

## VERIFY

`python3 build/waypoint-resume/verify.py`:

```text
run1: rc=4 steps=77/77 saves=unchanged frozen-input=equal observer-change-rows=0
run2: rc=4 steps=92/92 saves=unchanged frozen-input=equal observer-change-rows=2
binary identity: retained parity2 boot_probe exact; PE 0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178
candidate: UNEXECUTED; grid opening: NOT PROVEN
```

`nice -n 10 make -j1 poc test runtime > build/waypoint-resume/gates.log 2>&1`
→ exit0, ends `runtime winshim: PASS`, `PASS runtime/winshim`.

`nice -n 10 python3 tools/repo_guard.py tree`
→ `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

## NEXT / PROPOSALS

Next charter: measured-coordinate candidate, with a close-range hover shot.
If still no grid, instrument packet0x63 entry and the UI setter's actual
return/state. No production patch proposed without that distinction.
Keep act/quest/waypoint save acceptance per save_state_check; an Act I grid
alone does not establish act travel. No git writes by this lane.
