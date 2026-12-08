# w16-diagnostics — boot report summarizer

Updated 2026-10-07. Read FLEET.md, fleet/README, FLEET_WAVE16, full
predecessor status/outbox w12-boot (terminal bounded handoff, LNG blocker).
Inherited dirty changes preserved (57 modified tracked files are peers';
I edited none of them). No git writes, agents, installs, schedules,
watchers, external messages, actual game, or run_boot/boot_probe edits.

## Task

Concise read-only boot report summarizer exposing status, initial-save
presence, last blocker, input-step completion, source drift and screenshot
paths, without loading/publishing game bytes. Synthetic fixtures for the
timeout vs guest-exit distinction; never mark exit0 worldsuccess. Existing
frozen w12 reports tested strictly read-only.

## State: complete — READY TO COMMIT

Delivered, all verified:

- `tools/summarize_boot_report.py` — stdlib-only, read-only; summarizes
  `report.json` run directories produced by `tools/recomp/run_boot.py`.
  Reports run status/rc exactly as classified, an explicit meaning per
  status (guest-exit rc=0 is NOT world success; watchdog timeout is an
  idle-loop stop), boot-path progress stage, input-step completion
  (INPUT/INPUT-STATS), initial `.d2s` presence+size only (never parsed),
  blocker by decreasing authority (probe BLOCKER → FAIL → guest EXIT +
  last paths-log `err=` lines + bounded adapter stderr notes), screenshot
  paths+sizes only, drift = frozen-input integrity (re-hashed provenance)
  plus live worktree vs frozen manifest.json (auto-discovered upward,
  `--manifest`/`--no-manifest`/`--no-drift` overrides). `--json` mode.
- `tests/test_summarize_boot_report.py` — 36 tests: synthetic fixtures
  (unique per-run temp dirs) for timeout vs guest-exit distinction,
  returned/rc0-never-success, input completion incl. interrupted-no-STATS,
  save/shot presence with byte-publication guards, blocker extraction and
  caps, frozen-integrity tampering, manifest change/missing/discovery,
  read-only invariance (fixture tree hashed; whole `build/w12-boot`
  metadata-snapshotted before/after a real tool run), and the real frozen
  w12 reports (create-world 39/34 steps + FleetHero.d2s 335 B + LNG
  stderr note; class-form blocked rc=4 watchdog 29/29; candidate exposes
  the LoadLibraryExA D2.LNG err=126 line; measured-input drift subset of
  live drift cross-checked against build/w12-boot/evidence.json).
- `docs/fleet/BOOT_REPORT_SUMMARY.md` — guarantees, usage, field glossary,
  status-semantics table, worked w12 example, limitations.

Key honesty properties (asserted by tests): `world_success` is always
false; no status, rc, or exit code is ever promoted to success; saves and
screenshots never publish bytes; the summarizer writes nothing.

## VERIFY (commands actually run, real output)

```sh
$ nice -n 10 python3 -B tests/test_summarize_boot_report.py
Ran 36 tests in 0.650s
OK

$ python3 -m py_compile tools/summarize_boot_report.py tests/test_summarize_boot_report.py
# (no output; clean)

$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

$ nice -n 10 python3 -B tools/summarize_boot_report.py build/w12-boot/candidate/build/create-world
report:   build/w12-boot/candidate/build/create-world/report.json
status:   guest-exit
world:    world_success=False (none recorded in report)
build:    ok=True warnings=0
run entry: status=guest-exit rc=0 timed_out=False (timeout 65s)
  meaning:  guest called exit() with code 0; exit code 0 is NOT world success (the measured wave12 LNG failure exits 0)
  progress: stage frame_loop (#30) message loop (Peek/GetMessage, 40 ms tick) …
  input:    34/39 steps (INCOMPLETE); last: click 690 555 presents=626
  saves:    1 initial save(s): sandbox/entry/Diablo II/Save/FleetHero.d2s (335 B)
  blocker:  guest exit: process-exit in=KERNEL32!ExitProcess args=00000000
            err line: 134154655 LoadLibraryExA args=006d6eec,00000000,00000002 s0="D2.LNG" -> eax=00000000 err=126
            err line: 134155500 GetModuleHandleA args=006f3e18 s0="mscoree.dll" -> eax=00000000 err=126
            stderr: [d2r-user32] MessageBox (Diablo 2.EXE): Unable to start LNG manager.
  shots:    5 file(s): entry.frame.ppm, entry.shots/00-menu.ppm, …
  stats:    import_calls 134155502, shim_calls 134155500, unresolved 0
drift:    frozen inputs 0 drifted / 55 checked
drift:    live vs build/w12-boot/manifest.json: 37 changed, 0 missing / 181 checked
```

Also verified on the other frozen reports: class-form → blocked rc=4
watchdog, 29/29 steps complete, no initial save; frozen create-world →
same LNG story, frozen inputs 55/55 intact. Scratch outputs (if any) under
ignored `build/w16-diagnostics/` only. `git status` shows my three
tracked-tree files as new (`??`); the 57 pre-existing modified files are
inherited peer dirt I did not touch. No C code was added, so the GCC/Clang
-Werror gate does not apply; no `make poc/test/runtime` gate duplicated
(no shared build path touched).

## Limitations (no fake success)

- Summarizes only what the report already records; derives nothing new.
- Save presence only (no header/checksum parsing — save-db ownership).
- Drift is sha256-based (that bytes changed, not why).
- World entry is not derivable from current reports; the tool will not
  infer it from an exit code even when a future run exits 0.

## READY TO COMMIT

- tools/summarize_boot_report.py
- tests/test_summarize_boot_report.py
- docs/fleet/BOOT_REPORT_SUMMARY.md
- docs/fleet/status/w16-diagnostics.md
- docs/fleet/outbox/w16-diagnostics.md

Re-run: the test command, py_compile and repo_guard above, plus one
summarizer invocation on any frozen w12 report. All are read-only.

NEXT: point the summarizer at w16-world's next boot reports; if a future
report schema records world entry explicitly, extend `world_success`
mapping then (schema-driven, never exit-code-driven).
