# Dispatch registration across host sessions

2026-10-07 — w25-dispatch-check. **Tested invariant; no new runtime defect
demonstrated.** The authored regression is
`tests/astra_wave25/dispatch_integration_test.c`. Runtime, CPU, loader, host
session and existing dirty work were read-only. No game files or archive were
read or built; no proprietary bytes are present in the fixture.

## What this adds

The prior `dispatch_memory_lifecycle` round already established explicit
shutdown, duplicate-image removal, main TEB unbinding, arena release retry and
second-process thunk reuse. The contracts suite already established convention
validation, replacement/reset invalidation and frozen concurrent readers.
Those repairs are not reported as new findings here. References:

- `docs/reversing/ASTRA_MEMORY_LIFECYCLE.md`, especially round 3 and required
  caller integration;
- `docs/reversing/IMPORT_CONTRACTS.md`;
- `tests/astra_wave2/dispatch_lifecycle_test.c` and `dispatch_contract_test.c`.

The new test crosses the actual `d2r_game_session_create/start/try_join/destroy`
boundary three times, running real dispatch/PE/Winshim implementations in each
session worker. Each callback owns a new reserved arena and two independently
authored inert PE images, with a named import in alpha.dll and ordinal 7 in
beta.dll. There is no generated guest code or substitute dispatcher/TEB.

Each session checks:

1. Thunk addresses deliberately repeat, but neither previous named nor ordinal
   registrations survive. Session entry sees no dispatch arena or call stats.
2. Registration copies DLL/name identity: overwriting the caller's mutable
   registration strings does not change resolution. DLL case folding works.
3. Both imports execute and establish cached bindings. Removing/destroying the
   alpha image makes its thunk unresolved; beta remains callable with the
   correct return value and callee-pop count after alpha's actual destruction.
4. Shim reset makes beta unresolved, while its borrowed ABI contract remains
   installed. Registering the opposite convention is rejected without executing
   the shim or modifying CPU return state. Explicit catalogue replacement then
   rebinds beta with the new function and callee-pop count.
5. The worker unbinds its own arena-backed TEB and shuts down dispatch before
   freeing borrowed contracts and destroying the arena (which releases beta's
   image record). A post-release description finds no import. Shutdown is
   repeated; the host joins and destroys the session before creating another.

There are 27 checked transfers, including rejected calls, and 12 successful
shim calls across three sessions. Raw `d2r_dispatch` calls verify EAX, EIP,
ESP, stack canaries, unchanged arguments, call counts, diagnostics and restored
current-CPU TLS. This avoids `d2r_call_guest` hiding an incorrect stack pop by
restoring ESP. Conventions alternate across sessions. The polling timeout is
only a watchdog; actual successful joins establish completion and ordering.

## Negative control

Compile the same test with `-DNEGATIVE_REMOVE` and
`-Wl,--wrap=d2r_dispatch_remove_image`. Only image removal becomes a successful
no-op; all assertions remain unchanged. The cached alpha thunk erroneously
executes, and the first post-removal assertion rejects it **while the image
and arena are still alive**, before any release or stale-pointer dereference:

```text
negative-remove compile exit=0
negative-remove run exit=1
FAIL line 99: traps == (pop < 0 ? 1u : 0u)
PASS negative control rejected stale binding before image release
```

This is an intentional test double, not a claim that production removal fails.
The control exits early and is not the leak-cleanup test; the unmodified test
is the sanitizer run.

## Frozen verification

Evidence: `build/w25-dispatch-check/run-euythiwq/` (ignored/private).
`inputs.json` pins all 52 copied source/header/test files; `frozen/` contains
the exact compilation inputs. `initial-results.json` records the first GCC
compile and run with exact argv/output. `verification-results.json` records
the remaining sequential compile/run commands, working directories,
sanitizer environment, exit codes and output. `verify.py` validates snapshot
hashes before compiling. No compiler overlapped another; each ran under
`nice -n 10`, with C11, `-Wall -Wextra -Werror -O1 -g`.

Host: Linux aarch64, 16384-byte native pages. GCC 16.1.1 (20260430), Clang 22.1.8.
GCC normal compile/run both exited 0. Exact follow-up command, from repo root:

