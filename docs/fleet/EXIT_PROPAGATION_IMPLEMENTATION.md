# Exit propagation: code-generation prerequisite and exact implementation scope

Owner: `w37-exit-propagation-plan`. Production is read-only for this round.
This completes an authored prerequisite proof and implementation proposal;
ordinary-return ExitProcess support remains unimplemented. Read alongside
[PROCESS_EXIT_BOUNDARY.md](PROCESS_EXIT_BOUNDARY.md), whose callback-lock
measurements are not repeated here.

## Verified decision

Adding a returning ExitProcess mode only in the process adapter or dispatcher
cannot stop current generated guest code. The production lifter emits an
unguarded native C continuation after direct selected calls, direct external
calls, computed CALLs, and CALLIND. Tail transfers already return from their
own C frame, but ordinary callers of those frames still continue. Native
callbacks introduce another return boundary that must finish native cleanup
before its generated caller observes the stop.

`tests/astra_wave37/test_exit_guard_codegen.py` constructs authored raw P-code
using the **actual** `Module`, `FuncLifter`, `compute_alt_entries`, and `emit_tu`
APIs from a frozen copy of `tools/recomp/pcodelift.py`. It neither patches nor
subclasses the emitter and compiles its output unchanged. P-code includes
CALL stack pushes and RET loads/pops. Post-call COPY and STORE are deliberately
in the same synthetic instruction as CALL: a check at only the next PC is too
late. These are synthetic semantic cases, not extracted x86 instructions.

The probe captures the real registered ExitProcess adapter through GNU ld's
`--wrap=d2r_register_shim`, forwarding registration unchanged. An authored
target invokes it with exit code 37. The legacy hook and CPU trap hook both
return solely to expose the gap; the diagnostic is required and counted.
This does not make a returning legacy hook valid. No IAT/PE binding is tested:
the authored target supplies the adapter arguments and emulates its own RET.

Both GCC and Clang, sequentially at nice 10 with warnings as errors, observed:

```text
PASS: 10 normal controls + 10 actual generated continuation gaps + sentinel blocker
```

Every exit-signaled case still executed the caller's memory marker and EBX
write. Direct/nested/callback leaf bodies also executed their own marker.
Normal controls executed the same intended writes. Real `d2r_call_guest`
restored ESP/current CPU on these ordinary returns, and the real USER32
callback adapter returned to max depth 1 on both callback runs despite
statistics reset not clearing its TLS depth. No USER32 window mutex was
exercised by this probe.

The separate authored `early_return_target` requests exit and returns without
an emulated RET. It triggers the current sentinel diagnostic. ESP restoration
then occurs only because this probe's diagnostic handler returns. With the
default diagnostic termination, that restoration cannot be assumed. This is
the dispatcher prerequisite for omitting guest RET execution on a stopped path.

## Actual emitter paths and required edits

All sections below are proposals for root-assigned production owners. This
worker owns only this document and the authored test, plus its status/outbox.
Function names identify patch sections even if shared-tree line numbers drift.

1. **`tools/recomp/pcodelift.py:FuncLifter.emit_call`.** The selected `ram`
   branch emits `m.cname_of(value)(c)`; the unselected branch emits
   `d2r_call_extern`; a non-ram/non-const target emits `d2r_dispatch`.
   Append the same stop guard immediately after each of these three calls.
   Missing operands and unsupported p-code-relative CALL are diagnostics,
   not successful guest-call paths. Do not use the flag-summary/import-thunk
   optimization to exempt a call: absence of flag reads says nothing about exit.
2. **`FuncLifter.emit_op`, `CALLIND` arm.** This emits `d2r_dispatch` directly
   and bypasses `emit_call`. Append the guard here too. Factor guard text into
   a small emitter helper so these four paths cannot diverge. Emit it before
   `finish_op`/subsequent segments/fallthrough; never defer it to the next
   instruction, guest RET, or function epilogue. Suggested guard shape is
   `if (d2r_guest_stopped(c)) return;`, with the proposed predicate contract
   below. That symbol does **not** exist today.
