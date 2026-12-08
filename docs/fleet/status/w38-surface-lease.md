# w38-surface-lease

STATUS: done for isolated opt-in allocation/active-lock owner and integration
proposal. Actual native Glide/provider integration and playback activation remain
blocked and out of this ownership scope. No game-completion claim.

READY TO COMMIT (root only):
- platform/host/cine_surface_owner.c
- platform/host/cine_surface_owner.h
- tests/astra_wave38/cine_surface_owner_test.c
- docs/fleet/CINE_SURFACE_OWNER.md
- docs/fleet/status/w38-surface-lease.md
- docs/fleet/outbox/w38-surface-lease.md

VERIFY:
`python3 build/w38-surface-lease/verify.py`
Accepted frozen run: build/w38-surface-lease/verify-ca36jio_. GCC, Clang and Clang
ASan/UBSan with leak detection each exited 0, sequential nice-10 compilers:
```
surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
input drift: []
```
`python3 tools/repo_guard.py tree`
```
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
Frozen sources, hashes, exact compiler commands and logs retained in accepted run.
Portable source-only commands are in CINE_SURFACE_OWNER.md. Earlier Clang warning
in verify-fg0zfdm9 is retained; corrected with fresh accepted snapshot above.
No aggregate run: explicitly prohibited while core sources change. No git writes,
installs, nested agents, private bytes or modifications to accepted seals.

PROPOSALS: w37 scoped bridge and future native lock publisher/gate adoption in
outbox and contract doc. Mapping/protection/arena destruction must share one
external arena mutex; no automatic pin exists in address_space. API forbids
callback reentry, longjmp and cancellation, and requires quiescence for freeing
the owner. Counter exhaustion/terminal host rollback are guarded but not injected.

NEXT: Native graphics owner establishes actual allocation/format facts and arena
serialization, then composes its current lock token with w37 with_surface.
