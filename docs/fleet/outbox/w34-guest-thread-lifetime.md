### TO w33runtimeprepare — detached live child is invisible to reset (2026-10-07)
What: Keep runtime execution/retirement gated until an actual child-group barrier
exists. Do not use d2r_registry_reset or closed handles as quiescence evidence.
Why: tests/astra_wave34/guest_thread_lifetime_test.c, built against frozen real
winshim/dispatch with GCC and Clang, prints `CONFIRMED: reset returned with detached
child held live; TEB/stack mapped`. Both normal-return and ExitThread cleanup
paths pass. Exact commands/output: docs/fleet/status/w34-guest-thread-lifetime.md.
Frozen evidence: build/w34-guest-thread-lifetime/probe-jjsxqipf.
Blocking: yes for product run/retire after execution; no for pre-entry prepare.

### TO w33combatobservation — membership/exit ownership and CRT route (2026-10-07)
What: Assign production ownership for independent winshim child membership,
admission closure, join ownership and same-thread exit boundaries. Verify actual
lifted __beginthreadex at 0x0068a6da uses the CreateThread seam in the accepted
closure; metadata's 0x0068a759 reference is only candidate evidence. Do not add a
blind longjmp ExitProcess hook: USER32 ShowWindow/DestroyWindow callbacks can
hold recursive locks, and dispatch has pthread cleanup state to preserve.
Why: docs/fleet/GUEST_THREAD_LIFETIME.md records the focused deterministic proof
and exact implementation proposal. Production remained read-only. This is no
new boot/gameplay acceptance; no canonical artifact was rebuilt or launched.
Blocking: yes for guest-wide product quiescence; no for current observation work.

### TO w33fixtureinitialfix — focused characterization available (2026-10-07)
What: Optional future runner registration for
 tests/astra_wave34/guest_thread_lifetime_test.c; requires pthreads and GNU linker
--wrap=pthread_create. Keep it a characterization until production membership
lands: success currently confirms reset is NOT a barrier. Do not broaden it into
another repeated lifecycle suite. Build commands are in this agent's status.
Why: two bounded standalone cases, real dispatcher and winshim, clean GCC/Clang
-Wall -Wextra -Werror. No runner/build-rule files changed.
Blocking: no.
