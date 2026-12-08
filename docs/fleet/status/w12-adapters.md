# w12-adapters — DONE, bounded packet reservation package

Inherited dirty changes and predecessor status/outbox retained. No git writes,
peer source edits, agents, installs, schedules, canonical build or boot.

## Implementation

`ov_op` owns a reserved completion packet before ERROR_IO_PENDING is returned.
A failed reservation rejects read/write before guest status or socket mutation.
Completion/cancellation transfers the packet to the queue without allocating;
no-port/suppressed completion, failed submission, and reset release it. Explicit
PostQueuedCompletionStatus still reports synchronous allocation failure.
Reservation also applies without a port, preserving completion-time association
lookup. Wave11 allocation-free event delivery and 160-event regressions remain.

Tests use existing D2R_SHIM_FAULT_TESTS linker wrappers, with no production
fault hook or ABI change. They cover failed read/write submission, accepted
read/cancellation during an armed malloc failure, event delivery, explicit-post
failure, and cleanup after port close/reset. ASan leak checks pass.

## Verification actually run

Frozen private source/output directory:
`build/w12-adapters/reservation-ugnhot_f` (S below).
All compilers sequential, nice -n 10, C11/O1/Wall/Wextra/Werror.

From repository root:

```sh
python3 build/w12-adapters/verify.py
```

Actual output summary (complete commands/output in S/*.log):

```text
gcc normal exit 0
runtime winshim: PASS
clang normal exit 0
runtime winshim: PASS
gcc fault exit 0
runtime winshim fault injection: PASS (22 injected failures)
iocp packet reservation: fault cases completed
runtime winshim: PASS
clang fault exit 0
runtime winshim fault injection: PASS (22 injected failures)
iocp packet reservation: fault cases completed
runtime winshim: PASS
gcc sanitize-fault exit 0
runtime winshim fault injection: PASS (22 injected failures)
iocp packet reservation: fault cases completed
runtime winshim: PASS
gcc negative exit 1
runtime winshim: FAIL (17 check(s))
```

The printed 22 is the pre-existing suite's subtotal before new IOCP cases.
The negative control compiles the new tests with S/inherited-winshim.c,
unaltered pre-task source; expected failures include the accepted read on
reservation failure and lost progress/cancellation packets. The harness exits
0 only when five positive lanes exit0 and that negative lane exits1.
Sanitizer run enables ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 and
UBSAN_OPTIONS=halt_on_error=1. GNU --wrap fault tests require compatible linker.

```sh
python3 build/w12-adapters/verify-winsock.py
```

Actual output, both GCC and Clang exit0:

```text
winsock_test: overlapped socket read/write, IOCP completion and close cancellation passed
winsock_test: 64 cleanup/reset rounds, 256 ordered cancellations, no EOF/duplicates passed
winsock_test: all checks passed (two processes, 30 ordinals, exact guest stdcall frames)
```

```sh
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/winshim.c runtime/src/winshim_test.c runtime/include/d2r/winshim.h docs/reversing/adapters/IOCP.md
```

Actual: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`;
diff check exit0, no output.

## Drift and limits

S/baseline.json records original captured inputs; S/frozen-sha256.json records
tested inputs including the intentional winshim.c/test edits. No unintended
frozen-input drift. Published winshim.c/test bytes equal tested bytes.
S/drift.json records live/frozen differences: winshim.h (our comment-only contract
addition), fp80.h and dsound_adapters.h (peer changes). No live implementation
source drift among captured sources at final audit. Those changed peer headers
are not accepted by this frozen result; root must verify its integration tree.

No broad make poc/test/runtime run: build-steward gate remains reserved. No
Apple SDK/device, game sound, game multiplayer, gameplay or determinism claim.
Current game milestone remains predecessor-confirmed hero-class selection.
Port token/generation validation, concurrency enforcement, writable preflight,
event reset and full NTSTATUS mapping remain open as documented in IOCP.md.
Reset still requires quiescent submission. No catalogue changes: DSOUND ordinal
proposal/evidence and unresolved pinned SDK capture recorded in own outbox.
New protocol-tests stale-aggregate objection answered using predecessor final
26/26 evidence; no unsupported assertion of fresh aggregate acceptance.

## READY TO COMMIT — exact wave12 file list

- runtime/src/winshim.c
- runtime/src/winshim_test.c
- runtime/include/d2r/winshim.h
- docs/reversing/adapters/IOCP.md
- docs/fleet/status/w12-adapters.md
- docs/fleet/outbox/w12-adapters.md

The first four files include inherited uncommitted wave11 work. Root must stage
with that package's adapter bindings and repaired peer fixtures as described in
status/adapters.md, or select the wave12 delta against S/inherited-winshim.c.
No unrelated inherited changes are newly claimed READY by this task.
Private verification scripts/artifacts under build/w12-adapters are ignored.
The exact commands above rerun the frozen deliverable, not later live edits.

NEXT: root integrates and runs its final fresh acceptance gate; follow-up adapter
work can finish provenance-backed DSOUND catalogue rows and port token/lifetime
validation. No outstanding blocker to this bounded packet reservation fix.
