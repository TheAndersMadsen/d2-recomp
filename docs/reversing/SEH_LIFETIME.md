# Lifted-wrapper lifetime integration gate

Wave21 does **not** publish CPU or lifter integration. Safe exit coverage is
not established under existing callback contracts. The bounded wave20 registry
is correct to trust its caller's declared lifetime; it cannot observe that a
native wrapper was abandoned. Adding enter/leave around every emitted body is
insufficient when a callback escapes to host recovery.

## Concrete objection

`runtime/src/cpu.c` calls the configured CPU trap and unresolved hooks directly.
The hooks have no CPU-specific recovery/retirement handshake. Memory traps are
another independent callback boundary. The existing
`tools/recomp/difftest/harness.c` uses `siglongjmp` from CPU/memory traps,
instruction-budget exhaustion and signal recovery. `cpu.c`'s LOCK commentary
also explicitly anticipates longjmp-ing hooks. These are existing paths, not a
hypothetical guest SEH implementation.

Even an outer wrapper that funnels every ordinary body return through leave
cannot run that leave after these escapes. Clearing the entire registry before
every callback is also wrong: returning callbacks and ancestors must retain
ownership. Clearing after callback return misses the escaping case. A CPU trap
hook alone cannot cover memory callbacks, unresolved adapters, budget hooks or
signals. The recovery destination must coordinate retirement, and potentially
preserve live ancestors. That boundary is outside this package's ownership.

This is an objection to integration with the existing callback contracts, not
proof that a future explicitly restricted execution mode is impossible. Such a
mode would need an enforceable returning-or-terminal callback contract, or an
owned recovery protocol on every allowed escape path. Merely documenting
ordinary returns as the only supported exits would leave existing recoverable
failures falsely marked live.

## Reproducer and evidence

Run from the repository root:

```sh
nice -n 10 python3 tests/astra_wave21/seh_lifetime_test.py
```

The stdlib-only runner freezes CPU, memory, activation, lifter and header inputs
in a unique ignored `build/w21-seh-lifetime/verify-*` directory, hashes them,
and generates C from **authored** P-code using the actual frozen `FuncLifter`.
It privately renames body definitions and wraps their public entries in a
candidate that calls wave20 enter/body/leave. Calls between bodies still go
through wrapped entries. This candidate is test-only; no CPU fields, runtime
APIs, generator options or defaults are changed. The test reads registry fields
to construct the explicit parent and observe failure; it is not a proposed
public integration API or saved-context adapter.

Controls cover ordinary return, two nested wrappers, four identical-range
recursive activations, a PCODEFAIL early return with a returning trap, and
256 active wrappers followed by capacity rejection and ordinary cleanup.
Capacity rejection returns only to observe bookkeeping; that is deliberately
not a production guest failure policy. Retired tokens must validate as STALE.

The negative cases use test-only host recovery (not guest continuation):

- An emitted outer CALL reaches an emitted child PCODEFAIL. A CPU trap escapes
  both wrappers. Neither leave runs, and both abandoned tokens still validate.
- An emitted CALL reaches the unresolved adapter, which escapes its wrapper.
  Again, no leave runs and the abandoned token still validates.

Static CPU/registry/counters and a live test recovery activation avoid modified
automatic-object indeterminacy. Explicit invalidation **after observation** is
test teardown, not an implemented recovery fix. No production longjmp is added.
The assertions expect the counterexample; a passing test means the unsafe
candidate was rejected, not that lifetime integration passed.

Executed evidence: `build/w21-seh-lifetime/verify-ig_8jhf9/verification.json`.
GCC and Clang each compiled sequentially with C11, O1, Wall/Wextra/Werror, both
normally and with ASan/UBSan, with all compiler commands at nice10. All four
runs printed:

```text
controls: PASS (return, nested, recursive, returning trap early exit, capacity cleanup)
objection: REPRODUCED (nested trap escape: 2 abandoned owners still validate)
objection: REPRODUCED (unresolved adapter escape: abandoned owner still validates)
```

Final source check: `input drift: []`. The evidence JSON retains source hashes,
commands, return codes, stdout and stderr. Generated C and executables remain
private. This is bounded counterexample coverage; alternate entries, CRT
predicates, jumptable exits, memory escapes and signals are not dynamically
covered by this test. One demonstrated allowed escape is enough to reject the
candidate; this report does not claim exhaustive exit verification.

## Required next boundary and retained requirements

Coordinate CPU/lifter/dispatch/memory/host recovery ownership before publishing
an opt-in integration. Define stable one-time registry storage tied to a CPU
and guest-stack lifetime, serialized access, explicit current-owner capture,
entry failure policy, ordinary leave, and recovery retirement to a recorded
live boundary. Preserve destination owners and retire only abandoned children;
wave20 invalidate retires its named owner too and performs no host cleanup.
Do not initialize/clear a registry again while stale tokens may still exist.

All unresolved w18 transfer requirements remain open: saved-context destination
independent of selecting registration; exact same-CPU/stack/live recursive
owner; live native pad; stable mutable context; interior target validation;
ABI-specific register/flags/FS/ESP/EIP restoration; abandoned resource cleanup;
and nonexecution of abandoned calls. Helper errors require terminal or explicit
integration decisions. Guest ContinueExecution must not manufacture a guest
CALL, repeat the prolog, or substitute except-body unwind semantics. No landing
pad, longjmp implementation, guest resume, fault/RaiseException adapter or full
SEH integration is delivered.

The inherited FISTTP real-463-case work, CRT fallback route and standalone-main
fix remain byte-for-byte unchanged in this run's frozen lifter/CPU inputs; their
suites were not rerun and are not new acceptance evidence. No boot or canonical
build was run. Reported menu/hero/save progress, fixed D2LNG/first missing branch,
and w20-world-state2's 00464e42 -> 00464e58 boundary are context only. No world
frame, Apple launch or multiplayer proof is claimed. Aggregate gates remain
with the build owner.
