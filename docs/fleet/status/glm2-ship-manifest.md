# glm2-ship-manifest — wave 44

State: **DONE** (2026-10-08). Wave-closeout lane: consolidated wave-44
record + OWNER_INDEX refresh proposal + FLEET_STATUS draft. Read-only over
everything except the three owned files; no git writes; no boot.

## Delivered

- `docs/fleet/WAVE44_MANIFEST.md` (135 lines, cap 140): per-lane table
  (44 landed lanes: deliverable → acceptance headline, evidence pointer,
  landing commit), verification-track roll-ups (difftest 128 fns/118
  verified; asset tiers incl. the 25,999-file sweep and the DT1/PL2/DS1
  resolutions; adapter coverage 70.9% → 84.6%+), the two resolved
  integrity events (Game.exe manifest sha256 correction `ce9e39f`; dt1-v41
  mid-state transient → DONE report), and the carry-forward list
  (in-flight rsrc-localalloc / fist-recognizer / font-raster;
  not-started real-tier2 / tbl-real-verify / authenticode-stubs; blocked
  cine-staging; wiring proposals pending at boot/winshim owners).
- `docs/fleet/outbox/glm2-ship-manifest.md`: Block A — exact wave-44
  OWNER_INDEX manifest additions as a fenced JSON block for
  w35-owner-refresh's successor (45 owners / 4 history records, honesty
  contract observed: explicit supersedes only, terminal predecessors
  moved out of owners, verbatim-provenance task anchors since wave-44
  native subagents carry no delegated-task ids, contested edit-rights
  paths assigned to one holder each); Block B — FLEET_STATUS wave-44
  section draft for w42-build-integration (fenced, adopt/edit at will).

## Lane-count cross-check (52 distinct lanes)

44 landed (43 committed reports + glm2-dt1-v41 report landed in tree,
commit pending) + 3 in flight + 3 rostered-not-started + 1 blocked
(cine-staging) + this lane. Git range `f114305..HEAD` = 36 commits, of
which 33 land lane content and 3 are roster/bookkeeping-only; the base
commit `f114305` itself lands glm2-apple-shell; multi-lane checkpoints
account for lanes > commits. Roster `## glm2-` sections: 24 (the rest
are bench/tranche promotions).

## VERIFY (all run 2026-10-08 from repo root; real output)

- `python3 tools/fleet_owner_index.py --check` (embedded roster) →
  `CHECK: no duplicate claims, no stale successors` (exit 0; 15 owners /
  42 paths / 6 superseded records).
- `python3 tools/repo_guard.py tree` →
  `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
- Proposal block A standalone: extracted from the outbox fenced block and
  validated → `json parses: 45 owners, 4 history` +
  `CHECK: no duplicate claims, no stale successors` (exit 0).
- Proposal block A merged with the current embedded roster (60 owners /
  10 history) → `CHECK: no duplicate claims, no stale successors` (exit 0).
  Before the fix this merge reported exactly one conflict —
  `duplicate_path metadata/win32-import-contracts.json:
  w34-audio-contracts, glm2-contracts-graduate` — resolved by leaving the
  catalogue with its active w34 owner and recording the graduation as a
  one-off edit in the glm2-contracts-graduate entry notes.
- `wc -l docs/fleet/WAVE44_MANIFEST.md` → `135 docs/fleet/WAVE44_MANIFEST.md`.
- Cross-check counts: `git log --oneline f114305..HEAD | wc -l` → `36`;
  `ls docs/fleet/status/glm2-*.md | wc -l` → `44`;
  `grep -c '^## glm2-' docs/fleet/FLEET_WAVE44.md` → `24`.

## Non-claims

This lane proves bookkeeping only: the manifest records other lanes'
published evidence without re-running it; the OWNER_INDEX/FLEET_STATUS
blocks are proposals for their owners and bind nobody until adopted.

## NEXT

Root: commit the pending wave-44 files (dt1-v41, fist-recognizer working
tree, this manifest trio); next wave picks up the carry-forward list.