3. **`transfer_stmt`, `emit_branch`, `emit_branchind`,
   `emit_jumptable_switch`, `fallthrough_stmt`.** External branches already
   use `callee(c); return;` or `d2r_dispatch(...); return;`; no redundant
   post-call guard is needed there. Known jump-table cases can instead be
   internal `goto`s. Preserve that distinction. All callers of a tail frame
   still need item 1/2. Tests run direct lifted/external tails, BRANCHIND,
   recovered switch case, and default. Cross-body fallthrough and alternate
   entries are inspected here but need additional future acceptance cases.
4. **`FuncLifter.emit` prologue, shared-body entry and CRT predicate wrapper.**
   Reject entry when this CPU's bound session is already stopped, before any
   guest operation or alternate-entry switch. Guard before invoking a native
   CRT predicate. Split the current
   `if (!predicate(c)) lifted_fallback(c)` into evaluation, stop check, then
   fallback selection, so a callback-origin stop cannot select fallback.
   A true native-success result must not clear the sticky stop. The current
   selected-call guards remain necessary around this wrapper's callers.
   `emit_tu` currently includes `d2r/cpu.h`; put the proposed predicate's
   declaration there rather than coupling generated C to process adapters.

Concrete unchanged generated ordering from the authored direct-call fixture:

```c
f_00002000(c);
/* 00001000.003 COPY */
d2r_reg_put(c, 0xCu, 4u, 0x12345678u);
/* 00001000.004 STORE */
d2r_store(c->mem, (uint32_t)(0x4000u), 4u, 0x1u, 0x1000u);
```

The guard belongs between the call and COPY. A dispatcher-only guard cannot
reach this C continuation; a change only to `emit_call` misses CALLIND.
Generated callers must return in C without synthesizing or replaying guest
RET/pop operations. Unwinding guest ESP one frame at a time is unnecessary:
the nearest native guest-entry boundary owns the saved ESP restoration.

## Minimal dispatcher and process contract

Proposed names here are an exact design interface, not existing declarations
or a tested patch. Assign the API/source owner before implementation.

* `runtime/include/d2r/cpu.h` / `runtime/src/cpu.c`: expose
  `int d2r_guest_stopped(const d2r_cpu *c)` as a side-effect-free query of a
  sticky, explicitly cooperative **session-bound** state. An unbound/legacy
  CPU is not cooperatively stopped. Bind all CPUs entering one session to the
  same state; publish the first exit code before making stop visible, with
  release/acquire ordering and serialized first-writer selection. Do not
  interpret the existing global legacy request bit alone as this capability.
  Reject new dispatch/call-extern targets before lookup/call when stopped.
  Direct lifted calls bypass that admission path, hence the prologue above.
* `runtime/include/d2r/dispatch.h` / `runtime/src/dispatch.c`: add an explicit
  outcome at native entry (for example `D2R_GUEST_RETURNED` versus
  `D2R_GUEST_STOPPED` from a new `d2r_call_guest_ex`, EAX through an out result).
  Preserve legacy API behavior for non-cooperative callers; adopt the new
  outcome explicitly in cooperative callback/session callers. EAX zero is
  not a stop indication: it is also a valid guest result.
* `d2r_call_guest` implementation/common entry core: reject already-stopped
  admission before pushing args. For admitted calls, keep saved `esp0` and
  `t_cur` at each nesting level. After dispatch returns, run the current-CPU
  cleanup, restore `esp0` unconditionally, and return STOPPED without the
  normal sentinel check only if the explicit cooperative state is stopped.
  Keep the sentinel diagnostic for normal returns; a stack imbalance must
  never be masked by an unrelated legacy exit request. Do not set EIP to the
  sentinel to fake a normal guest return. Capture normal EIP before restoring
  state as needed; nested boundaries restore their own ESP, then outer ones
  restore theirs. Generated frame guards themselves must not restore ESP.
