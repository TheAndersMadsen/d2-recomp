# w37-combat-gallery

Task: extend the generated progress gallery (successor to terminal
w34-gallery-bloodmoor) with the sealed w33-combat-observation run
`observe-0xvelqfy` real captures as a distinct Blood Moor combat stage,
restating the exact normalized client health 100% -> 100% -> 35.9375%
-> 0 and persisted save experience 33 only from validated owner
records. Existing adapters first; the original Blood Moor stage's
no-combat claim stays historical. No image generation, no state
interpretation from pixels, no source seal mutation.

State: COMPLETE — ready for orchestrator commit.

## What was done

- Ran the existing `--stage` adapters first (mission order), probe
  recorded before any edit: all 26 combat captures hash-match (rc=0),
  but the stage's facts carried only the run's own 389-entry sealed
  artifact manifest — `observe-0xvelqfy/` publishes no
  `verify-final.log` or `visual-review.json` of its own, the w33
  owner log names no run in second-token position (so the parent-log
  supplement correctly attaches nothing), and the combat facts live in
  the run's own `combat-result.json` + plain-text `visual-review.txt`.
  The format required a minimal code change (same pattern as the w32
  predecessor wave).
- Added a minimal **combat-record adapter** to the existing run-log
  facts adapter in `tools/fleet_progress_gallery.py`: when the run
  directory publishes its own `combat-result.json` of the exact
  recorded shape (string `classification` + labelled observation
  list), it is restated verbatim and hash-verified — classification,
  target identity, per-label target observations (raw client
  hp/max/mode/presents), the record's own `normalized_health_percent`
  list, experience/save-size before/after and its own limitation
  strings. When the run's own `artifact-seal.json` covers the
  record's exact path and sha256, that coverage is stated ("covered";
  seal entry restated, not live-reverified beyond the hash equality).
  A per-label observation binds to the capture whose file stem ends
  with the label, verified matches only (same gate as every other
  stage-specific fact). The run's own plain-text `visual-review.txt`
  is restated verbatim at stage level only (pairs no per-image
  hashes); the parent-level plain-text review is used only when the
  run publishes neither review format. The exact-name parent-log gate
  is untouched: the w33 owner log's PASS lines name no run, so none
  are attached to the stage. All 47 inherited tests pass unchanged.
- Honest combat wording, evidence-driven only: stage label quotes the
  owner's verify.py PASS line verbatim; the banner restates the
  record's classification ("validated client-observed
  attack/damage/kill with persisted experience corroboration") and
  states "not a general combat-system acceptance" and "no
  second-session reload of the combat save is claimed by this
  gallery" — mirroring the record's own limitations verbatim. The
  stage distinguishes one kill from general combat, and combat-reload
  is explicitly not claimed (w36-combat-reload is the sole authorized
  boot successor; until root verifies a reload run there is no reload
  evidence to restate).
- Original Blood Moor stage preserved: the wave-34
  `exit-route-f1rfnj5v` stage is unchanged, including the shared
  review's guard sentence "No deliberate attack/kill or validated
  health-memory claim." restated at that stage. Two separate labelled
  stages, two distinct runs; neither re-words the other.
- Generated the deliverable gallery: 12 labelled stages, 118 embedded
  captures (92 inherited + 26 combat), rc=0, all entries match,
  self-contained (no external refs). Unique output
  `build/w37-combat-gallery`; predecessor outputs
  (`build/w20-progress-images`, `build/w28-gallery-reload`,
  `build/w32-gallery-current`, `build/w34-gallery-bloodmoor`) never
  written.

## Last verified results (2026-10-07)

```
python3 tests/test_fleet_progress_gallery.py
# Ran 51 tests in 3.295s — OK   (47 inherited unchanged + 4 new)

sh build/w37-combat-gallery-command.sh
# rc=0; 12 stages; 118 embedded captures; wrote index.{html,json}
# combat stage: 26/26 match; record e4a9599f…90d8dd covered by the
# run's own 663-entry artifact seal; normalized [100, 100, 35.9375,
# 0, 0]; experience 0 -> 33; 5 combat observations bound to their
# captures (18-target-before … 22-attack-released)

sha256sum -c build/w37-combat-gallery-inputs-before.txt
# 275/275 input files OK (unchanged) — read-only proof over every file
# the tool reads (217 wave-34 inputs + 58 new w33 combat files)

nice -n 10 python3 build/w33-combat-observation/verify.py
# rc=0; PASS Blood Moor target type1/id14/class5 same unit/path/stat
# owner: health32768 ->11776 ->0, mode12 corpse; player attack mode7;
# persisted experience0 ->33

nice -n 10 python3 build/w32-bridge-exit/verify.py
# rc=0; PASS EXACT TRANSITION level1 (4999,4244) -> level2 (5019,4245);
# final (5038,4246) level2; same player/path/owner

python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Self-contained check: 118 `data:image/png;base64,` URIs, no
`http://`/`https://` references in `index.html`.

## READY TO COMMIT

Files (all owned by w37-combat-gallery; nothing else modified):

- `tools/fleet_progress_gallery.py` (combat-record adapter: record
  parse + seal coverage + per-label binding, run's own plain-text
  review, banner/rows/render/console wiring, module docstring)
- `tests/test_fleet_progress_gallery.py` (fixture
  `add_combat_observe_run`, 3 synthetic adapter tests, real
  w33-combat-run test, docstring)
- `docs/fleet/PROGRESS_IMAGES.md` (rewritten for wave 37)
- `docs/fleet/status/w37-combat-gallery.md` (this file)

Build outputs (gitignored, not staged): `build/w37-combat-gallery/`
(index.html 50,269,386 B, index.json 189,810 B),
`build/w37-combat-gallery-command.sh`,
`build/w37-combat-gallery-inputs-before.txt`,
`build/w37-combat-gallery-run.log`,
`build/w37-combat-gallery-ownerverify.log` (my re-run of the owner's
read-only verify.py).

Verify commands for the orchestrator:

```
python3 tests/test_fleet_progress_gallery.py
sh build/w37-combat-gallery-command.sh                          # rc=0
sha256sum -c build/w37-combat-gallery-inputs-before.txt | grep -cv ': OK$'   # expect 0
nice -n 10 python3 build/w33-combat-observation/verify.py       # owner evidence still seals
python3 tools/repo_guard.py tree
```

## Notes / limitations

- All combat numbers are restated from the run's own
  `combat-result.json` (hash `e4a9599f…90d8dd`, covered by the run's
  own `artifact-seal.json` entry) — raw client values kept (32768,
  11776, 0 over max 32768) exactly as the owner's normalized-health
  semantics require; the percent sequence is the record's own list,
  never recomputed. The tool derives nothing from pixels and mutates
  no source seal.
- The parent w33 `verify-final.log` is read but attaches nothing: its
  PASS lines name no run in second-token position, so the exact-name
  gate excludes every line (tested). The stage label quotes the owner
  PASS line verbatim instead, with attribution — same pattern as the
  wave-34 stage label.
- No compiler used (stdlib-only tool); no nice-10 build lane consumed
  beyond a nice'd one-shot gallery generation; no guest run, no boot,
  no git writes, no installs, no nested agents, no schedules.
- No outbox requests: all inputs were readable; nothing needed from
  other agents (outbox file created empty of requests per protocol).