```sh
python3 build/w25-dispatch-check/run-euythiwq/verify.py clang san negative-remove
```

Actual output (the three session lines repeat for each successful run):

```text
clang compile exit=0
clang run exit=0
PASS session 0: two-image removal, copied identity, reset/contract rebind, teardown
PASS session 1: two-image removal, copied identity, reset/contract rebind, teardown
PASS session 2: two-image removal, copied identity, reset/contract rebind, teardown
PASS dispatch integration: sessions=3 checked_transfers=27 shim_calls=12
san compile exit=0
san run exit=0
PASS session 0: two-image removal, copied identity, reset/contract rebind, teardown
PASS session 1: two-image removal, copied identity, reset/contract rebind, teardown
PASS session 2: two-image removal, copied identity, reset/contract rebind, teardown
PASS dispatch integration: sessions=3 checked_transfers=27 shim_calls=12
negative-remove compile exit=0
negative-remove run exit=1
FAIL line 99: traps == (pop < 0 ? 1u : 0u)
PASS negative control rejected stale binding before image release
PASS frozen input hashes=52
```

Sanitizer flags: `-fsanitize=address,undefined -fno-omit-frame-pointer`;
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`,
`UBSAN_OPTIONS=halt_on_error=1`. No reports or suppressions. After verification,
comparing the live files to the frozen manifest returned `LIVE DRIFT: []`.

Key frozen SHA-256 values:

```text
a6350cd5c56f01a3797e84f5a0f4a8849cc00a334ddd127350aae240b6208d28 runtime/src/dispatch.c
dd64685959b4d1781be34631ec596908498c003fc5a1bebd51966a6503e3656d runtime/src/address_space.c
8aa09967358bbd92bc8d55dcc82edfb0645bd7ce9f81287db729d89cd6cde13c runtime/src/cpu.c
87e2bcf3b7e67dfb10f64ec3e4182e6ea42b4e5e2a503edd4ce53049b9397bc0 runtime/src/pe_image.c
6aac1c533f4dda708bdebb6e729c0146d0774c21a2223d7f84e24c9d5364ba4c runtime/src/winshim.c
00dc7247084266d77f67b51aa33268a1833668a3f14cbe0e0852b8e681c8959b platform/host/game_session.c
68eb12b3294075ad5e94454705175d15abf531ac6a5c389b2cae1749dce377b0 tests/astra_wave25/dispatch_integration_test.c
```

For independent review, rerun `python3 build/w25-dispatch-check/run-euythiwq/verify.py`
to include GCC normal as well. To integrate on another machine, the exact
source set is the test plus `runtime/src/{address_space,cpu,dispatch,pe_image,winshim}.c`
and `platform/host/game_session.c`, include paths `runtime/include` and
`platform/host`, and link flags `-pthread -lm`. No assets, generated contracts,
archive, SDL, Makefile changes or allocator wrappers are required.

## Remaining integration gaps and limits

The session header explicitly assigns runtime initialization and cleanup to its
`run` callback. Creating/destroying a host session does not itself reset the
dispatcher, adapters or PE allocator. This test supplies that ownership protocol;
it does not prove an existing boot callback implements it. Likewise
`d2r_dispatch_init` deliberately does not imply reset, and shim reset deliberately
does not release image/contract ownership. Neither is a newly found defect.

The prior product-caller integration gate remains separate: stop all callback
producers, join guest children, unbind every surviving arena TEB, reset each
initialized adapter, then clear dispatch and release borrowed storage. No claim
is made about live registry mutation, simultaneous guest arenas, active guest
cancellation, fault recovery, full adapter teardown, product save/reload,
Apple availability or gameplay. This bounded regression has no guest children,
video output, proprietary inputs or failure-injected destructors. Earlier
failure-path coverage was not rerun. No full aggregate or repository-wide guard
was run; the user requested scoped verification and read-only runtime work.

Proposal: register this standalone synthetic regression in an owned build/test
lane after review. No runtime fix is proposed from these results. The most
valuable next integration check is a real product callback's orderly cleanup
using this ownership sequence, under the boot owner's separate scope.
