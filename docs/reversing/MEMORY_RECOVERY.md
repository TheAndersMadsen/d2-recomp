# Optional memory callback admission and host recovery

Wave24 adds an opt-in, single-scope admission protocol to
`runtime/include/d2r/address_space.h` and `runtime/src/address_space.c`.
It addresses the concrete [wave23 memory escape objection](SEH_INTEGRATION.md)
for a cooperating host catch. No production caller enables it automatically;
CPU, lifter, SEH and boot sources are unchanged. The legacy callback path still
reproduces the two-abandoned-owner objection by design.

## Enforced boundary

`d2r_mem_recovery_begin` compares the exact current non-NULL trap function and
user pointer with the expected pair, requires a catch participant, and calls
its PROBE operation before admitting anything. The memory object stores the
participant/context and issues a fresh, nonzero, nonwrapping token. One active
scope per memory is supported; nested scopes on that memory are rejected.
Failure leaves the output token untouched. A token expires with its memory
object; storage/address reuse after destruction is outside its lifetime.

While the scope is active, both trap setters reject every replacement,
including the same pair. The new `d2r_mem_try_set_trap` reports -1; the existing
void setter remains source-compatible and latches rejection. Neither changes
the installed callback. Rejection makes subsequent `ready` calls false until
the scope is closed or recovered. Destruction returns -1 and preserves the
memory object while any scope remains active. Outside an active scope, the
legacy setter, default abort trap and returning/nonlocal callbacks retain their
prior behavior. No public memory structure layout is exposed or changed.

`d2r_mem_recovery_ready` is the required gate immediately before each optional
owner entry. It checks memory/token identity, scope state and the participant's
PROBE. A callback fault also checks admission before dispatch. A returning
callback clears its pending latch and leaves owners live for their normal
return epilogues. A callback that escapes leaves the latch set; further owner
admission and normal close are refused. A fault in a rejected, pending,
reentrant or failed-PROBE scope goes to the default abort trap, without invoking
the configured callback. Nested faulting memory callbacks are unsupported.
Valid memory accesses are not themselves owner-entry gates.

At normal completion, `d2r_mem_recovery_close` asks the participant to CLOSE its
boundary. At the surviving host catch, `d2r_mem_recovery_recover` asks it to
RETIRE abandoned owners **before CPU or owner reuse**, then releases the memory
scope only on success. Failed retirement leaves the scope locked for retry or
an explicit terminal decision. A recovered or closed token is stale; later
scopes never reuse its generation. Recovery is also allowed without a pending
memory callback, so a declared non-memory escape may retire the same boundary.
It does not claim to admit those other escape paths.

## Host responsibilities and honest limits

The participant is a trusted callback taking PROBE, CLOSE or RETIRE and
returning 0 on success. It must return, must not reenter memory APIs, and must
not mutate its boundary on failure. Its stable context exclusively controls
boundary consumption, verifies CPU/memory binding and declares the actual live
catch. It must retain its context, callback userdata and token for the entire
scope. PROBE is a declaration checked by host code: C cannot prove a native
`setjmp` destination is live, inspect the semantics of a function pointer, or
prevent a malicious participant from lying. The memory layer enforces stable
pointer configuration, not immutable contents of caller-owned userdata.

The authored test binds the participant to a stable CPU, memory object and
wave22 recovery mark. CLOSE calls `d2r_seh_recovery_close`; RETIRE calls
`d2r_seh_recovery_retire`. Its host catch owns the live declaration and mark;
only the participant consumes that mark. Production integration must provide
an equivalent reviewed host adapter. No private SEH registry fields are read
by the participant to invent a liveness predicate.

The catch establishes its mark and live `setjmp` extent before entering any
escaping code. Modified recovery state must live outside nonvolatile automatic
objects made indeterminate by `longjmp`. A helper that returns after `setjmp`
is not a live destination. On normal return, leave child owners, close the
memory scope through the participant, then leave the catch extent. On escape,
call memory recovery at that exact surviving catch before any CPU/registry
reuse. Calling recovery or close from inside the still-running trap is a
contract violation; pre-escape retirement through this memory API is not
supported. Callbacks, participant operations and mapping changes require
external serialization. These APIs are not async-signal-safe.

