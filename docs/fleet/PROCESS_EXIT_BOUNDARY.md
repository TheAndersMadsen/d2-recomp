# Process-exit callback boundary: measured blocker and minimal change proposal

Owner: w35-exit-boundary-design. Production is read-only. This is an authored
Linux host probe and a design decision, not implemented process-exit support,
Win32 parity, a game boot, a device result, or a session-release proof.
Maintained since wave 40 by `w41-exit-scope-docs`: parts of the proposal below
have since been implemented as bounded opt-in runtime code
([w40 status update](#wave-40-status-update)); the probe evidence and the
remaining blockers are retained unchanged.

## Decision

The current exit-hook contract does **not** provide a safe same-thread return
to a reusable host session. Do not install a longjmp hook at the outer entry.
Do not substitute pthread_exit. A returning hook is explicitly invalid and,
with a returning trap handler, demonstrably continues guest execution.
A process-wide default exit remains fail-stop host termination, not reusable
session completion. Ordinary guest return remains the only examined path
that restores the tested callback/dispatch state normally.

The narrow viable proposal is explicit stop propagation through ordinary C
returns, with generated guest-call continuation guards and audited native
callback epilogues. It requires changes across owners; an exit-hook-only fix
cannot accomplish it. No safe same-thread nonlocal unwind was demonstrated.

## Real paths inspected

* `runtime/include/d2r/kernel32_process_adapters.h` permits a nonreturning hook
  and mentions longjmp/unwind without specifying lock cleanup. In
  `kernel32_process_adapters.c:process_exit`, the code/request are published,
  then the hook runs. A returning hook traps; if the trap returns, the adapter
  returns too. No hook calls `fflush(NULL); exit(code & 0xff)`.
  `TerminateProcess` uses this path only for its self pseudo-handle; other
  handles fail. The probe exercises ExitProcess, not TerminateProcess.
* `user32shim.c:d2r_ShowWindow` holds recursive `g_lock` across WM_ACTIVATE and
  WM_SIZE; visibility/style/focus/activation are changed before the callback.
  `d2r_DestroyWindow` holds it across WM_DESTROY, recursive child destruction
  and WM_NCDESTROY; it sets `destroying` and removes timers first, then clears
  focus/activation/main-window and `used` only later. Escaping a callback can
  strand both the mutex and partially updated window state. A recursive lock
  permits same-thread reentry; it does not make abandonment safe.
* `user32_adapters.c:d2r_call_guest_wndproc` increments TLS `t_depth`, calls
  `d2r_call_guest`, then decrements it on ordinary return only. Stats reset
  clears atomic statistics, not this TLS nesting counter.
* `dispatch.c:d2r_call_guest` restores `t_cur` with a pthread cleanup handler;
  ESP restoration and the return-sentinel check occur afterwards on ordinary
  return. `resolver` also saves/restores `t_cur` around a shim without its own
  pthread cleanup frame. An enclosing guest-call cleanup covers the tested
  pthread-exit path, not arbitrary resolver-only entry.
* `d2r_dispatch_shutdown` explicitly requires external quiescence and forbids
  invocation inside a guest call/shim. It cannot repair this during the hook.
* Other locked guest-callback sites include CreateWindowExA, apply_window_rect,
  SetFocus and dispatch_fields (SendMessage/DispatchMessage). Timer callbacks
  and subclass callbacks share the adapter depth/dispatch obligations even
  where a particular outer function does not itself take `g_lock`. Backend
  callbacks and native/guest critical sections require separate auditing.

> **Update 2026-12-07.** `user32shim.c` now releases its lock around every
> guest callback (`guest_wndproc`). The "locked guest-callback sites" above and
> the `held-at-hook=1 … lock=EBUSY` lines below describe the shim before that
> change. The probe no longer reaches its scenario on the current tree: built
> with its recorded command it stops at the
> `d2r_register_kernel32_process() == 0 && exit_adapter` assertion, with the
> previous shim and the new one alike. Read the output below as the record of
> wave 35, not as a current result.

## Bounded authored experiment

`tests/astra_wave35/exit_callback_lock_test.c` links the real USER32 shim,
strong guest callback adapter, dispatcher, process adapter and winshim. GNU ld
wrappers observe actual pthread lock/unlock calls and capture the **real**
ExitProcess function supplied to `d2r_register_shim`, forwarding registration
unchanged. The captured adapter is invoked directly with authored arguments;
this is not an IAT-binding or PE-loader test. Authored guest targets run through
real `d2r_call_guest` and callback dispatch. No production body is replaced.

Four fork-isolated cases each use a joined native worker and a ten-second alarm;
the command has a fifty-second timeout. These are callback/lock probes, not
an emulated detached-child membership fixture. The exit hook records a held
mutex and active CPU. After worker join, the other thread uses trylock to
observe release or EBUSY without hanging. A caller cleanup observer checks
current CPU and ESP after dispatcher pthread cleanup. Normal-return cases
also verify window existence/removal and run a subsequent callback after stats
reset, asserting max depth 1. The intentionally abandoned lock exists only in
a disposable process; there is no lock repair, cancellation, or longjmp.

GCC, Clang, and ASan/UBSan produced the same result (leak detection disabled
because cases intentionally use process disposal):

```text
ShowWindow/returning-hook: held-at-hook=1 current-cpu-cleared=1 lock=released esp=restored continuation=1
ShowWindow/pthread_exit: held-at-hook=1 current-cpu-cleared=1 lock=EBUSY esp=not-restored continuation=0
DestroyWindow/returning-hook: held-at-hook=1 current-cpu-cleared=1 lock=released esp=restored continuation=1
DestroyWindow/pthread_exit: held-at-hook=1 current-cpu-cleared=1 lock=EBUSY esp=not-restored continuation=0
PASS: four isolated callback/dispatch boundary probes (no safe unwind claimed)
```

`current-cpu-cleared` describes the outer worker cleanup observer. It does not
prove callback TLS depth was restored on pthread_exit (that thread dies), nor
that a surviving thread can resume after a nonlocal escape. ESP is retained in
a caller-owned CPU so the missing restoration is directly observable. Partial
DestroyWindow state on escape is established by source ordering, not by calling
back into its abandoned mutex. The process is disposed by the OS; no arena
release/leak-freedom claim is made.

## Exact production proposal, requiring owner assignment

1. **Root assign a process-adapter owner:**
   `runtime/include/d2r/kernel32_process_adapters.h` and
   `runtime/src/kernel32_process_adapters.c`. Keep the legacy
   nonreturning hook/default exit behavior. Add an explicit opt-in cooperative
   session mode with first-exit-code publication and admission closure, whose
   adapter can return only to an instrumented dispatcher. Do not redefine a
   returning legacy hook as success. Document ExitProcess and self
   TerminateProcess only; hook installation/reset stays in quiescent setup.
   A global request bit alone is insufficient to prevent guest continuation.
2. **Root assign dispatcher/callback ownership:** `runtime/src/dispatch.c`,
   `runtime/include/d2r/dispatch.h`, `runtime/src/user32_adapters.c` and
   `runtime/src/user32shim.c`. On pending exit, propagate a distinct stopped
   outcome without executing further guest callbacks. Preserve all ordinary
   epilogues: current CPU, guest ESP and adapter TLS depth. Skip a normal-return
   sentinel diagnostic only for that explicit stopped outcome. Guard the
   resolver's ordinary return-state emulation as appropriate; never reset the
   dispatcher mid-call. For ShowWindow, stop before WM_SIZE/backend continuation
   after an exiting WM_ACTIVATE and release the acquired lock. For DestroyWindow,
   stop further guest WM_NCDESTROY/child callbacks; finalize or quarantine native
   window state under the lock with a specified no-guest teardown path. Define
   terminal session disposal, not resumption of a half-destroyed window. Audit
   recursive child destruction and every other callback site before expanding
   beyond these paths. Simply unlocking from a hook loses recursion ownership
   and leaves state invalid; moving calls outside the lock alone is insufficient.
3. **Root assign lifter owner:** `tools/recomp/pcodelift.py` and its authored
   regression tests. Emit stop checks immediately after every call/indirect
   call that may reach an exit request, so no guest instruction after ExitProcess
   executes. Propagate through nested guest frames using ordinary C return.
   Cover tail dispatch, special helper paths and native guest-function
   replacements explicitly. Existing generated code without those guards is
   unsupported. A loop that never reaches a check is not cooperatively stopped.
   This is the irreducible generated-code dependency, not a request for a broad
   unwind/cleanup framework. Rebuild decisions remain with canonical owner
   w33-combat-observation and build owner w34-build-media-lanes.
4. **w35-thread-membership owns winshim:** retain/join admitted guest workers,
   close admission, reject self-join and report incomplete for live workers.
   Do not change its active files or claim membership tracking stops blocked
   threads. Guest-held critical sections may strand other workers; no forced
   unlock or pthread_cancel is proposed.
5. **w33-runtime-prepare owns the new `platform/host/game_runtime.{c,h}`:**
   consume the propagated outcome only after guest frames have returned and
   child/callback quiescence is actually established. Do not install a hook that
   jumps into a saved stack frame, or adopt exit support in the current preentry
   module ahead of these prerequisites. If any worker is still live, retain the
   arena/CPU/adapter graph and report incomplete. Then perform the existing
   documented teardown ordering, including thread-local TEB unbinding.

Acceptance for that proposal: prove zero post-exit guest instructions, no later
WM_SIZE/WM_NCDESTROY callbacks after the triggering exit, lock availability from
another thread, normal TLS/ESP/current-CPU restoration, nested callback and
recursive destruction paths, top-level ExitProcess and self TerminateProcess,
child-issued exit routing to its own return boundary, and honest incomplete
status for blocked children. The current probe is a baseline, not those tests.

## Wave 40 status update

Root verified the following wave-40 work; exact commands and frozen runs are
retained in the linked reports. None of the active wave-41 work counts as done.

- **Proposal items 1–3 are implemented in bounded opt-in form**, not as
  default production process-exit support:
  - Process adapter/core: ExitProcess and self TerminateProcess publish the
    exit code on a bound CPU through the wave-38 cooperative core and return
    normally. The legacy nonreturning hook and fail-stop host termination are
    retained for unbound CPUs and non-self TerminateProcess.
  - Dispatcher/callback: `d2r_call_guest_ex` propagates the distinct STOPPED
    outcome. The w40 USER32 adapters check stop before argument evaluation and
    result interpretation, stop ShowWindow after WM_ACTIVATE and before
    WM_SIZE, stop DestroyWindow after WM_DESTROY, each recursive child and
    WM_NCDESTROY with terminal quarantine, release their own recursive-lock
    level and restore callback depth (accepted frozen
    `build/w40-user32-exit/frozen-d9d363bw`: 11 normal + 11 stopped + 11
    legacy cases per compiler; 2288 legacy adapter checks; see
    [USER32_COOPERATIVE_EXIT.md](USER32_COOPERATIVE_EXIT.md)).
  - Lifter: entry and post-call stop guards on emitted call routes, tails and
    alternate entries (wave 38), unchanged since.
  - CRT: the w40 BSEARCH slice (frozen `build/w40-crt-exit/frozen-5bohrnxe`;
    6 normal + 12 stop compositions per compiler) covers the sole
    guest-callback site audited in `crt_native.c`; production CRT capability
    admission is not claimed (see
    [CRT_COOPERATIVE_EXIT.md](CRT_COOPERATIVE_EXIT.md)).
- **Proposal item 5 has an isolated owner adapter:**
  `platform/host/game_runtime_session.{c,h}` consumes outcomes only after real
  producer/output joins and ordered fences (accepted run `run-15y6setn`;
  root's fresh post-race-fix rerun `run-scpflben` printed the same five PASS
  lines per compiler under GCC/Clang ASan/UBSan with drift `[]`). App wiring,
  the Apple launch gate and production adoption remain separate root scope
  (see [GAME_RUNTIME_SESSION.md](GAME_RUNTIME_SESSION.md)).
- **Proposal item 4 (winshim membership/join of admitted guest workers) is
  still open.** The wave 41 worker-stop-binding owner is active on explicit
  opt-in session stop binding; that work does not count as done, and legacy
  unbound behavior is preserved until root accepts otherwise.
- **Dispatcher cold-cache race (this doc inspects `dispatch.c`):** the
  independent review found `bind_thunk` could rewrite a published non-atomic
  payload; root fixed it to recheck the binding under `g_mu`, and the TSan
  contention fixture passed in
  `build/w40-exit-independent-review/frozen-irunkt35` (exit 0, 400000 warm
  reads, no TSan warning, no live drift). Pre-fix evidence is retained in
  [EXIT_INDEPENDENT_REVIEW.md](EXIT_INDEPENDENT_REVIEW.md).

## Scope and remaining blockers

Supported in the wave-35 evidence below: ordinary callback return, legacy
process-wide termination by inspected default, and deterministic rejection
evidence for returning-hook/pthread_exit session strategies. No longjmp was
executed. The wave-40 opt-in additions are scoped separately above.
Source inspection shows longjmp would bypass the tested USER32 unlock and
normal callback/dispatch epilogues; pthread cleanup cannot be assumed to run for
longjmp. No process-hook-only safe unwind implementation is proposed.

Still blocked: production (non-opt-in) process-exit adoption, guest-held and
native resource cleanup audit beyond the audited USER32 callback sites and the
`crt_native.c` BSEARCH slice, child stop responsiveness and join completion
(active wave 41 worker-stop-binding owner, not done), per-session exit
ownership/publication semantics for production callers, full callback coverage
of every host/backend adapter, and staged runtime adoption. w34 audio/cine
owners retain their modules and callback drainage contracts; this task does
not establish their quiescence. Normal main return
alone does not establish child or media quiescence either.

## Reproduction and frozen identity

Frozen inputs: `build/w35-exit-boundary-design/20261007T220934-r4/`.
`SHA256SUMS` covers the eight compiled production C files, runtime headers and
test. Manifest SHA256:
`09634cf24c358e3b83e691370da8555f79d6d46c71f3c4b6b7cc6d2dcb0181b3`.
Live comparison initially reported `LIVE_DRIFT []`; the final check at
2026-10-07T20:19:07Z found concurrent changes in `runtime/src/winshim.c` and
`runtime/include/d2r/audio_stub_adapters.h`. Frozen inputs still match their
manifest. Callback/dispatch/process-adapter sources and the test did not drift.
These results do not validate the newer live winshim; rerun a frozen comparison
before adoption. Exact commands/results and
hash-drift check are in `docs/fleet/status/w35-exit-boundary-design.md`.
Initial frozen r1/r2 failed because the authored class string address was below
0x10000 (treated as an atom); r3 exposed a probe-only accounting mismatch from
pairing an unwrapped trylock with wrapped unlock on the observer thread. r4
fixes both. The earlier duplicate-registration hypothesis was incorrect;
production permits replacement registration. Failed snapshots are retained.
No aggregate/canonical build, game boot, installation or production edit ran.
