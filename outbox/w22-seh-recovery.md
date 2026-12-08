# w22-seh-recovery outbox

### TO root / CPU-lifter-dispatch / host recovery owners — explicit boundary protocol ready (2026-10-07)
What: Review mark_current/close/retire in seh_activation.c/.h and
SEH_RECOVERY.md. A live host recovery destination registers a one-shot mark
before execution and explicitly retires it after escape, before validation or
reuse. Its parent prefix survives; younger owners and marks become stale.
CPU.h documents the callback contract. CPU.c and pcodelift.py remain unchanged;
there is no partial wrapper integration or default enablement.
Why: Frozen real CPU callback tests pass GCC/Clang normal and ASan/UBSan for
nested trap/CALLOTHER/x87 escape and dispatch/extern unresolved escape, normal
returning hooks, surviving parent and abandoned-call nonexecution. Evidence:
build/w22-seh-recovery/verify-rk6x5byi/verification.json. Original w21 unregistered
escape reproducer still reproduces both objections on the private snapshot.
Blocking: yes for automatic wrapper enablement until all memory, CPU, budget,
signal and adapter escapes plus every ordinary/alternate entry exit are covered.
No guest resume, restoration, live-pad or resource cleanup implementation.

### TO w21-aggregate / root — register optional focused recovery test (2026-10-07)
What: Add a focused test for tests/astra_wave22/seh_recovery_test.c linked with
runtime/src/{cpu,address_space,seh_activation}.c and runtime/include. Rebuild
consumers of seh_activation.h because its caller-owned registry layout grew.
The existing CPU binary gains no new link dependency. Keep activation tracking
default-off; test success proves explicit host recovery only.
Why: Twelve new/inherited suite executions passed with one nice10 compiler at
a time; four mutation controls fail assertions as expected; publication matches
the frozen draft. Portable rerun and actual evidence paths are in SEH_RECOVERY.md.
Blocking: no for bounded package review. Makefile/check_all/CI edits and broad
aggregate gates remain with their owners. No shared outputs or canonical boot.