This is explicit host participation, not arbitrary-longjmp detection. Pending
only records entry without an observed return. CPU-hook mutation, CPU/memory
replacement, external boundary consumption, adapter/budget/signal escapes and
all ordinary/alternate/CRT/jumptable exits still need coordinated admission.
Consumers must reject every unsupported path before enabling optional tracking.
Memory scopes alone do not enable wrappers, release host resources, restore
CPU/FS/guest stack state, or implement native guest continuation.

## Verification and rerun

All fixtures are authored; no game bytes were used. Draft C remained under
ignored `build/w24-memory-recovery/` until GCC and Clang compiled it warning-clean
with C11, O1, Wall/Wextra/Werror. Each also ran ASan/UBSan with recovery disabled.
One nice10 compiler ran at a time against frozen inputs and unique outputs.
The private verifier is rerunnable against published inputs:

```sh
nice -n 10 python3 build/w24-memory-recovery/verify.py --live
nice -n 10 python3 build/w24-memory-recovery/controls.py
```

The memory test proves exact-pair and missing-participant rejection, a false
catch declaration, CPU binding mismatch, stale/foreign tokens, mutation through
both setters and inside a returning callback, destruction lock, normal CLOSE
ordering, retirement failure/retry, preservation of a surviving parent, and
retirement of two abandoned owners on flat and arena backends. Returning
callbacks preserve owners. Guards, page straddles, 32-bit wrap, read-only and
write-only permission checks, unmapping and nontrapping queries are covered.
The same binary accepts `poison`, `probe`, `recursive` and `pending` arguments;
each deliberately exercises an invalid faulting scope and must exit via SIGABRT.
The verifier disables core dumps and checks that exit and the default trap log.

The legacy escape negative control intentionally observes both abandoned owners
still live, then explicitly retires them for teardown. Four private implementation
mutations (allow setter replacement, forget pending, skip retirement, accept a
missing catch) are rejected by assertions. The unchanged wave23 emitted-C
runner on a private snapshot still reproduces its default-mode objection and
passes its explicit-catch positive control. Address-space self-tests and the
wave22 recovery suite pass under both compilers and sanitizer configurations.
See the exact evidence directories and output in
[the owned status](../fleet/status/w24-memory-recovery.md).

For a portable focused rerun without the private verifier, from the repo root:

```sh
mkdir -p build/w24-memory-recovery
memory_run=$(mktemp -d build/w24-memory-recovery/recheck-XXXXXX)
memory_inputs='runtime/src/address_space.c runtime/src/cpu.c runtime/src/seh_activation.c runtime/include/d2r/address_space.h runtime/include/d2r/cpu.h runtime/include/d2r/fp80.h runtime/include/d2r/seh_activation.h tests/astra_wave24/memory_recovery_test.c'
sha256sum $memory_inputs > "$memory_run/before.sha256"
for src in $memory_inputs; do
  mkdir -p "$memory_run/snapshot/$(dirname "$src")"
  cp "$src" "$memory_run/snapshot/$src" || exit 1
done
(cd "$memory_run/snapshot" && sha256sum -c ../before.sha256) || exit 1
for cc in gcc clang; do
  for mode in normal san; do
    memory_flags=''
    if [ "$mode" = san ]; then
      memory_flags='-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'
    fi
    nice -n 10 "$cc" -D_DEFAULT_SOURCE -std=c11 -O1 -Wall -Wextra -Werror $memory_flags \
      -I"$memory_run/snapshot/runtime/include" \
      "$memory_run/snapshot/tests/astra_wave24/memory_recovery_test.c" \
      "$memory_run/snapshot/runtime/src/address_space.c" \
      "$memory_run/snapshot/runtime/src/cpu.c" \
      "$memory_run/snapshot/runtime/src/seh_activation.c" \
      -o "$memory_run/$cc-$mode" || exit 1
    nice -n 10 "$memory_run/$cc-$mode" || exit 1
  done
done
sha256sum -c "$memory_run/before.sha256" || exit 1
```

Aggregate build gates belong to w21-aggregate; this package does not run them
against shared outputs. Actual menu/hero/save and 15/46 reviewed targets at the
last known check are inherited context; unit-creation recovery remains active.
No world frame, Apple launch, multiplayer or guest-resume proof is claimed.
