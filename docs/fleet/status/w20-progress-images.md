# w20-progress-images — bounded read-only progress gallery

Task: index/gallery from existing build/w17-world/menu.png +
creation-form.png plus their provenance evidence.json. Real captured
images only; self-contained HTML under own ignored build; captured-run
vs current labelling; no world frame exists; no generated mockups; no
newer boot-status claim; world outputs untouched.

## State

Done. Read docs/FLEET.md, docs/fleet/README.md, FLEET_WAVE20.md, then
w17-world's full status/outbox and build/w17-world/evidence.json.
Verified both PNG artifact hashes match the evidence record exactly
(menu b7cd27e5…cfc15891, creation-form 6c58a509…478546458; both real
800×600 PNGs) before building anything.

`tools/fleet_progress_gallery.py` is stdlib-only, read-only over its
inputs, bounded (--max-images 32, --max-embed-mib 8), refuses to write
inside the evidence tree, and embeds an image only when the current
sha256 equals the evidence record AND a PNG signature/IHDR check passes.
Every entry is labelled captured (frozen evidence record) vs current
(live tree: match/drifted/missing/not-png/too-large). The gallery
restates evidence status verbatim (blocked, cpu-trap pc=00464d65),
states that no world frame exists (final framebuffer 0 bytes,
post-create captures never executed), and claims no newer boot status.
`tests/test_fleet_progress_gallery.py` covers missing image, missing/
corrupt evidence, drift, not-png, too-large, max-images bound, caption
override, output-path guard, input-tree equality before/after, and the
real w17-world evidence read-only. 15/15 OK in 0.760s.

Generated gallery (ignored build output only; no tracked duplicates):
build/w20-progress-images/index.html (self-contained, data URIs, no
external refs) and build/w20-progress-images/index.json. Source PNGs
re-hashed after generation: unchanged. Inherited dirt preserved; no git
writes, no installs, no nested agents, no schedules, no shared build
outputs touched. repo_guard tree clean. Root can preview/render the
gallery on request; no browser automation was run.

## READY TO COMMIT

Exact complete five-file package; root alone stages/commits:

- tools/fleet_progress_gallery.py
- tests/test_fleet_progress_gallery.py
- docs/fleet/PROGRESS_IMAGES.md
- docs/fleet/status/w20-progress-images.md
- docs/fleet/outbox/w20-progress-images.md

Verify commands (repo root):

```sh
python3 tests/test_fleet_progress_gallery.py   # Ran 15 tests ... OK
python3 tools/fleet_progress_gallery.py        # rc=0; 2/2 match; wrote index.{html,json}
python3 tools/repo_guard.py tree               # clean, 0 violations
```

Gallery outputs live under ignored build/w20-progress-images/ and are
regenerable; they are not staged.

NEXT: if a later boot owner records a new evidence.json with further
captures (only a world frame would be new), point --evidence at it; no
code change expected. This bounded task is stopped.
