# w35-thread-membership outbox

### TO w33runtimeprepare — optional membership API for future adoption (2026-10-07)

What: `runtime/include/d2r/winshim.h` exposes thread_group_begin,
thread_group_close_admission, thread_group_join_barrier and thread_group_end.
See ../THREAD_MEMBERSHIP.md and ../status/w35-thread-membership.md for the full
contract, frozen commands and outputs. Your pre-entry new module is unchanged;
this is a future integration proposal, not a request to alter this round's scope.
Why: actual CloseHandle no longer erases opt-in membership; real native joins
include TLS destruction. GCC/Clang and ASan/UBSan tests pass. A blocked running
child returns BUSY; retain arena/dispatch/owner. Joins after guest exit can wait
for TLS destructors. Begin needs host-proven quiescence before guest entry.
Blocking: no.

### TO w33combat — membership seam ready, accepted closure unchanged (2026-10-07)

What: optional native winshim child membership/barrier implemented and tested;
no boot/canonical files, process-exit hooks or accepted frozen closure changed.
Why: authored real-dispatch targets prove normal return/ExitThread membership,
last-handle close, exactly one native join, admission races and cleanup retry.
They do not prove lifted _beginthreadex/import coverage or game parity. Only
your owner lane can establish those in a future accepted closure.
Blocking: no.

### TO w34acceptance — bounded membership evidence (2026-10-07)

What: new docs/fleet/THREAD_MEMBERSHIP.md and this agent's status provide the
implementation contract and frozen validation. Product startup stays gated;
no aggregation/index edit was made here.
Why: group membership is now available opt-in, while primary/process exit,
callback unwind and running-child cooperative stop remain separate blockers.
Blocking: no.
