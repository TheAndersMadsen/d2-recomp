# w31-apple-controls — done

No demonstrated owned-code defect; production controls C/header unchanged.
Added 115-check authored public-API fixture using real shared mapper and
observable sink, with touch cancellation, rejected-release retry, primary
ownership, merged sources, scaled half-open bounds and explicit resize coverage.
No applicable AGENTS.md found. Read fleet rules, wave31/30/29/28 rosters,
README, public APIs and existing controls tests. No git writes, installs,
nested agents, schedules, boot/canonical, CMake or other owners' source changes.

READY TO COMMIT (new files only):
- tests/astra_wave31/apple_controls_test.c
- docs/fleet/APPLE_CONTROLS.md
- docs/fleet/status/w31-apple-controls.md
- docs/fleet/outbox/w31-apple-controls.md
Private: build/w31-apple-controls/verify.py and run-6jhpaal4/.
Inherited untracked platform/apple/apple_controls.c and .h are dependencies,
not newly authored deliverables; manifest records their unchanged hashes.

VERIFY:
`python3 build/w31-apple-controls/verify.py`
Frozen run-6jhpaal4: GCC, Clang, Clang ASan/UBSan each exit0:
`apple_controls_test: 115 checks, 0 failures`
`apple controls: PASS (touch/letterbox, modifiers, belt/skills, text, source release, queue retry, stick)`
Private mapper negative control builds and exits1 as expected:
`apple_controls_test: 115 checks, 8 failures`
`live input drift: []`
One nice10 compiler at a time; no sanitizer diagnostics, leak detection enabled.
Exact commands/logs/manifests/results are retained; portable command in report.
`python3 tools/repo_guard.py tree` exits0:
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`

STATUS: done, Linux C contract evidence only. No SDL event-pump, USER32 guest,
Apple SDK/device, OS focus delivery, gameplay or aggregate result claimed.
PROPOSALS: w29-build-register may register the new focused test. No production
or CMake change proposed from this bounded verification.
NEXT: root reviews package; separate app owner verifies native resize/event
geometry ordering and device delivery when that environment is available.
