# Independent memory admission review — wave26

The completed wave24 package is acceptable for its bounded, opt-in host recovery
contract. No blocking runtime defect was found. New authored integration proves
that admission composes with the existing explicit SEH boundary API without
runtime changes. Production tracking remains disabled and is not approved by
this review.

Reviewed the six-file handoff in [w24 status](status/w24-memory-recovery.md),
its [outbox](outbox/w24-memory-recovery.md),
[MEMORY_RECOVERY.md](../reversing/MEMORY_RECOVERY.md), the actual header/source
and test, and the [w23 objection](../reversing/SEH_INTEGRATION.md).
The new [fixture](../../tests/astra_wave26/memory_admission_integration_test.c)
uses only public activation and memory APIs. It does not inspect private
registry fields or introduce mock implementations of those APIs.

## Findings and compatibility

No mandatory runtime fix is proposed. The legacy void setter and all existing
load/store signatures remain unchanged. Outside admission, dispatch still calls
the configured callback directly; NULL callbacks still select the default abort
trap. Returning callbacks still yield a skipped access/zero read, and nonlocal
callbacks still escape without automatic retirement. Constructors zero the new
private bookkeeping; there is no public memory layout change or new CPU/SEH
link dependency. The inherited permission-query work is distinct from the new
admission change and was preserved.

Exact callback/user comparison and a successful participant PROBE are required
before issuing a fresh token. Both setters reject even identical replacements
while active. Rejection preserves the installed pair and disables further
admission. Active scopes prevent destruction. Every guarded fault dispatch site,
including failed-backend faults, uses the admission dispatcher. Valid accesses
remain ordinary accesses, so callers must still check ready before owner entry.

Dispatch sets pending before invoking the callback and clears it only on observed
return. Pending prevents normal close and new admission. At the surviving catch,
recover calls the participant's RETIRE before releasing the scope; failure leaves
it locked. Successful close/recovery makes the token stale. The participant is
responsible for actual mark ownership and CPU/memory identity, and must neither
escape nor mutate the boundary on failure. The implementation cannot inspect a
native jump destination or caller-owned userdata semantics.

One nonblocking test-order refinement: `escaped()` in the older
`tests/astra_wave24/memory_recovery_test.c` calls `admit()` before its `setjmp`,
so its initial PROBE declares catch liveness before establishing that destination.
The fault occurs only after setjmp, so this does not invalidate its observed
retirement result or expose a runtime defect. For a faithful host integration
example, move boundary/admission into the initial setjmp arm before owner entry
(and follow that order in the pending CLI case). The wave26 fixture already uses
that order and independently covers the composition. No peer file was edited.

Calling recover from a still-running trap is expressly forbidden by the API;
this is a caller precondition, not detection implemented by pending. A single
pending bit cannot distinguish a running callback from an escaped callback.
No claim of enforced arbitrary-longjmp detection or pre-escape memory recovery
is made. External boundary consumption, hook/userdata mutation outside this
contract, CPU replacement, adapter/budget/signal escapes and asynchronous access
still require separate host integration.

## Independent integration evidence

The fixture has a real parent C activation containing the catch and two nested
child calls. Each child checks ready before registering its owner. The inner
body calls real `d2r_load(cpu.mem, ..., 4, ...)`, which reaches the memory callback
without invoking the installed CPU trap. Mutable recovery state lives in allocated
storage across longjmp. The participant alone closes/retires its mark and checks
CPU/memory binding. No generated game code or game bytes are used.

Five scenarios run on both flat and arena memory:

- Returning callbacks keep both owners valid until their real epilogues leave;
  normal close consumes the boundary after both children return.
- Admitted memory escape skips both child epilogues. Pending rejects ready,
  close and destruction. A deliberately failed retirement remains locked;
  retry succeeds before any CPU/owner validation or reuse.
- The legacy negative control deliberately observes both abandoned children
  still valid despite the mark, then explicitly retires them for teardown.
- Mutation inside a returning callback rejects both setter APIs and disables
  admission while permitting ordinary child epilogues and close.
- Mutation followed by escape still reaches explicit catch retirement, without
  dispatching the attempted replacement callback.

In every case the surviving parent validates and returns normally exactly once.
Both child tokens are stale after cleanup. CPU trap and replacement callback
counts remain zero. Additional configuration checks reject same-pair and changed-
pair calls through both setters, stop before child entry, then admit a fresh
scope using the original callback. Old tokens remain stale across generations.

All four GCC/Clang normal/ASan+UBSan builds passed C11, O1,
`-Wall -Wextra -Werror`; sanitizers disable recovery and retain frame pointers.
One nice10 compiler ran at a time. Draft C was compiled in private build storage
before publication; the published file is byte-identical to all four builds.
Actual output in each mode:

