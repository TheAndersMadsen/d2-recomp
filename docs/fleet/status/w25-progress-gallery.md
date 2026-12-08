# w25-progress-gallery — stage gallery updated to the first world capture

Task: adapt the w20 progress gallery so explicit evidence selection
points at the actual first world capture
`build/w22-world-unit/gfx/run-8y84fweh/final-frame.png` and its accepted
run record, keeping older images as historical labelled stages.

## State

Done. Read docs/FLEET.md, docs/fleet/README.md, FLEET_WAVE25.md (+24 for
world-play ownership), w20 status/outbox (predecessor), w22-world-unit
status/outbox, w24-world-play outbox, then verified every input hash
before building anything: w22 screenshots.json equals its recorded
`screenshots_manifest_sha256` (841c016d…e0d3d5f); all three PNGs equal
their `png_sha256` (final-frame ffdc2bcf…ffe34e2, 800×600, 352052
bytes); all three frozen source PPMs equal their `source_sha256`
(entry.frame.ppm d1ee6675…d1c74 = the 1440015-byte final frame).
Screenshots are embedded byte-for-byte; nothing was altered or
generated.

`tools/fleet_progress_gallery.py` (stdlib-only, read-only over inputs)
now supports two evidence kinds and labelled multi-stage galleries:
w17-style artifacts `evidence.json`, and w22-style `screenshots.json`
manifests whose PNG entries are shown only when BOTH the PNG hash and
the frozen source PPM hash match the live tree (otherwise labelled
`drifted`/`missing`/`not-png`/`too-large`/`missing-source`/
`stale-source`, never replaced). Manifest stages restate the sibling
`evidence.json` facts verbatim: status `blocked`, blocker
`kind=timeout seconds=65`, stats `unresolved 0`, final frame 1440015
bytes, world frame observed, visual review, canonical library
7fcfcedf…8dd0e495, accepted report frozen/build/create-world/report.json
(0daf9240…c348d6), plus the sibling record's own sha256
(727d232c…08bdb14). World-frame wording is evidence-driven per stage:
"evidence of world entry only", rain explicitly "weather, not movement
proof", and the page states "Nothing on this page claims that gameplay
is complete". No newer boot status is claimed; w24-world-play's active
outputs were not touched (its published outbox was only read).
Single-evidence w20 behaviour is preserved (default run rc=0, 2/2
match).

Generated deliverable (ignored build output only):
`build/w25-progress-gallery/index.html` (self-contained, 5 captures: 2
historical w17 + 3 w22 frames) and `index.json`. All 8 input files
re-hashed after generation: unchanged. `tests/test_fleet_progress_
gallery.py` now covers manifest happy path, missing/stale PNG, missing/
stale source, manifest-without-sibling (no claims from a bare manifest),
missing stage labelling, all-stages-missing, malformed --stage, combined
historical+world stages, and the real w22 manifest read-only (26/26 OK).
Inherited dirt preserved; no git writes, installs, nested agents,
schedules, or shared build outputs touched. repo_guard tree clean.

## READY TO COMMIT

Exact complete four-file package; root alone stages/commits:

- tools/fleet_progress_gallery.py
- tests/test_fleet_progress_gallery.py
- docs/fleet/PROGRESS_IMAGES.md
- docs/fleet/status/w25-progress-gallery.md
- docs/fleet/outbox/w25-progress-gallery.md

Verify commands (repo root):

```sh
python3 tests/test_fleet_progress_gallery.py   # Ran 26 tests ... OK
python3 tools/fleet_progress_gallery.py --stage "historical: w17-world menu + hero-creation form (no world frame)"=build/w17-world/evidence.json --stage "first world capture: w22-world-unit gfx run-8y84fweh"=build/w22-world-unit/gfx/run-8y84fweh/screenshots.json --out build/w25-progress-gallery
# rc=0; 2/2 + 3/3 match; wrote index.{html,json}
python3 tools/repo_guard.py tree               # clean, 0 violations
```

Gallery outputs live under ignored build/w25-progress-gallery/ and are
regenerable; they are not staged.

NEXT: if w24-world-play publishes an immutable run record with real
in-world movement/interaction captures, add it as a third stage — no
code change expected (one extra `--stage` argument); a movement claim
must come from its own accepted evidence, never from rain or HUD
differences. This bounded task is stopped.
