# Bounded native CRT cooperative stop handling

Owner: `w40-crt-exit`. Implements the BSEARCH slice of
[EXIT_PROPAGATION_IMPLEMENTATION.md](EXIT_PROPAGATION_IMPLEMENTATION.md)
using the completed [core contract](COOPERATIVE_EXIT.md). This is authored
native CRT/dispatch composition evidence, not game execution, whole-session
shutdown, or production CRT capability certification.

## Behavior and service contract

`d2r_crt_native_call` and `d2r_crt_native_try` refuse an already-stopped CPU
before guest argument access. They return **1 (handled)** on stop, including
unknown-address lookup on a stopped CPU, so predicate users cannot select
lifted fallback. Normal unsupported inputs still return zero unchanged.
Direct predicate wrappers inherit the same entry check.

BSEARCH checks stop before each comparator admission and immediately after
`svc->call_guest`, before inspecting its integer result. A stop returns 1
without another comparison, search-result interpretation, or the shared
EAX/EIP/ESP/return-slot epilogue. The common epilogue also checks stop before
reading the return address. There are no CRT-acquired locks or allocations to
release. The service boundary restores its own saved ESP/current CPU; the
outer guest boundary restores the caller's ESP. CRT does not synthesize RET
or clear stop during this unwind.

The service struct ABI is unchanged. Its existing integer result is meaningful
only while running. A cooperative host bridge must consume the explicit
`d2r_call_guest_ex` outcome and retain the session stop; it must not call the
legacy `d2r_call_guest` API on a bound CPU. The fixture supplies such a bridge
and asserts that STOPPED leaves the EAX output untouched. Its arbitrary return
values deliberately exercise zero, positive, and negative values; none is a
stop sentinel. The existing public header's claim that return 1 always means
completed RET needs the comment-only clarification requested in
[outbox/w40-crt-exit.md](outbox/w40-crt-exit.md).

This is cooperative checkpoint behavior. Concurrent publication between a
check and a later instruction is not a promise of wall-clock instantaneous
cessation. Running callback-free string/memory loops are not newly preemptible.

## Callback audit

All 47 operations in `crt_native.c` were inspected. BSEARCH is the sole guest
callback site and the sole use of `svc->call_guest`. No other function-pointer
call, dispatch call, or guest reentry exists in that module. The remaining
operations perform guest loads/stores and local memory/string/integer work.
Secure-string errors, locale incompatibility, integer overflow and unsupported
formatting return to the existing lifted fallback; they do not invoke a native
invalid-parameter handler, formatter callback, or allocator. No qsort, rand,
FILE, floating-format, or libm replacement is introduced.

This audit is of this module, not every runtime or host native adapter. It does
not justify clearing the lifter's CRT exclusion, registering CRT as cooperative,
or certifying an entire image. No core/lifter/certificate gate was changed.

## Actual-runtime acceptance

`tests/astra_wave40/crt_cooperative_exit_test.c` links the actual CRT, CPU,
dispatcher, PE loader and address-space implementations. Only TEB accessors
are fixture stubs. Three authored callback functions have fixture-only native
certificates; no production body is hand-certified and no game bytes are used.

Six normal controls cover found/rightward search, absent/leftward search and
empty search, each with a cooperative CPU and an unbound legacy CPU. They
verify exact result, comparison count, actual cdecl ESP pop/EIP sentinel,
caller marker, saved outer ESP/current CPU, and a preserved EBX canary.

Twelve stop cases combine first/second comparison, direct comparator/nested
callee stop, and three arbitrary service return values. They verify no later
comparison, fallback, caller marker or callee continuation; unchanged native
CPU state after the service returns; preserved EAX; restored nested/outer ESP
and current CPU; first exit-code preservation; and stopped repeat admission.
The service unmaps the native return-slot page after its boundary cleanup:
any accidental guest RET load faults. Repeated admission uses an unmapped ESP,
including a direct MEMSET predicate, so argument reads/writes would fault too.

The existing `crt_native_test.c` remains unchanged and verifies normal native
semantics with 378011 property/ABI cases. Its output explicitly reports zero
lifted comparisons: this run does not claim private-image differential proof.

## Verification and retained evidence

Final frozen run: `build/w40-crt-exit/frozen-5bohrnxe/`.
Actual invocation from repository root:

```sh
python3 build/w40-crt-exit/verify.py
```

The ignored runner freezes source and headers into a unique directory, records
SHA-256 `manifest.json`, and invokes one nice-10 compiler at a time. It records
exact commands in `commands.txt`, build/run logs, and live drift in `drift.json`.
Both GCC and Clang compile with C11, `-O1 -g -Wall -Wextra -Werror -pthread`.
For either compiler, the exact focused source closure (run inside the snapshot)
is:

```sh
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -pthread -Iruntime/include runtime/src/crt_native.c runtime/src/cpu.c runtime/src/address_space.c runtime/src/dispatch.c runtime/src/pe_image.c tests/astra_wave40/crt_cooperative_exit_test.c -o gcc-crt_cooperative_exit
./gcc-crt_cooperative_exit
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -pthread -Iruntime/include runtime/src/crt_native.c runtime/src/cpu.c runtime/src/address_space.c runtime/src/crt_native_test.c -o gcc-crt_native
./gcc-crt_native
```

The retained runner repeats these builds with `clang`. Both report:

```text
crt_native: 378011 property/ABI cases, 0 lifted comparisons, 34 proposed overrides PASS
crt_cooperative_exit: 6 normal + 12 stop compositions PASS; no later comparison/fallback/RET/EAX; admission and nested cleanup PASS
LIVE SOURCE DRIFT: []
```

All four compile/run pairs exit zero. The earlier `frozen-tjok28px` also passed;
the final fixture adds explicit native cdecl ESP/EIP assertions. The inherited
untracked implementation was preserved in ignored `inherited-crt_native.c`;
only stop checks/comments were added to it. No global aggregate, canonical game
rebuild, installation, git write, or live activation was performed.

The generic Makefile CRT test now needs `DEPS_crt_native := runtime/src/cpu.c`.
That owned-elsewhere change and the public-header contract comment are requested
through the outbox; focused evidence above supplies the dependency explicitly.