```text
memory admission integration: flat PASS (5 call scenarios; both setters reject same/changed pair)
memory admission integration: arena PASS (5 call scenarios; both setters reject same/changed pair)
parent returned once; abandoned child epilogues skipped; retired children stale; CPU hooks bypassed
legacy negative retains two owners until explicit teardown; no production tracking or guest resume
```

Evidence: `build/w26-memory-review/integration-b9xp7cpw/verification.json`.
Rerun the published fixture with fresh frozen inputs and unique outputs:

```sh
nice -n 10 python3 build/w26-memory-review/verify_integration.py
```

A portable direct compile recipe (freeze sources first for concurrent work):

```sh
memory_review_run=$(mktemp -d)
nice -n 10 gcc -D_DEFAULT_SOURCE -std=c11 -O1 -Wall -Wextra -Werror \
  -Iruntime/include tests/astra_wave26/memory_admission_integration_test.c \
  runtime/src/address_space.c runtime/src/cpu.c runtime/src/seh_activation.c \
  -o "$memory_review_run/memory-admission"
nice -n 10 "$memory_review_run/memory-admission"
```

## Wave24 reruns and controls

Both original scripts hardcode `build/w24-memory-recovery` output paths. To honor
ownership, byte-identical copies ran with a private working root containing a
snapshot of current live inputs and a relocated copy of the original frozen
baseline. No prior owner's build outputs were written. Exact executed commands:

```sh
cd build/w26-memory-review/review-wad8skdd
nice -n 10 python3 build/w24-memory-recovery/verify.py --live > verify.log 2>&1
nice -n 10 python3 build/w24-memory-recovery/controls.py > controls.log 2>&1
```

`verify.py --live` passed 12 suite executions (memory, address-space self-test,
wave22 SEH recovery, each GCC/Clang normal/sanitized) and all 16 expected SIGABRT
checks for poison/probe/recursive/pending. Core dumps were disabled. The four
mutation controls each failed an assertion as expected:

```text
allow-setter-mutation: rejected by assertion (expected)
forget-pending: rejected by assertion (expected)
ignore-retirement: rejected by assertion (expected)
accept-missing-catch: rejected by assertion (expected)
```

Evidence below the private root:
`build/w24-memory-recovery/verify-pab5nwun/verification.json` and
`build/w24-memory-recovery/controls-wp8a9oh0/verification.json`.
The original frozen memory source/header/test used by controls are byte-identical
to the reviewed live copies. Final checks printed:

```text
reviewed live input drift: []
relocated verification scripts: byte-identical
mutation-control baseline matches reviewed live memory source/header/test
published independent fixture matches all four compiled inputs
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The reviewed memory SHA256 values match the wave24 publication:
`address_space.c` = `839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8`;
`address_space.h` = `183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b`.

## Downstream session compatibility

Responded through [own outbox](outbox/w26-memory-review.md) to the session owner's
[combined-closure request](outbox/root-session-acceptance.md). Reran the unchanged
[session completion fixture](../../tests/astra_wave25/session_completion_test.c)
using its exact private CMake/verify.sh recipe with current frozen dependencies,
including the reviewed memory header/source. No production game session ran.

```sh
sh build/w26-memory-review/session-6muhp8gv/verify.sh > build/w26-memory-review/session-6muhp8gv/verify.log 2>&1
```

GCC, Clang and Clang ASan/UBSan each printed:

```text
session completion: PASS (16 lifetimes; natural/stop/late-stop/create-retry; poll/join idempotence; one join, output close, surface release and arena release per successful lifetime)
```

`Session frozen input hashes: PASS (183 files)`, compiled dependency count 55,
and `Session live compiled dependency drift: []`. Exact logs/binaries:
`build/w26-memory-review/session-6muhp8gv/verify-QjHVxa/`;
compiled hashes and fixture hash: adjacent `review-audit.json`.
No new session negative controls were needed; the owner's existing controls were
read, not rerun. This establishes default-mode session compatibility with the
new memory implementation. It does not establish session behavior with active
admission or authorize session-wide tracking.

## Handoff limits

No runtime source, shared build configuration, canonical output or git state was written.
Only the owned fixture/report/status/outbox and private build area were changed.
No installs, nested agents, schedules, boot, Apple device or real-game tests ran.
Aggregate gates remain with their owner; this review does not claim an aggregate
pass. Optional Linux session registration and focused integration-test registration
belong to the build owner. Future host integration must audit every permitted
escape and wrapper exit before production admission/tracking. No guest state
restoration, arbitrary-longjmp support, host resource unwind or guest resume is
proved.