* `resolver`: retain `saved = t_cur`, native call, then `t_cur = saved` even
  on stopped return. Check stop immediately after this native cleanup and
  before EAX assignment, return-address `d2r_load32`, EIP assignment and
  `esp + 4 + pop` emulation. Native accounting may complete; guest return
  emulation must not. Ordinary cdecl/stdcall paths retain existing semantics.
  Reuse the same check for resolver-only entry; require an explicit native
  boundary to own any stopped stack restoration.
* `kernel32_process_adapters.{h,c}:process_exit`, ExitProcess and self
  TerminateProcess: add explicit cooperative configuration backed by that
  state, close admission and publish once, then return normally. Preserve
  default host termination and invalid returning-legacy-hook diagnostics.
  A callback may signal through the active CPU but stopping is session-wide,
  not local to that callback. Never reset the exit state while unwinding.

A build capability/version gate must forbid cooperative mode for old generated
objects or unaudited native replacements. Existing generated function signatures
can stay `void(d2r_cpu *)`; a distinct native-entry result and shared sticky
state carry the outcome. Root/build owner decides the capability metadata and
future rebuild. This round neither changes Makefile nor translates real game
code. No runtime adoption is authorized by these baseline results.

## Native callback and helper closure

`user32_adapters.c:d2r_call_guest_wndproc` must refuse new stopped callbacks
before increasing `t_depth`. For admitted callbacks, consume the explicit
entry outcome and always decrement depth before returning. The native caller
must check stop before using a WndProc result as a normal result.

`user32shim.c:send_internal`, ShowWindow, DestroyWindow, CreateWindowExA,
apply_window_rect, SetFocus, dispatch_fields, subclass and timer routes need
call-site audits. Returning from the callback adapter is not sufficient:
ShowWindow currently proceeds from WM_ACTIVATE to backend sizing and WM_SIZE;
DestroyWindow proceeds from WM_DESTROY to child destruction and WM_NCDESTROY.
Place the stop check immediately after each guest callback, branch to that
native function's cleanup, and release exactly its acquired recursive lock
level. No later guest callback or normal backend continuation may run.
DestroyWindow's stopped branch must finalize or quarantine its partially
destroyed native window tree without guest calls. Specify terminal teardown;
do not resume that partially changed window. Recursive child cleanup must
observe the same state and preserve ancestor unlocks.

`pcodelift.py:emit_callother` has distinct semantics: LOCK/XACQUIRE and
UNLOCK/XRELEASE bracket the CPU spinlock, cpuid/rdtsc and math helpers do not
currently dispatch guest functions, while unknown userops/swi invoke diagnostic
hooks. Do not add an early return between LOCK and UNLOCK without an ownership
proof. Initially reject cooperative translation of any path that can cross a
stop-producing call with an open LOCK bracket, and keep diagnostic hooks
fail-stop unless separately audited. Existing `d2r_trap` invokes
`d2r_lock_end`, but a cooperative exit avoids that trap and cannot rely on its
cleanup. An unconditional `d2r_lock_end` at every guard could release an outer
operation's lock and is not the proposed fix.

`runtime/src/crt_native.c:d2r_crt_native_call`, BSEARCH, has a concrete native
callback path: `svc->call_guest(c, cmp, av, 2)` inside its search loop, followed
by result interpretation and eventually RET/EAX emulation. Check the session
stop immediately after this service call, skip all later comparisons and guest
RET emulation, and report native handling without selecting the lifted
fallback; the generated wrapper/caller then propagates the sticky stop.
This source was inspected, not compiled or exercised in this probe. Other
native replacements require the same audit before being admitted. CPU helper
classification is not a claim about media callback drainage, critical-section
release, or blocked worker responsiveness.

