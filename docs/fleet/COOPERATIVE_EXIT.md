# Cooperative exit: opt-in core, ABI 1

Core owner: `w38-exit-propagation`. Implements the bounded core of
[EXIT_PROPAGATION_IMPLEMENTATION.md](EXIT_PROPAGATION_IMPLEMENTATION.md).
This is authored runtime/code-generation acceptance, not live-game activation,
full runtime shutdown, callback closure, worker retirement or game completion.
In the wave-38 round USER32 and production CRT native implementations were
unchanged and ineligible. Wave 40 added bounded opt-in stop handling for both
([w40 verified update](#wave-40-verified-update)); production import
registration and CRT capability admission remain gated. This file is
maintained by `w41-exit-scope-docs`; the wave-38 sections below are retained
as historical evidence.

## Wave 40 verified update

All items below were verified by root; the linked per-owner reports retain the
exact commands and frozen runs. No wave-41 work in progress counts as done.

- **USER32 callback stop propagation (w40-user32-exit).**
  `runtime/src/user32_adapters.c` and `runtime/src/user32shim.c` consume the
  core's explicit STOPPED outcome at guest-callback boundaries, check stop
  before argument evaluation and callback-result interpretation, release their
  own recursive-lock level on stopped return, and quarantine interrupted
  destruction as terminal. Accepted frozen run
  `build/w40-user32-exit/frozen-d9d363bw`
  (`python3 build/w40-user32-exit/verify.py`, exit 0): 11 normal + 11 stopped
  + 11 legacy fixture cases per compiler; both legacy shim tests all checks
  passed; both legacy adapter tests all 2288 checks passed; `DRIFT: []`. Final
  handoff drift was `runtime/include/d2r/crt_native.h` only (concurrent CRT
  owner edit outside the USER32 test closure). Default production import
  registration remains ordinary and uncertified. See
  [USER32_COOPERATIVE_EXIT.md](USER32_COOPERATIVE_EXIT.md) and
  [status/w40-user32-exit.md](status/w40-user32-exit.md).
- **CRT BSEARCH stop handling (w40-crt-exit).** The inherited
  `runtime/src/crt_native.c` gained stopped admission (handled=1), stop checks
  before each comparator admission and immediately after the callback, and a
  pre-RET guard; all 47 native operations were audited with BSEARCH as the
  sole guest callback site. Accepted frozen run
  `build/w40-crt-exit/frozen-5bohrnxe`: 6 normal + 12 stop compositions PASS
  per compiler; `crt_native`: 378011 property/ABI cases, 0 lifted comparisons,
  34 proposed overrides PASS; `LIVE SOURCE DRIFT: []`. Production CRT
  capability admission is not claimed; the shared Makefile CPU dependency and
  the public-header comment remain pending with their owners. See
  [CRT_COOPERATIVE_EXIT.md](CRT_COOPERATIVE_EXIT.md) and
  [status/w40-crt-exit.md](status/w40-crt-exit.md).
- **Dispatcher cold-cache race fixed (w40-exit-independent-review + root).**
  The independent review found a P2 race: `bind_thunk` could rewrite the
  published non-atomic `g_pop[idx]` payload after a second cold caller
  acquired `g_mu`. Root fixed `bind_thunk` to recheck the published binding
  under `g_mu` and keep its payload immutable for lock-free readers, then
  reran the TSan contention fixture in
  `build/w40-exit-independent-review/frozen-irunkt35`: exit 0, 400000 warm
  reads, no TSan warning, valid frozen hashes, no live drift. The pre-fix
  failing evidence is retained as history in
  [EXIT_INDEPENDENT_REVIEW.md](EXIT_INDEPENDENT_REVIEW.md) and
  [status/w40-exit-independent-review.md](status/w40-exit-independent-review.md).
- **Runtime/session lifecycle composition (w40-session-runtime-compose).**
  `platform/host/game_runtime_session.{c,h}` compose a PREPARED runtime with
  an unstarted Apple session on one host thread through mandatory producer
  fence, media-release and resource-release operations with ordered
  retirement. Run `build/w40-session-runtime-compose/run-15y6setn` was
  accepted; root's fresh post-race-fix rerun
  `build/w40-session-runtime-compose/run-scpflben` (GCC and Clang, ASan/UBSan)
  printed the same five PASS lines per compiler with drift `[]`. No app
  wiring, launch-gate change or production adoption is included. See
  [GAME_RUNTIME_SESSION.md](GAME_RUNTIME_SESSION.md) and
  [status/w40-session-runtime-compose.md](status/w40-session-runtime-compose.md).

Active wave 41 owners (opt-in worker stop binding, certificate assembly, exit
CI, session-independent review, portable composition recipe) are in progress;
none of their work counts as done here.

## State and ordinary unwind

`d2r_guest_session_create` copies an immutable list of certified function
pointers. `d2r_cpu_bind_session` explicitly binds each participating CPU;
`d2r_cpu_init` leaves a CPU unbound and legacy. The same session must be bound
to every CPU admitted by its host owner. No process-global bit implies this
capability. Session lifetime, membership, binding changes and destruction
require external quiescence. There is deliberately no reset operation.

`d2r_guest_request_stop` uses one release compare-and-exchange on an atomic
64-bit word containing both a stop bit and the complete 32-bit exit code.
Only the first request publishes; code zero is distinguishable from running.
`d2r_guest_stopped` and `d2r_guest_exit_code` acquire that word. Independent
sessions have independent state. A successful request means the CPU was bound,
not that its code replaced an earlier request.

ExitProcess and self TerminateProcess use that publication on a bound CPU,
then return normally. They do not invoke/reset the legacy hook or change its
global request/code. Unbound CPUs retain host termination, legacy hook and
invalid-return diagnostics. Non-self TerminateProcess retains its failure.
Only these two production process imports are certified in this round.

`d2r_call_guest_ex` returns `D2R_GUEST_RETURNED` or `D2R_GUEST_STOPPED`;
the EAX output is written only on RETURNED. An already-stopped CPU is rejected
before stack writes or current-CPU changes. An admitted boundary saves ESP
and current CPU, restores both on ordinary return before inspecting stop or
raising a sentinel diagnostic, and also restores both in its pthread cleanup
handler. STOPPED bypasses sentinel validation without synthesizing RET/EIP.
Each nested boundary owns its own cleanup. Normal malformed returns still
raise the sentinel diagnostic, even after an unrelated legacy exit request.
The legacy `d2r_call_guest` API rejects bound CPUs: cooperative native callers
must consume the explicit outcome rather than treating zero EAX as stop.

The resolver checks capability before reading arguments or invoking a shim.
After a native return it restores current CPU and completes call accounting,
then checks stop before writing EAX, reading the guest return slot, assigning
EIP or popping ESP. Resolver-only entry does not restore ESP: the enclosing
native boundary owns that operation. The fixture exercises a stopped cdecl
shim with an unmapped return slot to prove suppression of that read/pop.

## Generated code and capability gate

All newly emitted functions have an entry stop guard, including shared bodies
before alternate-entry selection. Selected direct calls first check function
admission. Every ordinary CALL route (selected, external, computed) and CALLIND
has an immediate post-call stop guard before even same-instruction P-code
continuation. Selected external tails/fallthroughs check admission and return;
computed tails return through dispatch. Internal branches retain their gotos.
Generated guards do not emulate RET or restore guest ESP.

CRT wrappers check stop before predicate evaluation, reject an already-bound
cooperative CPU as unaudited, then evaluate the predicate separately and check
stop again before selecting fallback. This protects both predicate return
values, without admitting production CRT. The test's authored predicate binds
and stops a synthetic session during evaluation solely to exercise those two
otherwise gated post-predicate branches. It does not exercise or certify
`crt_native.c`, BSEARCH, or a production comparator callback.

The explicit Python emission option is `Module.cooperative_exit = True`.
There is no live-game CLI/build activation in this round. Opt-in emission
produces `d2r_coop_<function-name>` certificates **alongside the actual bodies**,
including alternate entry symbols. Certificates bake literal ABI 1 into the
object and include a compile-time runtime ABI check. Old generated objects
have no such symbols; old generated source cannot silently gain a newer ABI
by recompilation. Session construction rejects missing/null/version-mismatched
certificates. Assembly of a complete production certificate list is pending.

Opt-in emission rejects CRT override modules, every CALLOTHER (including
balanced LOCK/UNLOCK and harmless userops conservatively), and emitted static
trap/unknown-hook paths. This avoids introducing an early return through an
unaudited LOCK bracket; no unconditional lock release was added to guards.
These restrictions are intentionally broader than the eventual audited set.

Dispatch/call-extern refuse stopped entry before target lookup. Function
admission compares the actual function pointer to the session's copied
allowlist; direct generated callers apply the same check, preventing mixed
uncertified direct callees. Ordinary shim registration has no capability,
including USER32, and replacement clears any prior capability/cache.
`d2r_register_cooperative_shim` explicitly declares an audited native body.
The normal unresolved-hook setter clears resolver capability; the dispatcher
installs its audited resolver through the explicit versioned setter.

Certificates and audited-registration APIs are trusted host declarations,
not a security boundary against a host deliberately certifying unsafe code.
Do not hand-label old game objects, USER32 or CRT functions. A native certificate
requires proof of callback outcome handling, immediate continuation guards and
all acquired-resource cleanup. Capability violations are fail-stop diagnostics;
returning diagnostic hooks used to observe rejection in tests are not a
supported recovery policy. Dynamic semantic/memory faults remain fail-stop.

`d2r_cpu` grows by one pointer, appended after `mem` to preserve existing
register/memory offsets. Rebuild all runtime/host CPU allocators and users;
this is not permission to mix old struct allocations with the new runtime.
Initialize CPUs with `d2r_cpu_init` or full zero initialization. Do not copy a
bound CPU into an independent session or destroy a session while any CPU,
callback, worker or raw pointer can still reference it.

## Acceptance and retained evidence

Run from the repository root:

```sh
python3 tests/astra_wave38/test_cooperative_exit.py
```

The test freezes itself, the actual lifter, six runtime sources, runtime
headers, and the two existing legacy test inputs into a fresh
`build/w38-exit-propagation/frozen-*` directory. It compiles unchanged actual
emitter output and real runtime, sequentially with nice 10 GCC and Clang,
C11, `-O1 -Wall -Wextra -Werror`. No proprietary inputs are used. The tiny PE
fixture is authored from the existing dispatcher test and loaded through the
real loader, image registration, synthetic IAT binding and resolver.

For each compiler, 12 generated normal controls and 12 stopped cases cover
selected/external/computed calls, CALLIND, direct/external/indirect tails,
recovered switch case/default, reentrant authored native callbacks, alternate
entry and cross-body fallthrough. Stop cases prohibit same-PC register/store
writes, an unmapped memory read, arithmetic/flag writes and another call.
Normal controls demonstrate that those operations actually execute. Nested
native cleanup completes and callback depth returns to zero. Repeat dispatch,
external call, direct generated entry and native boundary entry remain stopped.

Additional cases exercise CRT wrapper stop guards, translation rejection,
real stdcall ExitProcess/self TerminateProcess, non-self failure, cdecl resolver
RET suppression, first-code preservation including zero, two concurrently
requesting CPUs sharing a session, independent sessions, stale certificates,
old target/USER32/cached-shim/direct-callee capability rejection, legacy hook
return diagnostics and normal malformed sentinel diagnostics. Existing
`runtime/src/dispatch_test.c` and
`tests/claude_wave4/kernel32_process_test.c` run against the same frozen runtime
under both compilers. Their expected diagnostic output is retained.

The run retains source `manifest.json`, generated C, harness, fixture,
`commands.txt`, compiler-specific logs and `evidence.json` hashes of generated
inputs/logs. Recheck with:

```sh
python3 tests/astra_wave38/test_cooperative_exit.py --check-snapshot RUN
```

Source integrity, evidence integrity and live-source drift are reported
separately. The final verified run and manifest digest are recorded in
[status/w38-exit-propagation.md](status/w38-exit-propagation.md).
Earlier failed fixture attempts are retained, not acceptance. No accepted
seal was changed. No global aggregate, sanitizer campaign, live boot or game
retranslation was performed.

## Exact remaining blockers

1. USER32: the w40 bounded implementation covers authored callbacks and the
   actual adapter/shim bodies (explicit outcomes, stop-before-argument checks,
   recursive-lock release on stopped return, terminal quarantine). Still
   blocked: default production import registration remains ordinary and
   uncertified; session binding, certified guest bodies and a separately
   reviewed host import-registration policy remain prerequisites. No
   production WM_SIZE/WM_NCDESTROY-after-stop claim is made by authored
   native callbacks.
2. CRT: the w40 BSEARCH slice added stopped admission, comparator
   pre/post-callback checks and a pre-RET guard, with a 47-operation audit of
   `crt_native.c` (BSEARCH the sole guest callback site). Still blocked:
   production CRT capability admission and an explicit-outcome service bridge
   in production callers, plus the shared Makefile CPU dependency and the
   public-header comment pending with their owners. CALLOTHER/LOCK paths need
   a control-flow and ownership proof before relaxing the conservative
   translation rejection; that rejection is unchanged.
3. Build integration must collect versioned emitted certificates, verify the
   complete native replacement closure, rebuild CPU users, and retain default
   legacy operation until separately approved. No certificate assembly or
   retranslation of real game objects has occurred here. The wave 41
   certificate-assembly owner is active on an opt-in collection step and does
   not count as done.
4. Game/session owners must bind all admitted CPUs, close all thread/callback
   admission, route child stop to the correct boundary, consume STOPPED, join
   workers, and retain session/arena/media resources until actual quiescence.
   `d2r_thread_entry_hook` still creates an unbound legacy CPU (verified
   against the live tree); CreateThread and other production thread shims
   remain uncertified. The wave 41 worker-stop-binding owner is active on
   explicit opt-in session stop binding and does not count as done; legacy
   unbound behavior is preserved until root accepts otherwise.
5. A running computation-only loop need not reach a checkpoint. Other workers
   observe stop at checkpoints; zero instructions after wall-clock publication
   is not promised. Blocked workers/media/callbacks require incomplete status
   and retained ownership, not runtime or arena destruction.

These blockers intentionally prevent this core from being treated as complete
ordinary-return game exit or shutdown acceptance.
