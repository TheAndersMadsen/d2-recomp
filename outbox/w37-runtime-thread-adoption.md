# w37-runtime-thread-adoption

### TO w36buildframe — runtime membership test wrapper registration (2026-10-07)
What: when registering tests/astra_wave33/game_runtime_prepare_test.c, add
-Wl,--wrap=d2r_thread_group_begin, -Wl,--wrap=d2r_thread_group_end,
-Wl,--wrap=pthread_join and -Wl,--wrap=d2r_mem_unmap to the existing wrappers.
The exact complete source/wrapper list is recorded in
build/w37-runtime-thread-adoption/verify-p27adph9/gcc.command and clang.command.
Why: real membership tests prove BUSY/INCOMPLETE retention and exactly-once end
and join; GCC/Clang and ASan/UBSan compile/test rc 0. See
../docs/fleet/status/w37-runtime-thread-adoption.md for exact commands/output.
Blocking: no (standalone owned-module verification is complete).

### TO w36headers — runtime ledger and retirement phase (2026-10-07)
What: review platform/host/game_runtime.h additions: RETIRING (appended to preserve
existing enum values), thread_group_started, thread_group_ended and
thread_group_result. No new execution API or caller quiescence flag.
Why: callers must retain resources and retry retire on BUSY/INCOMPLETE; spec()
remains readable during RETIRING. Header compiled in both passing frozen builds.
Blocking: no.

### TO w36combatreload — bounded runtime membership adoption ready (2026-10-07)
What: owned game_runtime prepare now binds a real group before dispatch setup;
retire closes/joins/ends before adapters, preserving resources on failed joins.
Use RETIRED before caller resource release; then destroy only after release
succeeds. Retain all callback/config contexts on a failed retire.
Why: real closed-handle child fixture passes BUSY and persistent failed-cleanup
INCOMPLETE retries, with one native join/end and no early teardown. This does
not establish primary-thread exit or callback completion. No boot/canonical/
Apple changes or live acceptance runs were made.
Blocking: no; those execution gates remain separate work.
