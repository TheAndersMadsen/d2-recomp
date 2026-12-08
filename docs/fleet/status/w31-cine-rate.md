# w31-cine-rate

STATUS: done. Exact raw Bink header rational published only with installed
demuxer clock/duration agreement. Count/mode/query failure behavior preserved.
Native metadata result grows: rebuild consumers. No playback activation or
vendor audio synchronization claim.

## READY TO COMMIT

- platform/host/cine.h
- platform/host/cine_ffmpeg.c
- tests/astra_wave31/cine_rate_test.c
- docs/fleet/CINE_RATE.md
- docs/fleet/status/w31-cine-rate.md
- docs/fleet/outbox/w31-cine-rate.md

Verify (repository root):

```sh
nice -n 10 python3 build/w31-cine-rate/verify.py
nice -n 10 python3 build/w31-cine-rate/evidence_check.py
nice -n 10 python3 tools/repo_guard.py tree
```

Actual frozen run: build/w31-cine-rate/verify-gvo1zijv.
GCC/Clang compile clean at -Wall -Wextra -Werror; each structural, lifecycle,
rate lane PASS. Each general decoder suite: `cine_test: 6743 checks, 0 failures`.
Additional frozen Clang ASan+UBSan synthetic lane PASS, no diagnostics.
Exact commands and logs retained in that directory. Source drift: [].

Only ONE real traversal (GCC):
`real clock: rate=12/1 video=184 audio=353 duration=15.333333000 last_pts=15.250000000 EOF=true errors=0 PASS`.
Clang and sanitizer explicitly skipped private input. All PTS/duration checked;
no presentation or audio-device playback. Local DLL anchors: PASS [33,19,4,32].
Repo guard: clean, zero violations. Portable recipe in CINE_RATE.md.

Read fleet rules/README/latest wave29/30 rosters, metadata/frame ABI and terminal
w28 metadata status. No applicable AGENTS.md found. Only assigned files and
build/w31-cine-rate written; inherited decoder edits retained, baseline copied
privately. No git writes, installs, nested agents, schedules, canonical or boot
work. One nice-10 compiler at a time, unique frozen outputs. Full aggregate not
run; w29-build-register owns it, w30-gameplay-next owns boot/canonical, and
w28-identity-repair owns Apple CMake.

NEXT: root review and optional focused build registration; future frame backend
may consume the explicit rate bit but must retain remaining integration gates.
