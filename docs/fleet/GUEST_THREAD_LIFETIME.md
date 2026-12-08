# Guest thread lifetime: detached child survives reset

2026-10-07 — w34-guest-thread-lifetime. Production read-only. The concrete
startup blocker is **confirmed**: `d2r_registry_reset()` can return with a
live guest child whose handle has been closed. It is not a guest-wide barrier.
This investigation closes the evidence gap, not the implementation gap in
[PRODUCT_RUNTIME_STARTUP](PRODUCT_RUNTIME_STARTUP.md). Keep product launch gated.

## Deterministic evidence

`tests/astra_wave34/guest_thread_lifetime_test.c` links the actual winshim,
address-space, CPU, PE and dispatcher implementations. Its authored target runs
through the real `d2r_thread_entry_hook` and `d2r_call_guest`; it does not fake a
thread group, TEB, allocator or guest-entry hook. A condition-variable handshake
holds the child inside that target. Main closes the handle, verifies both wait
and exit-code lookup reject it, and calls real registry reset. Reset returns
before main releases the child; both child mappings remain present. No sleep or
elapsed-time guess establishes this ordering.

Two isolated invocations differ only in the target's final action: an authored
stdcall return or real `d2r_ExitThread(73)`. A GNU linker wrapper on pthread_create
calls the original pthread_create with an outer observer. It neither changes
CloseHandle's real pthread_detach nor intercepts reset, join, unmap or dispatch.
Its outer pthread cleanup handler verifies that dispatch current CPU is NULL,
TEB has rebound to native storage, and guest stack and TEB are unmapped after
real trampoline/dispatch cleanup. That observation precedes possible TLS
destructors and native termination: **it is not a pthread join**. The test
retains arena and dispatch through standalone process teardown for this reason.
The wrapper supports exactly one worker per invocation, not concurrent creates.

Each invocation has five-second condition deadlines, a twelve-second alarm,
and a fifteen-second external timeout. Only the fixture process is bounded;
no shared process is signalled. Calling reset while this deliberately held
worker exists violates reset's documented post-guest-work precondition; that
is intentional characterization of the proposed misuse. No guest allocation
or instruction resumes concurrently with reset. Do not use this ordering as a
production teardown recipe.

GCC and Clang, C11, `-Wall -Wextra -Werror`, both compile cleanly. Each prints:

```
CONFIRMED: reset returned with detached child held live; TEB/stack mapped
PASS: return cleanup unbound TEB, unmapped stack/TEB, restored CPU
```

The explicit exit invocation prints the same confirmation and:

```
PASS: exit cleanup unbound TEB, unmapped stack/TEB, restored CPU
```

Exact commands are in [status/w34-guest-thread-lifetime.md](status/w34-guest-thread-lifetime.md).
Frozen source and SHA-256 manifest: `build/w34-guest-thread-lifetime/probe-jjsxqipf/source`
and `inputs.json`. All 56 frozen inputs matched live files at verification.
No game archive, generated game source, PE or game assets were needed.

## Actual ownership and admission

In frozen `runtime/src/winshim.c`:

- `d2r_CreateThread` holds recursive `g_shim_lock`, chooses an empty slot in the
  32-entry `g_threads` table, creates stack/TEB and a control block with two
  references (table and trampoline), starts the pthread, then publishes the
  table entry. There is no process admission-closed state. The runnable child
  may begin before CreateThread returns; finish needs the same shim lock.
- `thread_close_public` takes shim lock then `t->mtx`. It removes the table
  entry for every close. Finished children, or children whose pre-start resume
  gate has not opened, are joined outside shim lock; closing the latter cancels
  their pre-start gate. Running children are detached, retain the trampoline
  reference and continue. This pre-start-close behavior is current shim policy,
  not Windows handle-close equivalence.
- `thread_finish` unbinds the TEB and clears `g_cur_thread`, releases stack/TEB,
  then sets `exited` and exit code under `t->mtx`, broadcasts and drops the
  trampoline reference. Exit notification therefore follows attempted guest
  resource cleanup, but does not establish native-thread termination.
  Persistent unmap failure retains allocation authority; a detached worker has
  no remaining public owner able to retry it. Successful-unmap fixture results
  are not persistent-failure acceptance.
- `d2r_registry_reset` removes and joins only table entries, cancelling only
  their pre-start gate. A running tracked child can block it indefinitely.
  A detached child is absent. Reset then clears VM/piece/TEB allocation records,
  thread-ID counter and process state despite that child's continued existence.
  It neither closes admission nor prevents another CreateThread during its
  unlock/join/relock interval. Count-zero or table-empty sampling is insufficient.

The sync adapter `a_CreateThread` calls this same public function, then updates
priority bookkeeping. `a_ExitThread` calls real ExitThread. No native
`_beginthreadex` implementation is exposed in runtime/platform sources.
`metadata/crt/crt_functions.toml` identifies `__beginthreadex` at `0x0068a6da`
as **keep-lifted**. Separately read metadata `metadata/boot/menu_path.toml`
records a candidate CreateThread reference at `0x0068a759` in that function,
with argument 3 explicitly unconfirmed. This metadata supports investigating
that route; it does not prove dynamic CRT startup/cleanup behavior. The fixture
exercises the public native CreateThread seam, not lifted CRT or import
marshalling. The boot owner must establish the actual lifted wrapper path in
its accepted closure before claiming all `_beginthreadex` children are covered.

## Exact implementation proposal (not implemented here)

Assign production ownership before changing these files. A bounded first
implementation belongs in `runtime/src/winshim.c` and its public header:

