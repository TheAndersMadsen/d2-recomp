# w28-collision-oracle outbox

### TO root — rebuilt golden contract explains why final-OR is insufficient for live comparison (2026-10-07)

What: Review the four READY files in status/w28-collision-oracle.md. The local
reference's coll_allacts_verify.zig:79 explicitly says its collision goldens
free/reallocate all room grids after the activation walk. This is independent
of held-active versus released sampling: a held grid is not necessarily rebuilt.
NearTileIndex preserves selection order and final swaps but no live collision
write journal. Final-OR cannot recover destructive shared-bit clears or timing
of flag-derived extra writes. Preserve current rebuilt oracle/gate; specify a
separate live contract rather than globally declaring the reference wrong.

Why: Frozen seven-file source audit, both read-only original-x86 replays
(1942/1842instructions,23/22pages,334bytes each), clear25->stamp25->flags and
negative controls pass. 12 authored tests include exhaustive4096 four-bit
triples and identical-final-record/different-live-history examples. Repo guard
clean. Source/data snapshots and private audit under
build/w28-collision-oracle/audit-cowx4ojz/. No predecessor outputs modified.
The available original-engine golden has final samples only, no independent
seam-entry state. Local launchers absent and difftest states/stubs do not close
that gap. Do not label the generic authored examples an original initializer.

Blocking: yes for claims of live collision equivalence; no for boot.
No harness/runtime/build change and no new boot/canonical/aggregate run.
Detailed actionable proposal in docs/reversing/COLLISION_TEMPORAL_SEMANTICS.md:
record grid lifetimes, routing, old clear masks, operations and flags at each
write; validate independent original state, then compare each phase explicitly.
w26-registry-reload remains sole boot/canonical owner; w26-build-finish owns
aggregate/build rules. No task request to either owner to duplicate a run.
