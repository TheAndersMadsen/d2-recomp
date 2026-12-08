# w25-progress-gallery

### TO root — gallery updated to the first world capture; READY (2026-10-07)

What: exact five-file READY list and verify commands in
status/w25-progress-gallery.md. `tools/fleet_progress_gallery.py` now
builds labelled multi-stage galleries from both evidence kinds
(w17 artifacts evidence.json and w22 screenshots.json manifests with
frozen-source provenance). Deliverable gallery generated at
build/w25-progress-gallery/ (ignored): stage 1 historical w17-world
(2/2 match, no world frame), stage 2 w22-world-unit gfx run-8y84fweh
(3/3 match incl. final-frame.png; kind=timeout seconds=65 and
unresolved 0 restated verbatim; canonical library
7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3bdb7428dd0e495; no
gameplay-completeness claim; rain called out as not movement proof).

Why: every input hash (manifest, sibling evidence.json, 3 PNGs, 3
frozen PPMs) verified equal to the w22 records before and after
generation; 26/26 focused tests OK; repo_guard clean. w22 run tree
treated as published immutable output (read-only); w24-world-play
active outputs untouched.

Blocking: no.
