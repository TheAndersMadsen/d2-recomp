# glm2-gallery-expansion status

Current task: wave-44 gallery expansion — **DONE, with an explicit
negative result**: no stage was added, because none of the five
wave-44 candidate lanes publishes gallery-compatible evidence. The
gallery, its tool and its tests are byte-for-byte unchanged, and all
15 stages / 159 captures of `build/w43-gallery-xp66` remain the
current deliverable.

## What was examined

The five candidates from `docs/fleet/outbox/glm2-*.md`, exactly as
briefed: apple shell 20-case suite (`glm2-apple-shell`), difftest
58/60 verified-identical corpus (`glm2-difftest-scale`), audio
production 124-check path (`glm2-audio-evidence`), import census
263/371 bound (`glm2-import-census`), asset census 951/971 real files
decoded (`glm2-asset-census`).

## Why no stage was added (evidence-first)

The unchanged tool (`tools/fleet_progress_gallery.py`) accepts exactly
three evidence kinds — an artifacts PNG map (w17), a screenshots
manifest with hash-verified frozen source captures (w22/w24/w26/w29/
w32/w33/w36/w38/w41), or a w24-style run record (JSON array of
`run`-keyed attempt objects). The wave-44 lanes are unit-test suites
and static censuses: a `find` over all six `build/glm2-*` trees for
`*.png`, `*.ppm`, `manifest.json`, `evidence.json`, `screenshots.json`
returns **zero matches**, and every published wave-44 JSON is a dict
(census/report shapes), never an array of `run`-keyed attempts. The
only ways to force a stage would be (a) editing the tool — it and the
test file are read-only for this task (gallery owner's files; changes
= PROPOSALS), or (b) authoring "evidence" files for the tool to
restate — which would make the gallery present its own words as
owner-published, hash-verified records, violating its core guarantee
("nothing is invented for a file that does not exist") and the brief's
"never claims beyond evidence". So, mirroring w43's "reload pending"
honesty: **the gallery claims nothing about wave 44.**

The five lane facts themselves are real; each was re-verified
read-only and is recorded, with commands and outputs, in
`docs/fleet/PROGRESS_IMAGES.md` § "Wave 44 check (2026-10-08): no
stage added" (audio 124 checks PASS rc=0; import census 263/371 bound
rc=0; asset census 951/971 OK re-run into
`build/glm2-gallery-expansion/asset-census-recheck`; apple shell
run=20 failures=0; difftest 6+23 tests OK, corpus 58 VI / 1 DIVERGED /
1 UNSUPPORTED-OPS restated from the owners' `corpus_tables.md`).

## Verified (2026-10-08, all commands run in the worktree)

- `python3 tests/test_fleet_progress_gallery.py`
  -> `Ran 54 tests in 3.821s` / `OK` (tool unchanged; no new test —
  nothing was added to stage)
- `python3 build/w43-gallery-xp66/check_historical.py`
  -> `historical stages compared: 14 | differences: NONE — all 14
  preserved identically`
- `python3 tools/repo_guard.py tree`
  -> `repo_guard: clean — no Blizzard binaries/assets tracked
  (0 violations)`
- Probe through the unchanged tool, one per candidate JSON
  (`--stage "w44 probe: …" --out build/glm2-gallery-expansion/probe-out/…`):
  all five exit 2 with `evidence is neither an artifacts object nor a
  screenshots manifest; nothing written (no image is ever
  synthesized)`; the probe-out directory stayed empty.

## Not claimed

No wave-44 stage, no gallery output for wave 44, no new adapter, no
schema change, no tool/test edit, no evidence authored, no boot, no
Blizzard bytes, no git writes. The five lanes' headline numbers are
restated as pointers to the owners' own docs/records only — this task
owns none of them and re-verifies nothing beyond the read-only re-runs
listed above.

## Files

- `docs/fleet/PROGRESS_IMAGES.md` — wave-44 ownership sentence in the
  header, "(Wave 44 added no stage…)" pointer at the totals line, new
  section "Wave 44 check (2026-10-08): no stage added" (candidates,
  gate evidence, re-verified lane facts), wave-44 block in
  Verification, wave-44 sentence in Coordination. All w43 content
  preserved verbatim.
- `docs/fleet/status/glm2-gallery-expansion.md` (this file)
- `docs/fleet/outbox/glm2-gallery-expansion.md`
- ignored scratch only: `build/glm2-gallery-expansion/` (probe-out,
  asset-census-recheck)
- `tools/fleet_progress_gallery.py`,
  `tests/test_fleet_progress_gallery.py` — UNCHANGED (read-only for
  this task)

READY FOR ROOT: commit the three docs files; nothing else changed.
