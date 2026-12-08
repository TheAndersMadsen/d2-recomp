# Wave23 wrapper integration decision

Production integration remains **blocked** under the existing callback
configuration APIs. Wave23 delivers the requested tested-objection fallback;
it publishes no CPU fields, tracking enable API, lifter option, wrapper, or
default change. The private candidate proves that wave22 recovery works with
emitted bodies when every relevant host catch participates. A memory callback
which bypasses that participation still abandons valid owners, even with a
registered recovery mark and cooperating CPU callbacks.

This is a bounded integration objection, not a defect in wave22's explicit
protocol or a claim that restricted execution can never be implemented.
Read [SEH_RECOVERY.md](SEH_RECOVERY.md) and
[SEH_LIFETIME.md](SEH_LIFETIME.md) for their respective contracts.

## Exact remaining boundary

`FuncLifter.emit_load` emits `d2r_load(c->mem, ...)`. For a four-byte load,
`cpu.c` delegates to `d2r_load32`; `address_space.c` invokes the memory object's
own trap callback on access failure. That callback need not invoke `d2r_trap`
or the unresolved hook. The existing difftest harness independently installs
CPU and memory callbacks, and its `bail`, instruction-budget and signal paths
escape with `siglongjmp`. These are existing execution contracts.

`d2r_memory` is opaque to CPU/lifter code. `d2r_mem_set_trap` returns no previous
callback, exposes no callback-contract query or configuration generation, and
permits replacement independently of CPU callback configuration. Therefore a
CPU-hook declaration alone cannot establish whether that memory callback
returns, escapes to a cooperating catch, or escapes to an unregistered catch.
Installing a replacement memory hook would change caller behavior without a
way to recover the old callback through the public API. Merely asserting that
all callbacks cooperate does not implement the requested explicit rejection
of unsupported configurations.

Wave22's mark records an owner prefix; it does not intercept control transfer.
Mark presence is not sufficient admission evidence. Retiring all owners before
every callback would also be wrong: the returning-callback controls need those
owners to remain live, and an inner catch must preserve its live parent.

The minimum coordinated next step is a memory/host execution contract with
verifiable admission and mutation rules. Unsupported configurations must be
rejected before owner registration or body execution. Memory hooks, CPU hooks,
unresolved/adapters, budget exits and signal recovery must all either return,
terminate, or reach a declared catch that retires before CPU/owner reuse.
Replacing hooks or the CPU's memory during tracking must invalidate admission
or be rejected. A blanket caller promise is not a tested configuration gate.
Asynchronous interruption of registry mutation requires separate analysis;
the registry API is not async-signal-safe. Actual host catches and memory
configuration are outside this task's owned files, so changes are proposed in
the agent's outbox instead of publishing a partial CPU-only implementation.

## Executable evidence

Run:

```sh
nice -n 10 python3 tests/astra_wave23/seh_integration_test.py
```

The runner freezes and hashes the live CPU, address-space, registry, lifter,
headers, its own source and the wave22 recovery test into a unique ignored
`build/w23-seh-integrate/verify-*` tree. The frozen real lifter emits seven
small **authored** P-code bodies. Private public-entry wrappers call
enter/body/leave; cross-body calls still use the wrapped names. No generated C
or game material enters a tracked source path. The fixture reads registry
fields only to maintain explicit test parentage; it is not a production
current-owner API or saved-context adapter.

The emitted suite checks:

- Normal return, two nested wrappers, four recursive owners with identical
  ranges, and a returning PCODEFAIL trap followed by normal leave/close.
- Nested CPU trap and unresolved-adapter host escapes, with both immediate
  pre-escape retirement and retirement as the first catch-site registry action.
  All abandoned owners become stale; abandoned body returns never execute.
- A catch inside the unresolved callback of an emitted parent. Two emitted
  descendants escape; the parent's owner still validates and its real wrapper
  returns normally exactly once. This is host recovery, not guest resume.
- A returning memory trap through an emitted LOAD and normal wrapper cleanup.
- The same LOAD's independent nonlocal memory escape: zero CPU callbacks,
  two bypassed wrapper epilogues, one still-live recovery mark, and two
  abandoned tokens which still validate. Only after recording this deliberate
  candidate contract violation does test teardown retire them.
- A positive control for that same memory escape, with explicit catch-site
  retirement before validation; both tokens become stale.

Static mutable fixture state and live setjmp activations avoid indeterminate
modified automatic objects. No signal is raised. The inherited wave22 test is
also built and executed from the same frozen sources to retain its real CPU
callback, parent-prefix, stale-mark, identity, capacity and exhaustion checks.

Executed evidence: `build/w23-seh-integrate/verify-dc0hk_z4/verification.json`.
All eight builds/executions passed: GCC and Clang, each normal and ASan/UBSan,
each running emitted and inherited wave22 suites. C11 O1 Wall/Wextra/Werror;
one nice10 compiler at a time. Full commands, outputs, exit codes, source
hashes, generated-C hash and empty input drift are in that JSON. All four
emitted runs printed exactly:

```text
emitted controls: PASS (return, nested, recursive, returning trap, close)
emitted recovery: PASS (trap/unresolved escapes, pre/catch retirement, surviving emitted parent, no abandoned return)
objection: REPRODUCED (memory escape bypasses CPU hooks; marked boundary retains 2 abandoned owners)
memory control: PASS (explicit catch retirement stales both owners)
```

The runner's final output was:

```text
input drift: []
evidence: build/w23-seh-integrate/verify-dc0hk_z4
```

Success is acceptance of this objection/positive-control package, **not**
acceptance of wrapper integration. The unsafe candidate stays private. No
tracking API is offered that could admit the unsupported configuration.

## Scope retained

Alternate-entry, CRT-predicate, jumptable, budget and signal exit coverage is
not claimed by the new dynamic tests. One concrete independent memory escape
already rejects CPU-only admission; no exhaustive ordinary-exit audit is
claimed. The inherited wave22 suite adds CALLOTHER/x87 and dispatch/extern
callback coverage but does not make missing paths safe automatically.

`runtime/src/cpu.c`, `runtime/include/d2r/cpu.h` and
`tools/recomp/pcodelift.py` were read-only. The inherited `_flag_facts` null
output fix, FISTTP463 work and CRT routing are preserved; their suites were
not rerun and supply no new acceptance claim here. There is no new dependency
on the activation module for production CPU code.

Guest continuation remains unsupported: exact saved-context ownership, live
native pads/interior targets, stable context, CPU/FS/stack restoration and
host-resource cleanup still require the contracts in [SEH.md](SEH.md).
No arbitrary longjmp detection is implemented or promised. No canonical build,
game boot, world frame, Apple launch or multiplayer test was run. Reported
menu/hero/save and 15/46 reviewed-target recovery are context only;
w22-world-unit retains exclusive boot/canonical ownership. Aggregate gates
remain with w21-aggregate; this test writes only its own private outputs.
