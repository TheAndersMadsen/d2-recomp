# Guest SEH: bounded scope unwind and first-pass chain dispatch

Wave12 recovery (2026-10-07): no predecessor `seh.h`, `seh.c`, `seh_test.c`,
`SEH.md`, `status/seh.md` or `outbox/seh.md` exists in this worktree, and none
is tracked. The retained private `build/seh/tools/seh_survey.py` and
`build/seh/survey-1/seh_survey.json` are survey artifacts, not a runtime.
No predecessor implementation or acceptance result can be claimed recovered.
The lifter's original landing-pad proposal and wave11 response remain in
`docs/fleet/outbox/lifter.md`; the response explicitly leaves it unresolved.

## Implemented contract

`d2r_seh_local_unwind` handles a validated scope-record array in guest memory.
Records contain parent index, filter address and handler address. EH3 ends at
-1; EH4 ends at -2. During local unwind, only zero-filter scopes run cleanup,
inner first, excluding the requested target. The enclosing scope index is
published **before** invoking cleanup. The record layout and these ordering
semantics were checked against Wine's own
[MSVCRT implementation](https://github.com/wine-mirror/wine/blob/master/dlls/msvcrt/except_i386.c)
(`msvcrt_local_unwind2/4`, consulted 2026-10-07); no Wine source was copied or
vendored. This project implementation and fixtures were authored for its
arena API.

Callers provide the actual entries address, trusted count (maximum 4096),
guest level address, sentinel, registration address and established EBP.
For EH4 this is the entries array after decoding the table pointer and skipping
the 16-byte header; cookie validation is still the caller's responsibility.
There is no guessed frame offset or implicit process-global CPU.

The complete path is checked before any side effect. Cycles, unreachable
targets, invalid indices, overlapping level/table storage and wrapping ranges
are rejected. Guest table reads require arena readability. A returning write
trap cannot be mistaken for a successful scope transition. A callback failure
leaves that scope retired; a returning callback which changed the level yields
`D2R_SEH_STATE_CHANGED`, leaving the resulting state intact. This result needs
an integration decision, not a blind retry. The table, descriptor, mappings and
permissions must remain stable throughout a call and access must be serialized.

The callback seam carries guest handler/frame/EBP values, not host pointers to
executable guest bytes. The integration must implement the funclet ABI and
preserve the calling guest context. This helper is **not** a drop-in CRT
`_local_unwind2/4` override. In particular it does not install the nested SEH
registration or provide `AbnormalTermination`, filter dispatch, EH4 security
checks, C++ EH, `RtlUnwind`, or `UnhandledExceptionFilter`.

## Synthetic evidence

`runtime/src/seh_test.c` verifies both sentinel families on flat and reserved
arenas: cleanup ordering, filter-scope skipping, target exclusion, repeated
unwind, callback-observed preadvance, callback failure, recursive invocation
without duplicate cleanup, non-monotonic parent indices, malformed graphs,
invalid memory extents and a returning read-only write trap. Recursive helper
execution is not a Windows collided-unwind implementation or proof.

Frozen GCC and Clang C11 builds at `-O1 -Wall -Wextra -Werror` pass normally and
with ASan/UBSan. `build/w12-seh/verify.py` also rejects a deliberate mutation
that postpones advancing the guest level until after cleanup. The mutant fails
the callback-observed level assertion; this is test sensitivity evidence, not
a claim that an absent predecessor had that bug. Snapshot hashes, exact
compiler commands and output are in `build/w12-seh/verification.json` and logs.

## Required non-local resume integration (not implemented)

The lifter proposal identifies `_EH4_TransferToHandler` (0x694239) and
`_JumpToContinuation` (0x6878b1). These addresses are inherited handoff facts,
not newly executed game paths. Current `cpu.h`, `cpu.c` and `pcodelift.py` have
no `d2r_resume` or landing-pad implementation. The following requirements amend
that proposal before it can be accepted:

1. Landing-pad storage is per host thread **and CPU/guest stack identity**.
   Match the exact live registration owner, including recursion. Selecting the
   innermost `entry_esp > frame` alone needs proof of same-stack bounds and
   frame ownership; it must not match a different CPU, callback stack, helper
   prolog or stale registration. Detecting FS stores/prolog calls is only a
   candidate-owner inventory.
2. `setjmp` must execute in the live wrapper activation which survives until
   the guest owner returns. It cannot be hidden in a helper that returns before
   `longjmp`. Destination and mutable linkage needed after `longjmp` must use
   stable storage or correctly qualified volatile state: an automatic `L`
   changed through `L.target` after `setjmp` must not be read as an ordinary
   unchanged local afterward. CPU and arena lifetimes must outlive the pad.
3. Finish required guest unwind/cleanup first, then restore the guest context
   prescribed by the specific transfer ABI: ESP, EBP, continuation EIP and
   appropriate nonvolatile/result registers and flag state. Set the active
   FS:[0] chain to the surviving registrations. Cleanup calls may return;
   the eventual selected handler/continuation transfer must not return through
   the abandoned native dispatcher frames.
4. Before jumping, unlink all abandoned native pads and release any host
   dispatch/callback bookkeeping they own. Keep the destination pad live;
   remove it exactly once on normal eventual owner return. C `longjmp` cannot
   perform omitted cleanup for host resources automatically.
5. Resume at an enterable **interior** target with the restored guest state,
   without rerunning the guest prolog or manufacturing another guest CALL/
   return address. Ensure dispatcher coverage for every accepted target and
   a loud integration error for missing target or missing live owner. Never
   fall back to a nested normal call after resume selection fails.
6. Acceptance requires native synthetic owner/child/recursive-owner transfers,
   same-CPU and different-CPU selection, no matching pad, missing targets,
   and assertions that code after the abandoned call never executes. Check
   guest registers, FS chain, guest return stack and pad bookkeeping after
   continuation. These tests are outstanding; the scope tests do not execute
   non-local resume.

Only boot ownership may integrate into canonical game dispatch and execute
actual boot. This package has no game exception, gameplay, Apple-device,
network or determinism execution evidence.


## Wave13 bounded registration dispatch (2026-10-07)

`d2r_seh_dispatch` now walks synthetic x86 registration records containing
little-endian previous/handler words. The caller supplies the guest address of
the thread's FS:[0] slot, stack bounds, a frame budget (1..256), exception flags,
and native callback adapters. No FS offset is guessed. The entire chain must
be readable, aligned to four bytes, nonoverlapping, acyclic, in bounds and
terminated by `0xffffffff` within the budget. Null handlers are rejected.
Records need not be numerically ordered. An empty chain is unhandled.

The selected disposition semantics were checked against Wine's authored
[first-pass handler search](https://github.com/wine-mirror/wine/blob/master/dlls/ntdll/signal_i386.c)
(`call_seh_handlers`, consulted 2026-10-07). ContinueSearch (1) visits the next
registration; ContinueExecution (0) requests context resumption unless the
exception is noncontinuable. These values are registration dispositions, not
MSVC filter values. No source from Wine was copied or vendored.

This bounded API deliberately preflights the complete chain before invoking
any handler, including outer records an inner handler might otherwise bypass.
It is stricter than an incremental Windows dispatcher. After each successful
callback it compares all snapshotted links, handler words and the head slot;
any change stops search/resume with STATE_CHANGED, preserving the change.
Since wave18, a successful handler return is additionally compared against
every initial descriptor field (head, stack bounds, frame budget, flags)
before another handler, a guest head reread or resume reuses any of them;
an edit yields STATE_CHANGED and is left in place. If a callback both fails
and edits, CALLBACK_FAILED retains priority. Failed callbacks stop with
CALLBACK_FAILED and do not resume. Callback side effects are not rolled
back, so errors do not authorize an automatic retry. Records still need not
be numerically ordered: the descriptor check adds no ordering restriction.
The descriptor, memory mappings and permissions must remain stable and
access must be serialized; these stay caller obligations, not helper
features. Transient edits restored before callback return, to the descriptor
or to guest chain storage, are not detected; this is not synchronization or
nested-dispatch proof.

Only exception flags 0 and NONCONTINUABLE (1) are accepted. Other flags and
NestedException/CollidedUnwind dispositions return UNSUPPORTED. Unknown or
unwritten dispositions return BAD_DISPOSITION. This helper neither raises a
secondary exception for errors nor installs nested-handler protection. The
adapter owns and validates exception-record/context layout, provides the
four-argument guest registration-handler ABI, checks native target availability,
and restores its temporary guest call state on return. Its exception flags
must remain equal to the supplied immutable flags. There is no implicit CPU,
thread state, exception object allocation or guest code execution from arena
bytes. The dispatch helper does not invoke local unwind: continuing execution
resumes the fault context, whereas selecting an MSVC except body requires a
separate global/local unwind and transfer implementation.

### Resume callback boundary

`d2r_seh_resume_fn(void *user, uint32_t frame)` is invoked only after a
successful ContinueExecution result, unchanged registration chain and a clear
NONCONTINUABLE flag. `user` owns the saved, possibly handler-modified exception
context. `frame` identifies the registration which selected resumption; **it
is not evidence of the destination activation**. The adapter must resolve the
actual live destination CPU/guest stack/native pad from the context, restore
its EIP, ESP, registers and flags, and restore the appropriate guest execution
state without another guest CALL, prolog, or scope/global unwind. It must
release abandoned native bookkeeping while keeping required context storage
alive. The six earlier landing-pad requirements still apply; selecting an
except body is a different transfer ABI from continuing exception execution.

Successful resumption cannot return. Every return from the callback, including
an integration failure, yields RESUME_RETURNED and stops this helper. The
caller must treat that result as a terminal integration error for the current
guest execution, never continue the faulting native call normally or retry the
same chain blindly. Missing targets/owners must fail explicitly. Production
CPU/context restoration and landing pads remain unimplemented by this package.

### Wave13 synthetic evidence

The inherited scope suite is preserved, including advance-before-callback and
recursive-cleanup tests. Added flat/arena fixtures check full search order,
empty chains, immediate/outer resume selection, early stop, noncontinuable
search and resume rejection, omitted/unknown/filter dispositions, unsupported
nested/collided states, callback failure, changed head/link/handler, cycles,
overlap, frame budgets, invalid bounds/alignment, wrapping extents, unreadable
head/records and invalid callback arguments. Wave18 additions cover each
descriptor field (head, stack bounds, frame budget, flags) after a successful
handler, for search and resume on flat and reserved arenas: edits stop with
STATE_CHANGED and are not rolled back, while a callback that both fails and
edits still reports CALLBACK_FAILED. Read-only chain storage succeeds
without a write trap. A returning resume is explicitly rejected. An authored
`setjmp`/`longjmp` fixture checks that a callback can abandon this helper; it
restores no CPU state and is **not** native guest resume integration evidence.

`nice -n 10 python3 build/w13-seh/verify.py` compiles frozen inputs sequentially
with GCC and Clang (`-std=c11 -O1 -Wall -Wextra -Werror`), normally and with
ASan/UBSan. Negative controls delay local scope advancement and remove the
noncontinuable resume guard; both must fail their specific assertions. Each
run uses unique outputs and records commands, logs, hashes and live input
drift. No canonical build or actual boot is part of this evidence.
