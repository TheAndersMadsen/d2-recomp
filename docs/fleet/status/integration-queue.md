# integration-queue — status (wave 11)

Updated: 2026-10-07 ~18:50 CEST

## Current task

Mechanical evidence triage for wave 11 integration: **DONE** (bounded deliverable).
`docs/fleet/INTEGRATION_QUEUE.md` produced from:

- all wave11 owner statuses + outboxes (boot-lead, lifter, adapters, win-ui,
  net-winsock, apple-shell, build-steward, naming; adapter-tests/media-maintenance/
  smoke-verifier have posted **no status yet**),
- all wave10 terminal statuses/outboxes + `build/wave11-predecessor-statuses.json`,
- `git status` (136 changed/untracked paths vs HEAD `80c922e`), file lists + mtimes.

No builds, no tests, no source edits, no git writes, no external research. All
verify commands in the queue are owner/steward-claimed; root must re-run them.

## Key queue verdicts (see INTEGRATION_QUEUE.md for full evidence)

- Commit-ready candidates: boot-lead BOOT_PROGRESS docs (A1); terminal wave10
  packages net-protocol (A2), abyss-harvest (A3), ios-portability (A4);
  audio-adapters (A5) blocked on mixer fix.
- Claimed-READY but superseded by later working-tree edits: adapters Batch A (B1),
  net-winsock sources (B2), asset-finisher list (B3) — owners must republish.
- Global blockers have wave11 owners now: sync/files test tables → adapter-tests
  (edits started 18:37, no status yet); mixer.c:504 GCC O1 → media-maintenance
  (mixer.c edited 18:35, no status yet).
- Ownership gaps flagged to root: mixer.h, fp80.h, difftest/*.py, wavfile/d2s/
  unitcomp/cine/mapview/storm_harness/softfloat, BOOT_FORECAST docs.

## Last verified result

```
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

$ git status --porcelain=v1 | wc -l      # at queue snapshot (~18:45): 136
156                                      # at 18:55: 113 untracked + 43 modified
```

The tree grew by ~20 paths while I triaged (sdl_audio.c published, sync/files tests
edited, more) — direct evidence the "in progress" classification in queue §C is live.
This drift is from other owners' concurrent work, not from me (my change is 3 docs).

## READY TO COMMIT

- docs/fleet/INTEGRATION_QUEUE.md
- docs/fleet/status/integration-queue.md
- docs/fleet/outbox/integration-queue.md

Verify commands for root:

    python3 tools/repo_guard.py tree
    # → clean, 0 violations (my change is docs-only)
    grep -c '^## ' docs/fleet/INTEGRATION_QUEUE.md    # → 10 (sections A–J)
    grep -c '^### ' docs/fleet/INTEGRATION_QUEUE.md   # → 8 (packages A1–A5, B1–B3)
    git status --porcelain=v1 -- docs/fleet/INTEGRATION_QUEUE.md \
        docs/fleet/status/integration-queue.md docs/fleet/outbox/integration-queue.md
    # → exactly these 3 untracked files

Honest limitations: I did not execute any package's tests, so every PASS quoted in
the queue is an owner/steward claim with a named log path, not my measurement.
Mtimes prove editing activity but not authorship; authorship is inferred from
FLEET_WAVE11.md ownership plus each owner's status. The queue is a snapshot as of
~18:45 CEST; owners still editing (boot_probe, mixer, sync/files tests) will make
parts stale by the time root reads it.

## NEXT

Root: commit the three files above, then process the queue top-down — A2/A3/A4 are
the safest first commits (terminal owners, corroborated green, files quiescent since
18:21); wait on B1/B2 republish; watch for adapter-tests and media-maintenance
status files to clear F1/F2, then re-run the §I full gate.
