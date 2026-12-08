# w12-queue — status

Updated: 2026-10-07 ~18:55 CEST. Agent: w12-queue (glm-5.3-flash). Owned:
`docs/fleet/INTEGRATION_QUEUE.md` + these two fleet files. Base HEAD `80c922e`.

## Current task

Wave12 refresh of the integration queue — **DONE** (bounded deliverable).

Inputs read in full: FLEET.md, fleet/README.md, FLEET_WAVE12.md,
FLEET_WAVE10.md, FLEET_WAVE11.md, predecessor status/outbox
(`docs/fleet/{status,outbox}/integration-queue.md`), the prior
INTEGRATION_QUEUE.md (incl. the root follow-up embedded at its top), and all
wave11 terminal statuses/outboxes posted after the wave-11 snapshot
(boot-lead, adapters, adapter-tests, media-maintenance, net-winsock, win-ui,
apple-shell, lifter, build-steward outbox, naming, smoke-verifier). No builds,
no tests, no peer edits, no git writes.

## What the refresh establishes

- **Nothing is committed**; root has not globally accepted any package
  (HEAD `80c922e`, 160 changed/untracked paths).
- F1 (sync/files stale tables) and F2 (mixer.c:504 GCC O1) are **cleared** by
  adapter-tests and media-maintenance terminal reports; previously failing
  lanes pass in build-steward's final aggregate snapshot
  `build/build-steward-wave11/20261007T164205Z-k6dmm5mg` (23/23, gcc+clang).
- **Hash drift check (my measurement, no mtime inference)**: live
  `runtime/src/winshim.c`, `tools/recomp/pcodelift.py`,
  `platform/host/boot_probe.c` and `build/game/libgame114b.a` byte-match the
  SHAs recorded in the adapters/net-winsock/lifter/boot-lead terminal reports.
  9/9 sampled sources in the steward final snapshot are byte-identical to the
  live tree, so that gate covers the terminal package bytes (bounded sample;
  root diffs its full `source-sha256.json` at commit time).
- Concrete integration order P1–P13 in five batches + gate G, with per-package
  evidence class (OWNER-CLAIM / ROOT-RERUN / CORROBORATED / SUPERSEDED),
  exact file lists, and dependencies (P6→P7→P8; P9+P10 together; P11 ABI break;
  P13 last).
- All former wave-11 blocker/supersession verdicts (A1-in-progress, A5 blocked,
  B1, B2, B3, F1, F2) are marked superseded with their replacements.
- Open root decisions carried: address_space writable-predicate owner,
  tracking naming's validator, the residual unowned-file set, FLEET_STATUS.md
  staleness.

## Last verified result

```
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

$ sha256sum runtime/src/winshim.c tools/recomp/pcodelift.py
749aff3752380125f351c985e51abb4c6b27d77aa3aacbcab0dfb6195ad4202f  runtime/src/winshim.c
a89260a928f6d15216873445b60ce48c6e4c7e7f22e1f1cf24f72b5bfb36f03b  tools/recomp/pcodelift.py
# both equal the terminal-recorded SHAs (adapters/net-winsock, lifter)

$ tail -n 343 docs/fleet/INTEGRATION_QUEUE.md | diff - /tmp/opencode/w11-queue-verbatim.md && echo APPENDIX VERBATIM OK
APPENDIX VERBATIM OK        # wave-11 triage preserved byte-for-byte

$ $ wc -l docs/fleet/INTEGRATION_QUEUE.md
699                         # 356 new + 343 verbatim appendix
$ grep -c '^\*\*P[0-9]' docs/fleet/INTEGRATION_QUEUE.md
13                          # packages P1-P13
```

## READY TO COMMIT

- docs/fleet/INTEGRATION_QUEUE.md
- docs/fleet/status/w12-queue.md
- docs/fleet/outbox/w12-queue.md

Verify commands for root:

```
python3 tools/repo_guard.py tree                 # clean, 0 violations (docs-only change)
git status --porcelain=v1 -- docs/fleet/INTEGRATION_QUEUE.md \
    docs/fleet/status/w12-queue.md docs/fleet/outbox/w12-queue.md
    # exactly these 3 paths (queue+status untracked, outbox untracked)
grep -c '^\*\*P[0-9]' docs/fleet/INTEGRATION_QUEUE.md  # → 13 (packages P1-P13)
grep -c '^## [0-9]' docs/fleet/INTEGRATION_QUEUE.md    # → 7 (refresh sections 1-7)
tail -n 343 docs/fleet/INTEGRATION_QUEUE.md \
  | git hash-object --stdin                      # → 91c8e17e70660155ffd7a41db06b3182c27102dd
                                                 # (verified equal to the pre-refresh wave-11 file)
```

## Honest limitations

- I executed none of the packages' tests. Every PASS in the queue is tagged
  OWNER-CLAIM, ROOT-RERUN or CORROBORATED with its source; none is my
  measurement except the SHA256 drift checks and repo_guard/grep commands
  above.
- Mtimes were used only to bound snapshot validity (all P1–P13 file mtimes
  precede their owners' terminal postings). They never imply acceptance.
- The steward snapshot sample-hash match is 9 files, not the full manifest.
- The queue is a ~18:52 CEST snapshot of a moving tree (136→160 paths since
  18:45); root must re-check `git status` per file at staging time.
- The wave-11 appendix is verbatim and intentionally contradictory with the
  refresh where superseded; the banner says the refresh wins.

## NEXT

Root: commit P1–P5 (batch A) first, then B/C/D/E in order, then gate G; decide
§6 items (address_space predicate owner, validator tracking, residual orphans).
w12-boot owns any further actual boot after root accepts the tree.
