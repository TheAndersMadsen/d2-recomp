# w50-status-refresh

Current task: wave-50 milestones/status refresh. DONE.

Refreshed [VERIFIED_MILESTONES.md](../VERIFIED_MILESTONES.md) from the
snapshot base `e8efe46` (root integrated further wave-50 lane commits
while this task ran — `8347aaa`, `3f6c5c8`, `bef575b`, `1e6d6b1`,
`00943ca` at last check; named in the docs, not counted): added
milestone 22
(fresh-archive boot chain W47 menu → W48 Select Hero Class; W49 character
creation explicitly NOT counted; the nine committed verification groups
`fa82142`/`f85792a`/`950e671`/`57cfbb6`/`8ea92af`/`f743ae4`/`1a05cba`/
`a6d5c22`/`e8efe46`), updated the stale ownership/liveness pointers in
"Explicitly not yet verified" (XP66 reload, device, audio production,
worker rollback, whole-tree green, aggregate, excel, asset decode) and
added two bullets (character creation, DCC schema-2). Milestones 1–21 and
all other prose byte-preserved. Created [W50_STATUS.md](../W50_STATUS.md)
as the per-lane snapshot. Docs only; no new tests; no boots; no
compilers; no git writes; inherited dirty changes preserved.

## READY TO COMMIT

- docs/fleet/VERIFIED_MILESTONES.md (modified)
- docs/fleet/W50_STATUS.md (new)
- docs/fleet/status/w50-status-refresh.md (this file)
- docs/fleet/outbox/w50-status-refresh.md (new, no open requests)

## Verify commands for the orchestrator

    python3 build/w50-status-refresh/check_links.py
    python3 tools/repo_guard.py tree
    git diff --check

`check_links.py` re-validates every markdown link and every cited
evidence path in the two refreshed docs (log:
`build/w50-status-refresh/verify-log.txt`).

## Key numbers bound in this refresh (all from owners' published statuses)

- Boot: W47 menu 3,929 GDI presents / 360,194,234 imports / rc4 timeout;
  W48 Select Hero Class 12/12 steps / presents 300-366-566 / final 3,838;
  archive `527cdcff…` ≠ accepted `7fcfcedf…`; W49 not counted (status
  "active").
- TBL `f743ae4`: actual C named lookup 24,238/24,238 (six tables).
- x87 `1a05cba`: 53+5=58 tests pass; original FAIL retained.
- PL2 `f85792a`: exact sizes + explicit layout; review clean.
- DT1 `8ea92af`(+`57cfbb6`): 76 v4.1 tiles missing, 0/76 recovered, no
  oracle.
- DCC `fa82142`: schema-2 verified = 3 files / 480 frames; 14,402/14,405
  pending.
- Audio `e8efe46`: de8b899 pair registered (4 lanes) + W48 compose
  fixture, zero production callers — not activation.
- Excel `a6d5c22`: slot-keyed linkers; three golden tables only.