1. Add a process execution-membership list independent of `g_threads`, with an
   owner/generation and a retained group reference for each admitted child.
   Use the existing shim lock for admission state, list insertion/removal and
   handle-table mutation; preserve shim-lock-before-thread-mutex ordering.
   Acquire membership before pthread creation can run guest code, and unwind
   it on every failed creation. Closing a handle drops only its handle reference.
   Group-managed workers remain joinable even after a running handle is closed.
   Record a unique join owner so close/reset/group reap cannot double-join.
   This also requires retained records for completed-but-unreaped workers.
2. Proposed APIs: `d2r_thread_group_close_admission(owner)`,
   `d2r_thread_group_request_stop(owner)` and
   `d2r_thread_group_try_reap(owner, result)`. Bind the owner while runtime is
   prepared and serialize that binding with process-token ownership. Validate
   the owner on every operation. Closing admission and registration must share
   the shim lock, so a concurrent create either has recorded membership or is
   rejected before guest execution. Capture stop/first exit code once per owner.
3. Stop snapshots/pins members under shim lock, marks cancellation/wakes
   pre-start gates under thread mutexes, then releases locks before any wait.
   Running children need cooperative dispatch safe points and interruptible
   guest waits/I/O; existing `t->cancel` is insufficient after entry. Never use
   pthread_cancel or termination as normal product cleanup. The requesting
   child must not join itself or wait for the primary worker to join it.
4. Child finish records guest-resource cleanup status without discarding group
   membership. The primary worker reaps completed children outside all runtime
   locks with exactly one pthread_join per native worker, then removes group
   membership and releases the group reference. Keep failed-cleanup records
   and arena authority for retry. Report quiescence only with admission closed,
   no unreaped members, all TLS/native joins complete and cleanup settled.
   A BUSY/error result keeps the owner graph alive. Registry reset remains
   post-quiescence hygiene, preferably with an enforced precondition.

Same-thread exit additionally needs changes in dispatch, kernel32 process and
callback/lock owners; it cannot be implemented as a hook-only longjmp:

- `kernel32_process_adapters.c:process_exit` publishes process exit then calls
  a nonreturning hook (or exits the host). Hook installation uses a plain user
  pointer alongside an atomic function pointer; install/reset only before/after
  guest execution. Current multiple requesters overwrite the exit code. The
  new owner must define and atomically publish one consistent first-request
  result, close admission, request stop and transfer control on the requesting
  thread. Never jump into another thread's stack or return to guest ExitProcess.
- Establish a per-thread execution boundary for primary and children before
  guest entry, with owned CPU, saved current-CPU context, exit reason/code and
  cleanup ledger. A child's boundary routes through normal thread_finish and
  the group's eventual join; the primary boundary returns through the session
  callback after reaping children. `pthread_exit` on the primary bypasses
  session completion. Direct pthread_exit in the process hook also bypasses
  winshim thread_finish, unlike real d2r_ExitThread.
- Prefer structured propagation through guest dispatch and native callback
  boundaries. If using setjmp/longjmp, only jump to a boundary on the same
  thread when audited unwind depth is safe. Do not cross registered
  pthread_cleanup regions and expect them to run: `d2r_call_guest` restores
  `t_cur` with pthread cleanup, and `d2r_thread_entry_hook` frees its CPU there.
  A new explicit unwind ledger/structured boundary must replace or honor those
  obligations, restore nested resolver current-CPU state and settle admission
  scopes; raw longjmp skips them.
- Audit/block unsafe transfer at each native callback boundary. Concrete
  existing blocker: USER32 `d2r_ShowWindow`, `d2r_DestroyWindow` and
  `apply_window_rect` hold recursive `g_lock` across `send_internal` into guest
  WndProc. An exit there can strand that lock. Refactor callback invocation to
  pin state and release the lock with revalidation afterward, or install
  explicit structured cleanup for each acquired recursion level and partial
  operation. Track callback depth (`user32_adapters.c:t_depth`) during unwind.
  Do not simply return normally from ExitProcess to postpone the exit.
  *Update 2026-12-07:* the shim no longer holds `g_lock` while a guest WndProc
  or TIMERPROC runs (`guest_wndproc` in `user32shim.c`), so an exit inside a
  callback cannot strand that lock any more. The callback-depth and
  partial-operation obligations in this item are unchanged.
- Other mandatory exclusions: winshim `g_shim_lock`, thread mutex/condition wait
  ownership, sync-adapter `g_mu`/event primitives, dispatch `g_mu`, CPU x86 LOCK
  (`t_owns_lock`) and active arena recovery scopes. Dispatch releases `g_mu`
  before calling a shim, but nested callbacks can still own outer locks.
  `d2r_trap` only releases the CPU LOCK; it is not a general safe-exit cleanup.
  Guest-held critical sections and blocked external I/O also need an explicit
  process-stop policy. No exhaustive lock/callback audit is claimed here.

Acceptance for those future owners: close-handle must leave group membership;
closing admission must race safely against create; detached child normal return
and ExitThread must be natively joined; child-origin ExitProcess must unwind
only itself and notify primary; WndProc-origin exit must release recursive
locks and callback state; stop during waits must wake; failed unmaps must retain
ownership. The current characterization should then change to require the real
new barrier, rather than inventing a test-only group.

## Limits and coordination

No production changes, global aggregate, canonical rebuild, game launch,
privatebuild, generic status, git writes, installs, schedules or subagents.
Per task restrictions `make poc test runtime` was not run. No Apple/SDK,
sanitizer, restart, process-exit hook or lifted `_beginthreadex` execution claim.
Only the two focused detached-child paths were run once per compiler.
Current active ownership comes from the task brief (w33runtimeprepare,
w33combatobservation, w34buildmedialanes), superseding historical owners in
PRODUCT_RUNTIME_STARTUP. No applicable AGENTS.md was found in repository or
physical ancestors. Proposals are routed through this agent's own outbox.