## Required acceptance changes after owner implementation

The present test is a **positive test of the known defect**, not an expected
failure hidden by unittest. `--require-zero-after-exit RUN` is an explicit
negative gate over its completed GCC log and currently exits 1 listing all ten
paths. It is a baseline classifier, not a future full acceptance suite.

1. Replace invalid legacy returning-hook setup with the explicit cooperative
   API, while retaining separate legacy-diagnostic tests. Expect memory markers
   and EBX to remain unchanged after exit at every nesting level, with no
   caller RET or post-call same-PC operation. Normal controls must still write.
   Extend coverage to selected/unselected targets, actual synthetic IAT binding,
   cdecl/stdcall, alternate entries, cross-body fallthrough, and CRT wrappers.
2. Add post-call memory reads, arithmetic/flags and another side-effecting call
   as forbidden continuation canaries; validate emitted guard adjacency and
   runtime absence of these effects. Test exit in both callback and callback's
   callee, plus reentrant native callbacks and repeat-entry refusal. For every
   early return assert saved ESP/current CPU restoration, decremented TLS
   depth, stopped outcome, and no sentinel diagnostic. Keep a normal malformed
   RET case to prove the diagnostic still fires.
3. Through actual synthetic IAT binding, assert stopped resolver paths do not
   read/pop a possibly invalid guest return slot or overwrite EAX/EIP. Exercise
   top-level ExitProcess and self TerminateProcess; non-self TerminateProcess
   must retain its failure behavior. Assert first-exit-code publication and
   separation of independent session ownership at quiescent transitions.
4. Add USER32 tests requiring zero WM_SIZE/WM_NCDESTROY/later child callbacks
   after the triggering exit, including nested callbacks and recursive child
   destruction. Verify another thread acquires the mutex after ordinary unwind,
   test TLS depth on reuse of the surviving host thread, and check specified
   terminal native window state. Add a LOCK-bracket rejection/cleanup test and
   a CRT comparator-exit test. Existing wave35 lock probes are not substitutes.
5. Only after this, validate child-issued stop routing to the child's own
   boundary, admission closure, join completion and blocked-child incomplete
   status. Other workers observe stop at checkpoints; zero instructions after
   wall-clock publication across arbitrary running threads is not promised.
   A computation-only loop can remain live. Retain the arena and report
   incomplete until actual worker/media/callback quiescence exists.

## Reproduction, ownership and limits

From repository root run `python3 tests/astra_wave37/test_exit_guard_codegen.py`.
It creates a fresh `build/w37-exit-propagation-plan/frozen-*` directory, freezes
the test, actual lifter, eight compiled runtime C files and runtime headers,
prints exact compiler commands, and records `commands.txt`, generated C,
`gcc.log`, `clang.log` and `manifest.json`. One compiler runs at a time; neither
compiler uses shared build outputs. Only authored P-code is generated.

Verified run: `build/w37-exit-propagation-plan/frozen-_1lerv1d`.
Manifest SHA256:
`fe7ce9597442a81162fe95cc4bae43c332c2d09124b37fe85060c26c7f721935`.
Frozen checks passed and `LIVE_DRIFT []` at verification; rerun
`python3 tests/astra_wave37/test_exit_guard_codegen.py --check-snapshot RUN`
before relying on live-tree identity. Drift is reported separately from frozen
integrity and does not alter frozen results. Exact results are in
[status/w37-exit-propagation-plan.md](status/w37-exit-propagation-plan.md).

No real-game translation, canonical/aggregate build, boot, sanitizer campaign,
installation, git write, nested agent, schedule, or production edit ran.
No longjmp/pthread_exit mechanism is proposed or tested here. This does not
prove game exit support, full callback closure, shutdown quiescence or session
resource release. Active boot/build/header/surface/acceptance/milestone owners
retain their lanes; `w37runtimeadoption` retains `newgame_runtime` only.
