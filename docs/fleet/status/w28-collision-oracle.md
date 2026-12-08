# w28-collision-oracle — terminal research handoff

STATUS: done for scoped source audit/authored examples/oracle proposal;
independent original initialization remains unavailable within bounded inspection.
No claim of native/oracle parity or production fix.

Main finding: libd2 final materialization does not replay destructive live clears,
but its coll_allacts_verify.zig:79 explicitly targets ALL-ROOMS-ACTIVE REBUILT
goldens (free/reallocate grids after activation). Thus distinguish a deliberate
rebuilt-grid contract from observed retained-buffer semantics before alleging
oracle error. NearTileIndex models ordered selection/owner RNG and final swaps,
not a destination-grid collision journal. Final flag extras are another timing
loss besides shared-bit removal. Keep rebuilt gate; propose separate explicit
live-event contract, validated against independently initialized original state.

Read-only original replay: wave24 1942 instructions/23pages, wave25 1842/22;
both exact PE,334 written bytes,8GPR/7flags,clear25->stamp25->flags and negative
control pass. No fresh native/oracle map run. Prior immediate25/final50 preserved.
Existing golden is final output only; header diff2 has documented effective
Nightmare caveat. Wine/QEMU launchers absent PATH; generic difftest uses seeded
states/stubs. No independent seam state established; no broad absence claim.

12 authored tests pass, including all4096 four-bit old/new/retained-mask triples,
identical final records with different histories, explicit versus metadata-only
extra bits, disjoint/overlap/footprint controls. Not a game oracle replacement.
No game bytes tracked, runtime/harness edits, C/compiler, install, agents,
schedules, git writes, boot/canonical or aggregate runs. w26-registry-reload
retains boot/canonical; w26-build-finish retains aggregate/build rules.

## READY TO COMMIT

- docs/reversing/COLLISION_TEMPORAL_SEMANTICS.md
- tests/astra_wave28/test_collision_temporal_model.py
- docs/fleet/status/w28-collision-oracle.md
- docs/fleet/outbox/w28-collision-oracle.md

Private evidence/scripts/frozen sources:
`build/w28-collision-oracle/audit-cowx4ojz/` (ignored; not for commit).

## VERIFY

```sh
PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave28/test_collision_temporal_model.py
PYTHONDONTWRITEBYTECODE=1 nice -n 10 build/venv/bin/python build/w28-collision-oracle/audit-cowx4ojz/audit.py
python3 tools/repo_guard.py tree
```

Actual output:

```text
............
----------------------------------------------------------------------
Ran 12 tests in 0.015s

OK
local source snapshot: 7 pairs, drift []
wave24: 1942 exact-PE instructions, 23 pages, 334 bytes match; clear25 -> stamp25 -> flags; mutation detected
wave25: 1842 exact-PE instructions, 22 pages, 334 bytes match; clear25 -> stamp25 -> flags; mutation detected
retained golden: level30 present; collision rows only, no seam-entry registers/pages/event log; diff field [(1, 2)]
local launchers: {'wine': None, 'wine64': None, 'qemu-i386': None, 'qemu-x86_64': None}
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

PROPOSALS: explicit sample-contract labels and separate live collision journal
in reference owner scope; no parity-forcing patch. Full proposal in owned doc.
NEXT: obtain independently initialized version/data-matched original event/state
capture, then compare immediate, retained and explicitly rebuilt phases separately.
