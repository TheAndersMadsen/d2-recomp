# w40-gallery-reload status

Current task: wave-40 gallery deliverable — DONE (ready for root).

Added two distinct sealed reload stages to the progress gallery through
the EXISTING adapters (no new schema, no adapter added):

- `XP33 combat-save reload: w36-combat-reload run reload-sh4st9x9`
  (7 captures, 7/7 match). Facts: the run's own 389-entry sealed
  artifact manifest (canonical library `7fcfcedf…`) and its own
  plain-text visual review ("XP is established by read-only telemetry,
  not inferred from UI."), both restated verbatim. No parent-log line
  names this run, so none is attached (exact-name gate unchanged).
- `Damaged-state reload: w38-gameplay-loop run run-3-jogq0ejb`
  (7 captures, 7/7 match). Facts: the run's own 389-entry sealed
  artifact manifest plus exactly the 3 parent-log lines naming the run
  (seal 618 artifacts; frozen closure/180s bound/ExitProcess0/
  registry9; independent save XP 33 -> 33). The owner's `run3 …` lines
  name no run and stay excluded.

Honesty guards kept: stage labels quote the owner verify.py PASS lines
verbatim; saved bitstream HP 12921/14080 (independent save parse) is
distinguished from live client-observed HP 12800/14080 (read-only
telemetry); no second kill / no outgoing-hit claim; XP stays 33. No
seal mutated, no reboot, no image generation. All twelve historical
stages (including the w33 no-reload scope and the w34 no-combat guard)
verified preserved identically; the combat-stage banner sentence was
re-scoped so it stays truthful now that a verified reload stage exists
("this record claims no second-session reload … that stage's own
recorded scope applies"), record limitations still verbatim.

Last verified results (2026-10-07, all commands run in the worktree):

- `python3 tests/test_fleet_progress_gallery.py`
  -> `Ran 53 tests in 3.501s` / `OK` (51 inherited + 2 new real-run
  read-only tests with before/after input hashes)
- `sh build/w40-gallery-reload/command.sh`
  -> rc=0; 14 stages; 132 embedded captures, 132/132 match;
  `index.{html,json}` written
- `python3 build/w40-gallery-reload/check_historical.py`
  -> `historical stages compared: 12 | differences: NONE — all 12
  preserved identically`
- `sha256sum -c build/w40-gallery-reload/inputs-before.txt`
  -> 314/314 OK (re-checked after generation and after verify re-runs)
- `nice -n 10 python3 build/w36-combat-reload/verify.py` -> rc=0
  (`PASS scoped reload/resave XP33 established; no further combat or
  general persistence claim`)
- `nice -n 10 python3 build/w38-gameplay-loop/verify.py` -> rc=0
  (`PASS run3 independent resave HP 12921 -> 12921 XP 33 -> 33`;
  `PASS exactly three bounded runs; no further boot; intended outgoing
  combat remains unproved`)
- `python3 tools/repo_guard.py tree` -> clean (0 violations)
- Self-contained: 132 `data:image/png;base64,` URIs, no http(s) refs.

READY TO COMMIT — exact file list:

- tools/fleet_progress_gallery.py (one banner sentence re-scoped)
- tests/test_fleet_progress_gallery.py (docstring, 2 assertions, new
  constants + reload_input_snapshot + RealW36ReloadTest +
  RealW38Run3ReloadTest)
- docs/fleet/PROGRESS_IMAGES.md (wave-40 header, evidence rows, totals
  132/14, no-new-adapter note, reload-scope claims, usage/verification/
  coordination updates)
- docs/fleet/status/w40-gallery-reload.md (this file)
- docs/fleet/outbox/w40-gallery-reload.md
- ignored build/w40-gallery-reload/ (command.sh, make_inputs.py,
  inputs-before.txt, check_historical.py, index.html, index.json) —
  regenerable, not staged

Verify commands for the orchestrator (re-run all):

    python3 tests/test_fleet_progress_gallery.py
    sh build/w40-gallery-reload/command.sh
    python3 build/w40-gallery-reload/check_historical.py
    sha256sum -c build/w40-gallery-reload/inputs-before.txt
    python3 tools/repo_guard.py tree

Not claimed: no gameplay completion, no general combat/persistence
acceptance, no newer boot status, no HP/XP read from pixels. The two
stages restate their owners' scoped records only.
