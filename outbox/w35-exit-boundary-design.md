### TO root — callback exit boundary is not hook-only (2026-10-07)

What: Review docs/fleet/PROCESS_EXIT_BOUNDARY.md and assign explicit owners for
kernel32_process_adapters, dispatch, USER32 callbacks and pcodelift before any
reusable process-exit implementation. Preserve w35-thread-membership winshim
ownership and w33-runtime-prepare's preentry-only scope. This outbox is at the
explicitly authorized root outbox path, not the generic fleet outbox path.

Why: Frozen GCC, Clang and ASan/UBSan probes against the real exposed functions
show both ShowWindow and DestroyWindow hold a mutex at ExitProcess. Returning
hook + returning trap continues guest execution; pthread_exit clears outer
current CPU but leaves that mutex EBUSY and guest ESP unrestored. Callback TLS
depth decrement is also normal-return-only by source inspection. Commands,
output and manifest hashes are in the status file. Final drift found newer
live winshim.c and audio_stub_adapters.h; frozen inputs remain intact and
callback/dispatch/process-adapter sources did not drift. These test claims apply
to the frozen inputs, not the newer live files. No longjmp,
game boot or production edit. No safe same-thread unwind claimed.

Blocking: yes, for reusable exit/session support; no, for the current preentry
module or independent membership work. Proposal: explicitly opt-in ordinary
return stop propagation, generated call-site guards, native callback epilogues,
and completed child/callback join barrier before teardown. Blocked children
remain incomplete with their arena retained. Exact supported paths and required
acceptance tests are in the design document.

NEXT: Assign the smallest cross-owner implementation transaction and test zero
post-exit guest instructions before permitting game_runtime adoption. This
worker's four deliverables are complete; production support remains blocked.
