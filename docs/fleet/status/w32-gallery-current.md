# w32-gallery-current

Task: extend the generated progress gallery (successor to terminal
w28-gallery-reload) with the immutable w26-registry-reload full-state
cycles (fullstate1/fullstate2) and the w29-world-gameplay
inventory/character panels, preserving every failed-history limitation
and annotating the old w24 full-state replay failure as resolved by
DISTINCT w26 evidence.

State: COMPLETE — ready for orchestrator commit.

## What was done

- Ran the existing `--stage` adapters first (mission order): all 25 new
  images (7+7+11) hash-match, but every new stage came back
  `facts: None` and 0 review observations — the w26/w29 runs publish no
  `evidence.json` at all (their facts live in `verify-final.log`, a
  string-observation `visual-review.json`, and a sealed artifact
  `manifest.json`; w26 `final-1zx9tpki` even uses a single `observed`
  string). The format required a code change.
- Added a third read-only **run-log facts adapter** to
  `tools/fleet_progress_gallery.py`: restates the owning run's own
  `verify-final.log` (PASS+LIMIT lines), its string-observation visual
  review (`reviewed`/`observations`/`observed`/`acceptance`/
  `not_claimed`) and its sealed artifact `manifest.json` (incl. the
  canonical library entry, labelled "run's own seal"), all hash-verified.
  Per-image, only exact file names from the run's own `reviewed` list
  attach, and only to verified captures. Existing adapters/paths
  untouched; existing stage wording unchanged.
- Stage banner annotates: the w24 stage keeps its recorded failed
  full-state replay verbatim; the w26 cycles are distinct-run evidence
  annotating — never upgrading or erasing — that failure. Guest-exit /
  strict=false stays an observed exit; no newer boot status claimed; no
  boot/canonical ownership asserted.
- Generated the deliverable gallery: 10 labelled stages, 71 embedded
  captures (46 inherited + 14 w26 + 11 w29), rc=0, all entries match,
  self-contained (no external refs). Predecessor outputs
  (`build/w20-progress-images`, `build/w28-gallery-reload`) untouched.

## Last verified results (2026-10-07)

```
python3 tests/test_fleet_progress_gallery.py
# Ran 42 tests in 2.621s — OK   (36 inherited unchanged + 6 new)

python3 tools/fleet_progress_gallery.py --stage …(10 stages)… --out build/w32-gallery-current
# rc=0; 71/71 captures match; wrote index.{html,json}

sha256sum -c build/w32-gallery-current-inputs-before.txt
# 172/172 input files OK (unchanged) — read-only proof over every file
# the tool reads (manifests, PNGs, frozen PPM sources, verify-final.log,
# visual-review.json, sealed manifest.json, runner reports)

python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## READY TO COMMIT

Files (all owned by w32-gallery-current; nothing else modified):

- `tools/fleet_progress_gallery.py` (run-log facts adapter + banner/rows/render/console wiring)
- `tests/test_fleet_progress_gallery.py` (fixture `add_run_log_run`, 6 new tests, docstring)
- `docs/fleet/PROGRESS_IMAGES.md` (rewritten for wave 32)
- `docs/fleet/status/w32-gallery-current.md` (this file)

Build outputs (gitignored, not staged): `build/w32-gallery-current/`
(index.html 29,037,558 B, index.json 126,448 B),
`build/w32-gallery-current-inputs-{before,after}.txt`,
`build/w32-gallery-current-run.log`.

Verify commands for the orchestrator:

```
python3 tests/test_fleet_progress_gallery.py
sha256sum -c build/w32-gallery-current-inputs-before.txt | grep -cv ': OK$'   # expect 0
python3 tools/repo_guard.py tree
```

## Notes / limitations

- The sealed artifact manifest entries are restated as the run's own
  record ("run's own seal"), not live-reverified against the tree; the
  seal file itself and every image/source are live-hash-verified.
- No compiler used (stdlib-only tool); no nice-10 lane consumed.
- No outbox requests: all inputs were readable; nothing needed from
  other agents.
