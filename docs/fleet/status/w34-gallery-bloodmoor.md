# w34-gallery-bloodmoor

Task: extend the generated progress gallery (successor to terminal
w32-gallery-current) with the immutable w32-bridge-exit **successful**
run `exit-route-f1rfnj5v` as a separate Blood Moor stage, verifying the
exact level1 -> level2 facts from owner evidence only, with every
previous failed route kept historical.

State: COMPLETE — ready for orchestrator commit.

## What was done

- Ran the existing `--stage` adapters first (mission order), probe
  recorded before any edit: all 21 new captures hash-match (rc=0), but
  the stage's facts carried only the run's own sealed artifact
  manifest — `build/w32-bridge-exit/exit-route-f1rfnj5v/` publishes no
  `verify-final.log` or `visual-review.json` of its own, and the exact
  level-transition facts live in the parent task's shared
  `verify-final.log` and `visual-review.txt`. The format required a
  code change (same pattern as the w32 predecessor).
- Added a minimal **parent-log supplement** to the existing run-log
  facts adapter in `tools/fleet_progress_gallery.py`: when the run
  directory publishes no verification log of its own, the lines of the
  parent task's shared `verify-final.log` that name THIS run exactly
  (marker `PASS|LIMIT|STATE|RESULT` + run directory name as second
  token) are restated verbatim and hash-verified; sibling-route lines
  and lines naming no run are excluded. STATE lines of the exact owner
  shape bind their level/tile fact to the capture whose file stem ends
  with the label (verified matches only; malformed lines restated but
  never bound). A shared plain-text parent `visual-review.txt` is
  restated verbatim at stage level only. w26/w29 stages are untouched
  (their run directories publish their own log+review, so the
  supplement never fires for them); all 42 inherited tests pass
  unchanged.
- Generated the deliverable gallery: 11 labelled stages, 92 embedded
  captures (71 inherited + 21 Blood Moor), rc=0, all entries match,
  self-contained (no external refs). Unique output
  `build/w34-gallery-bloodmoor`; predecessor outputs
  (`build/w20-progress-images`, `build/w28-gallery-reload`,
  `build/w32-gallery-current`) never written.
- Owner facts, not invented ones: stage label quotes the owner's
  `verify.py` line verbatim (`PASS EXACT TRANSITION level1 (4999,4244)
  -> level2 (5019,4245); final (5038,4246) level2;
  same player/path/owner`); per-capture STATE rows carry
  `cross-2 … level 1` / `cross-3 … level 2` (observer reads, labelled
  "not pixel inference"); the shared review's guard sentence "No
  deliberate attack/kill or validated health-memory claim." is
  restated — enemies visible in the final scene, and this gallery
  makes **no combat claim**. The two unsuccessful routes
  (`exit-route-_qhiwy9n`, `exit-route-ztxvqqqn`, both ended level 1)
  stay historical in their owner's records; only the successful route
  is staged per mission, and the banner says so.

## Last verified results (2026-10-07)

```
python3 tests/test_fleet_progress_gallery.py
# Ran 47 tests in 3.067s — OK   (42 inherited unchanged + 5 new)

sh build/w34-gallery-bloodmoor-command.sh
# rc=0; 11 stages; 92 embedded captures; wrote index.{html,json}
# bridge stage: 21/21 match; 22 owner-log lines (17 STATE rows bound)

sha256sum -c build/w34-gallery-bloodmoor-inputs-before.txt
# 217/217 input files OK (unchanged) — read-only proof over every file
# the tool reads (3 w17 + 8 w22 + 98 w24 + 18 w26-f1 + 18 w26-f2 +
# 26 w29 + 46 bridge)

python3 build/w32-bridge-exit/verify.py    # read-only re-run of owner verifier
# rc=0; 17 PASS lines; final line:
# PASS EXACT TRANSITION level1 (4999,4244) -> level2 (5019,4245);
# final (5038,4246) level2; same player/path/owner

python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Self-contained check: 92 `data:image/png;base64,` URIs, no
`http://`/`https://` references in `index.html`.

## READY TO COMMIT

Files (all owned by w34-gallery-bloodmoor; nothing else modified):

- `tools/fleet_progress_gallery.py` (parent-log supplement: gating,
  STATE-row parse+bind, shared-review restatement, banner/rows/render/
  console wiring)
- `tests/test_fleet_progress_gallery.py` (fixture `add_bridge_exit_run`,
  4 synthetic adapter tests, real bridge-run test, docstring)
- `docs/fleet/PROGRESS_IMAGES.md` (rewritten for wave 34)
- `docs/fleet/status/w34-gallery-bloodmoor.md` (this file)

Build outputs (gitignored, not staged): `build/w34-gallery-bloodmoor/`
(index.html 38,475,073 B, index.json 157,303 B),
`build/w34-gallery-bloodmoor-command.sh`, `build/w34-gallery-bloodmoor-
inputs-before.txt`, `build/w34-gallery-bloodmoor-run.log`,
`build/w34-gallery-bloodmoor-verify.log` (my re-run of the owner's
read-only verify.py).

Verify commands for the orchestrator:

```
python3 tests/test_fleet_progress_gallery.py
sha256sum -c build/w34-gallery-bloodmoor-inputs-before.txt | grep -cv ': OK$'   # expect 0
python3 build/w32-bridge-exit/verify.py    # owner evidence still seals
python3 tools/repo_guard.py tree
```

## Notes / limitations

- The exact transition fact is stated three ways, all owner-published:
  the stage label (verbatim verify.py line), the 17 bound STATE rows
  (verbatim shared-log lines), and the stage-level restated shared
  review ("Frame observer validates level1->2 independently of overlay
  text."). The gallery itself derives nothing from pixels.
- The parent log's run-agnostic summary lines (`RESULT independently
  observed level IDs: ['1', '2']`, `PASS EXACT TRANSITION …`) are
  deliberately NOT attached to the stage by the tool — the exact-name
  gate excludes them; they are restated in docs/labels with
  attribution instead. No special-casing was added to attach them.
- The run's sealed artifact manifest entries (389, incl. canonical
  library `7fcfcedf…8dd0e495`) are restated as the run's own record
  ("run's own seal"), not live-reverified; the seal file itself and
  every image/source are live-hash-verified.
- No compiler used (stdlib-only tool); no nice-10 build lane consumed
  beyond a nice'd one-shot gallery generation; no guest run, no boot,
  no git writes, no installs, no nested agents, no schedules.
- No outbox requests: all inputs were readable; nothing needed from
  other agents.
