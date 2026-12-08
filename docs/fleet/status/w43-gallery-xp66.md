# w43-gallery-xp66 status

Current task: wave-43 gallery deliverable — DONE (ready for root).

Added the verified `w41-targeted-gameplay` run-3 second Zombie kill
(saved XP 33 -> 66) as an actual image/evidence stage through the
EXISTING adapters — no new schema, no adapter added, zero changes to
`tools/fleet_progress_gallery.py`:

- `Second Zombie kill, saved XP 33 -> 66: w41-targeted-gameplay run
  run-3-h8x8pmez` (27 captures, 27/27 match, all pixel-exact with
  matching frozen sources). Facts: the run's own 389-entry sealed
  artifact manifest (canonical `7fcfcedf…`) plus exactly the 5 lines
  of the w41 parent `verify-final.log` naming the run exactly
  (4 PASS + 1 RESULT: seal 662 artifacts; frozen closure/180s bound/
  ExitProcess0; independent save XP 33 -> 66 with 244 valid health
  observations; `id21 Zombie health32768 ->0 mode12; live/saved
  XP33 ->66; HP14080 unchanged`; `saved HP 14080 -> 14080 XP 33 ->
  66`). No STATE rows of the exact recorded shape exist, so nothing
  binds per-image; sibling run-1/run-2 lines and the unnamed
  `PASS bounded run count 3 …` summary stay excluded (exact-name
  gate unchanged).

All 132 prior captures / 14 stages preserved identically (labels,
evidence hashes, per-entry states, current hashes). Honesty guards:
facts only from owned immutable run records; no HP/XP read from
pixels; the w33 wave-37 record's limitations stay word-for-word; no
cross-run monster identity equivalence; w41 run1/run2 honest failures
stay in the owner's records, not re-worded; **no fresh-session XP66
reload claimed** — per the wave-43 roster that is `w43-xp66-reload`'s
pending sole-boot-owner record, and the gallery says "reload
pending", nothing more. No boot, no image generation, no seal
mutated, no schema/source change.

Last verified results (2026-10-07, all commands run in the worktree):

- `python3 tests/test_fleet_progress_gallery.py`
  -> `Ran 54 tests in 3.884s` / `OK` (53 inherited + 1 new real-run
  read-only test with before/after input hashes)
- `sh build/w43-gallery-xp66/command.sh`
  -> rc=0; 15 stages; 159 embedded captures, 159/159 match;
  `index.{html,json}` written
- `python3 build/w43-gallery-xp66/check_historical.py`
  -> `historical stages compared: 14 | differences: NONE — all 14
  preserved identically`
- `sha256sum -c build/w43-gallery-xp66/inputs-before.txt`
  -> 373/373 OK (the 314 wave-40 lineage inputs + 59 w41 run-3/
  parent files), 0 failures; re-checked after generation and after
  the verify re-run
- `nice -n 10 python3 build/w41-targeted-gameplay/verify.py` -> rc=0
  (`PASS run-3-h8x8pmez ordinary attack admitted after active
  same-unit target at2341/2344; id21 Zombie health32768 ->0 mode12;
  live/saved XP33 ->66; HP14080 unchanged`; `RESULT run-3-h8x8pmez
  saved HP 14080 -> 14080 XP 33 -> 66`; `PASS bounded run count 3 ;
  actual captures and independent saves verified; no general gameplay
  acceptance`)
- `python3 tools/repo_guard.py tree` -> clean (0 violations)
- Self-contained: 159 `data:image/png;base64,` URIs, no http(s) refs.

READY TO COMMIT — exact file list:

- tests/test_fleet_progress_gallery.py (docstring updated; new
  W41_RUN3_RUN/W41_RUN3_MANIFEST constants, W41_RUN3_STAGE_LABEL and
  RealW41Run3Test)
- docs/fleet/PROGRESS_IMAGES.md (wave-43 header, evidence row, totals
  159/15, no-new-adapter note, combat-stage claims bullet, usage/
  verification/coordination updates)
- tools/fleet_progress_gallery.py — UNCHANGED (verified: the stage
  works entirely through existing adapters)
- docs/fleet/status/w43-gallery-xp66.md (this file)
- docs/fleet/outbox/w43-gallery-xp66.md
- ignored build/w43-gallery-xp66/ (command.sh, make_inputs.py,
  inputs-before.txt, check_historical.py, index.html, index.json) —
  regenerable, not staged

Verify commands for the orchestrator (re-run all):

    python3 tests/test_fleet_progress_gallery.py
    sh build/w43-gallery-xp66/command.sh
    python3 build/w43-gallery-xp66/check_historical.py
    sha256sum -c build/w43-gallery-xp66/inputs-before.txt
    nice -n 10 python3 build/w41-targeted-gameplay/verify.py
    python3 tools/repo_guard.py tree

Not claimed: no fresh-session XP66 reload (w43-xp66-reload owns that
boot; pending its final verified record), no general combat/persistence
acceptance, no newer boot status, no HP/XP read from pixels, no
cross-run monster identity equivalence. The stage restates the w41
owner's scoped records only.
