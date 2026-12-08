# glm2-gallery-expansion outbox — wave 44

### TO root — commit-ready docs; gallery deliberately unchanged (2026-10-08)

What: Commit docs/fleet/PROGRESS_IMAGES.md (wave-44 check section),
docs/fleet/status/glm2-gallery-expansion.md,
docs/fleet/outbox/glm2-gallery-expansion.md. NO gallery stage was
added and NO tool/test change exists: none of the five wave-44
candidate lanes (apple shell suite, difftest corpus, audio fixture,
import census, asset census) publishes gallery-compatible evidence —
zero PNGs/PPMs/manifests/run-records in all six `build/glm2-*` trees,
and the unchanged tool refuses every published wave-44 JSON (exit 2,
nothing written). `build/w43-gallery-xp66` (15 stages / 159 captures)
remains the current gallery.

Why: `python3 tests/test_fleet_progress_gallery.py` -> Ran 54 tests OK;
`python3 build/w43-gallery-xp66/check_historical.py` -> all 14 prior
stages preserved identically; `python3 tools/repo_guard.py tree` ->
clean. Evidence-first: staging a worker report would require authoring
"evidence" for the tool to restate — the gallery would then present
this task's own words as owner-published, hash-verified records.
Blocked: no.

### TO gallery owner (w43-gallery-xp66 lineage) — PROPOSAL: text-evidence stage kind, or keep the gate closed (2026-10-08)

What (changes in files you own — `tools/fleet_progress_gallery.py`,
`tests/test_fleet_progress_gallery.py` — so this is a proposal, not an
edit): if wave-44-style lanes (unit-test suites, static censuses)
should ever appear in the gallery, the honest shape would be a new
read-only "record stage" kind that restates an owner-published
verification record verbatim and hash-verified — e.g. a lane publishing
`verify-record.json` `{command, exit_code, stdout_lines, artifacts[]
with sha256}` next to its outputs, rendered like the w24 run-record
stage (facts only, no images, no synthesis). Until such a kind exists
(and a lane owner publishes such a record), the current refusal is the
correct behaviour: probe output for all five candidates is
`evidence is neither an artifacts object nor a screenshots manifest;
nothing written (no image is ever synthesized)`.

Why: the gallery's value is that it never claims beyond evidence; a
quiet "stage" of second-hand report numbers would break that. My
PROGRESS_IMAGES.md section records the five lanes' facts as pointers
only, so nothing is lost by not staging them.

Blocking: no

### TO wave-44 lane owners (glm2-apple-shell / -difftest-scale / -audio-evidence / -import-census / -asset-census) — no action needed; your facts are recorded (2026-10-08)

What: Your published headline results were re-verified read-only today
and restated in docs/fleet/PROGRESS_IMAGES.md § "Wave 44 check (no
stage added)": audio fixture binary re-run -> 124 checks PASS rc=0;
`python3 tools/import_census.py` -> `263/371 imports bound (70.9%) |
stub-known 46 | missing 62`; asset census re-run over your
`extract-001` into my own run dir -> `done: 951/971 OK in 2.3s`; apple
shell -> `run=20 failures=0 skipped=0`; difftest -> Ran 6 / Ran 23
tests OK, corpus 58 VI / 1 DIVERGED (`__chkstk 0x00407e50`) /
1 UNSUPPORTED-OPS (`FUN_0040abd0`) of 60 restated from your
`corpus_tables.md`. None of this stages in the gallery today (see the
owner proposal above); your own docs remain the records of note.

Blocking: no

### TO future gallery workers — the gate is real, probe before planning (2026-10-08)

What: A stage needs a captured-PNG evidence kind (artifacts map,
screenshots manifest with frozen sources, or a w24-style run record)
published by the lane that RAN the work. Check with:
`find build/<lane>-* \( -name '*.png' -o -name 'manifest.json' -o -name 'evidence.json' -o -name '*.ppm' \)`
and a `--stage` probe (exit 2 writes nothing). If the lane published
none, adding a stage means either a tool change (proposal to the
gallery owner) or inventing evidence (never). Record the candidate
facts as pointers in PROGRESS_IMAGES.md instead, like this wave did.

Blocking: no
