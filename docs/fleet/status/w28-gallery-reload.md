# w28-gallery-reload

STATUS: DONE. Successor to terminal w25-progress-gallery. Read
docs/FLEET.md, docs/fleet/README.md, FLEET_WAVE24/25/26/28, w25
status/outbox (predecessor), w24-world-play status/outbox, w26 status.
Preserved inherited dirty work (344 pre-existing dirty paths untouched);
no git writes, installs, nested agents or schedules. No guest run, no
boot, no registry replay — w26-registry-reload's sole boot/canonical
ownership and w26-build-finish's build rules untouched, nothing
duplicated. No compiler lane needed (stdlib-only tool), so no nice-10
build was run; all outputs went to my own ignored
`build/w28-gallery-reload/`.

## What changed (three owned tracked files)

`tools/fleet_progress_gallery.py` — new run-record evidence kind
(w24 `evidence.json`: array of per-attempt records) rendering a
facts-only stage: every attempt restated verbatim including failures
(attempt5 rc=2 "no guest input executed" — the failed full registry
replay — stays visible), each attempt's sealed runner report
(`frozen/build/<attempt>/report.json`) hashed and restated (status/
scope, e.g. `guest-exit`, `native startup probe; not gameplay, not a
menu claim`), and the run's own `LIMIT` lines from `verify-final.log`
restated word-for-word (fresh-registry files-only reload; runner
strict=false guest-exit). Two read-only format adapters:
attempt-facts (manifest in `<attempt>-png/` pulls facts from the parent
run record) and visual-review (per-image observations attached only
when the observation sha256 equals the verified current PNG hash and
the exact path matches — never cross-attempt on same-named files);
world-record state rows attach to entries by exact stem/label equality
and are labelled "observer read, not pixel inference". `--stage
LABEL=PATH` now splits on the last `=` so labels may contain `=`.
Backward compatible: single-evidence w20 default, w17 artifacts kind,
w22 manifest+sibling kind and all 26 inherited tests pass unchanged.

`tests/test_fleet_progress_gallery.py` — 36 tests total (26 inherited
+ 10 new): synthetic run-record stages (facts-only rc=0, LIMIT lines,
missing-log note, malformed exit 2), attempt-facts/visual-review
adapters (attach/match, cross-attempt guard, drift drops facts),
`=`-label parsing, plus the real sealed w24 run record and real
attempt2/attempt6 manifests exercised strictly read-only with
before/after input hashes.

`docs/fleet/PROGRESS_IMAGES.md` — rewritten for wave 28: three sealed
formats, adapters, stage table with real manifest hashes, limitations
section, usage, verification.

## Generated deliverable (ignored, regenerable, not staged)

`build/w28-gallery-reload/index.html` (self-contained, 18.6 MB,
46 byte-for-byte embedded captures, 7 labelled stages) and
`index.json`. All 7 stages rc=0 all-match: w17 historical 2/2, w22
first world capture 3/3, w24 run record (5 attempts, 0 images by
design), attempt2 11/11 (movement + Warriv greeting), attempt3 14/14,
attempt4 9/9, attempt6 7/7 (files-only reload + second save + observed
exit). All 105 input files re-hashed after generation: unchanged.

## Verification actually run

```sh
python3 tests/test_fleet_progress_gallery.py
# Ran 36 tests in 2.062s — OK
python3 tools/fleet_progress_gallery.py --stage …(7 stages)… --out build/w28-gallery-reload
# rc=0; wrote index.{html,json}; all entries match
sha256sum -c build/w28-gallery-reload-inputs-before.txt
# 105/105 OK, 0 failures
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## READY TO COMMIT

Exact complete four-file package; root alone stages/commits:

- tools/fleet_progress_gallery.py
- tests/test_fleet_progress_gallery.py
- docs/fleet/PROGRESS_IMAGES.md
- docs/fleet/status/w28-gallery-reload.md
- docs/fleet/outbox/w28-gallery-reload.md

Gallery outputs live under ignored build/w28-gallery-reload/ and are
regenerable; they are not staged.

NEXT: if w26-registry-reload completes its replay and publishes new
immutable captures, add them as further labelled stages — no code
change expected (one extra `--stage` argument per manifest, or a new
run record if it uses the w24 layout). This bounded task is stopped.
