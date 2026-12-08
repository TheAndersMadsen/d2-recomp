# Opt-in guest thread membership

2026-10-07 — w35-thread-membership. Implements the bounded membership part of
[GUEST_THREAD_LIFETIME](GUEST_THREAD_LIFETIME.md) in real winshim. Default game
behavior remains unchanged. This is not product startup or process-exit closure.

## Host API and ownership

Before any guest entry, with host-proven process quiescence, call
`d2r_thread_group_begin(mem, &owner)`. The nonzero 64-bit generation token is
host-only. One process group exists; tokens never reset/reuse. Begin rejects an
existing group or public thread handles. It cannot discover previously detached
unmanaged workers: the host must prove those have terminated before binding.
Bind/end/reset must be serialized by the future host process owner. Binding does
not install hooks or change the primary worker's execution boundary.

`d2r_thread_group_close_admission(owner)` closes admission under the same shim
lock used for CreateThread registration. A concurrent create either registers
before closure or fails with ACCESS_DENIED before launching a native child.
Closure is idempotent for the current token. While bound, creation for another
arena also fails. Failed pthread creation unwinds membership; inherited VM
allocation/unmap failure policy is unchanged.

`d2r_thread_group_join_barrier(owner)` requires closed admission. It returns:

- `D2R_THREAD_GROUP_COMPLETE` (0): all admitted children were natively joined,
  including TLS destructors, and their stack/TEB cleanup has settled.
- `D2R_THREAD_GROUP_BUSY` (1): admission remains open, at least one member has
  not exited, a join is already owned, or a member would join itself.
- `D2R_THREAD_GROUP_INCOMPLETE` (2): native join or resource cleanup failed;
  retained records and allocation authority remain for retry.
- `D2R_THREAD_GROUP_INVALID` (-1): zero, stale, or different token.

The barrier checks all members before claiming any joins. Once all have exited,
its pthread_join calls can wait for native TLS destruction. This is not a timed
or nonblocking barrier. Call without runtime/host locks required by native
cleanup. Never externally cancel the joining host thread. BUSY/INCOMPLETE must
retain the arena, dispatcher, owner, and other dependencies. A blocked running
child remains BUSY indefinitely; no cooperative running-child stop is claimed.

`d2r_thread_group_end(owner)` succeeds only with admission closed and no retained
members. It invalidates the token and restores default admission. Keep host
entry serialized through end/reset. `d2r_registry_reset()` while any group is
bound returns without clearing state and sets ACCESS_DENIED; it is not an
alternative to the barrier. After end, reset remains ordinary post-work hygiene.

## Lifetime and handle semantics

Each admitted child acquires a list reference before pthread creation, separate
from the public handle and trampoline references. The list is not limited by
32 reusable public handle slots. Closing a running handle invalidates guest
wait/exit-code lookup immediately but leaves the native child joinable and its
membership retained. Finished/pre-start-suspended close preserves existing
join/cancel behavior when it can own the join; concurrent barrier ownership
allows close to drop the public handle without joining twice. Pre-start cancel
only wakes the existing suspended gate. No pthread_cancel or longjmp is used.

The shim lock guards admission, list membership, native-valid state and join
claims. Thread mutexes guard exit state and references; lock order remains shim
then thread. A closer retains its removed handle reference until its operation
ends. The barrier retains the whole list until every join/cleanup attempt ends.
No runtime lock spans pthread_join. Successful joins clear native-valid so a
cleanup retry never joins twice. On partial failure the entire list remains
owned. Empty completion stays under shim lock, atomic with owner end/begin.

Normal return and real ExitThread both use existing cleanup and dispatch unwind.
Public exit signaling still precedes native termination; only the new barrier
adds that stronger guarantee. Completed open handles remain valid until closed
or reset. The no-group detach/reset path is deliberately unchanged, including
the previously confirmed misuse hole when reset is called with a live detached
unmanaged child. There are no process-exit hook edits.

## Evidence and limits

`tests/astra_wave35/thread_membership_test.c` links real winshim, dispatch, CPU,
PE and address-space sources. Authored guest targets run through the real
thread-entry hook. Condition handshakes hold live children; no elapsed-time
heuristic establishes lifetime ordering. GNU linker wrappers only observe native
create/join, install a held TLS destructor, and inject native-create/unmap
failures. They do not replace membership, close, reset, dispatcher, or barrier.

Four bounded modes cover normal return, ExitThread, persistent exit-unmap failure
followed by successful cleanup retry without rejoin, and CloseHandle concurrent
with a barrier already in native join. Every mode checks closed-handle rejection,
self-barrier BUSY, open-admission BUSY, stale tokens, reset refusal, failed-create
unwind, 64 simultaneous admission/closure races and 40 retained completed records
across handle-slot reuse. Sequential admitted-child and post-closure rejection
checks cover both admission orders deterministically; race winner counts vary.
The TLS handshake proves the barrier cannot complete at guest-exit notification.

GCC/Clang C11 -Wall -Wextra -Werror pass; inherited winshim tests pass with both.
Clang ASan/UBSan passes all four modes. Leak detection is disabled: the fixture
retains global arena/dispatch until standalone process exit. Five-second condition
deadlines, a 20-second process alarm and 25-second external test timeout bound
the fixture; they do not imply a bounded production barrier. No TSan, Apple,
lifted CRT/import-marshalling, device, restart or game parity claim.

Exact frozen commands, outputs and hashes are in
[status/w35-thread-membership.md](status/w35-thread-membership.md). The
w33runtimeprepare pre-entry new module remains separate and unchanged. Future
adoption must bind before entry and retain the entire dependency graph on
BUSY/INCOMPLETE; same-thread process exit, callback unwinding and running-child
cooperative stops remain separate work. The w33combat accepted boot closure is
unchanged, and no canonical/global build was run.
