STATUS: done — wave-44 progress snapshot published; all gates green at
close (repo_guard clean, `make poc test runtime` exit 0, doc links clean
at the snapshot commit; one pre-existing broken link exists only in an
untracked RUNNING-lane WIP file, reported as a proposal).

FILES:
- docs/fleet/WAVE44_PROGRESS.md (new): snapshot at `78d2f54` — 103 distinct
  glm2-*/astra-* lanes = 87 landed (each with git-derived landing commit +
  owner-report verdict headline), 9 RUNNING, 3 rostered-never-started, 4
  cancelled/superseded; fleet-tool run table; gaps/next-lanes section.
  Every count is git-derived (`git log --follow --diff-filter=A` over
  docs/fleet/outbox/ + roster commits); every verdict string is doc-truth
  quoted/condensed from the owning lane's published report — nothing
  re-run, nothing invented.
- docs/fleet/VERIFIED_MILESTONES.md (edited, owned): added milestone 24
  (GLM Flash fleet verified counts + selected tiers, bound to
  WAVE44_PROGRESS.md) and a dated refresh note in the header blockquote.
  No prior milestone touched.
- docs/fleet/status/glm2-fleet-dashboard.md (new), this outbox.

METHOD (derivation, not estimation):
- Lane universe = union of FLEET_WAVE44.md headings + outbox
  glm2-*/astra-* files + roster commits (64cf3d1..78d2f54).
- LANDED = lane outbox exists in git; commit = first-added commit of the
  outbox (checkpoint bundling noted; second ref where final numbers or a
  relaunch landed later). RUNNING = roster 1490cb5/78d2f54 with no outbox.
- Evidence classes labeled: git/byte-truth (lane→commit map, tool outputs
  of this run), doc-truth (owners' published numbers, restated),
  pixel-truth (renders/FNVs left attributed to owning lanes).

VERIFY (all run 2026-10-08, outputs pasted in the final report):
- python3 tools/repo_guard.py tree        -> clean (0 violations)
- python3 tools/fleet_owner_index.py --stdout -> ok=true; 15 owners /
  42 paths / 0 conflicts / 6 successions
- python3 tools/fleet_acceptance_index.py --stdout -> 4 frozen /
  4 current_drift / 0 missing_private / 0 pending_integration
- python3 tools/check_doc_links.py -> 1,448 links: 969 ok, 1 broken —
  untracked tests/glm_wave2/text_over_map_test.c:4 ->
  docs/fleet/outbox/glm2-town-palette.md (RUNNING glm2-text-over-map WIP;
  committed trees are clean)
- python3 tools/fleet_progress_gallery.py --out build/glm2-fleet-dashboard/gallery-<ts>
  -> rc=0; default w17-world stage, status restated verbatim, 2/2
  hash-verified images; no wave-44 lane publishes gallery-shaped evidence
  (gallery-expansion's honest no-stage stands)
- make poc test runtime -> exit 0 (32 runtime PASS / 0 FAIL; make test
  24 tests OK)

PROPOSALS (files I do not own):
1. glm2-text-over-map: fix the doc comment in its untracked
   tests/glm_wave2/text_over_map_test.c line 4 —
   docs/fleet/outbox/glm2-town-palette.md should be
   docs/fleet/outbox/glm2-town-palette-check.md — before landing (doc
   links currently exit 2 on the live tree).
2. Roster owner (FLEET_WAVE44.md): mark glm2-real-tier2 and glm2-audit-r2
   as never-started/cancelled (zero output in tree+git), fold the two
   duplicate glm2-rsrc-localalloc-relaunch sections, and strike
   glm2-gameexe-widen2 / glm2-apple-ios-input as superseded.
3. Acceptance-index owner: 4 of 8 indexed acceptances are current_drift;
   currency refresh is theirs (this lane only reports it).
4. scale.py owner (carried from flag-policy): regenerate widen3-style
   corpus tables so the landed RECORD-ARTIFACT column appears.

NEXT: re-run this snapshot after the 9 RUNNING lanes land (round5 target
>=500 rows; sprite/text-over-map town composes are the next pixel-truth
milestones); add a wave-44 'record stage' kind to the gallery so future
dashboard runs can embed lane evidence instead of restating it.
