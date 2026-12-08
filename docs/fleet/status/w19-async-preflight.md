# w19-async-preflight — DONE, bounded read-destination preflight

Read FLEET.md, fleet/README.md, FLEET_WAVE19.md and full w17-file-preflight,
w12-adapters and inherited adapters status/outbox. Preserved inherited dirt.
No git writes, delegation, installs, schedules, canonical build or boot.
Only sequential nice10 compiler invocations against a private frozen closure.
Draft source/header/test stayed under build until GCC/Clang -Werror checks passed.

## FILES / READY TO COMMIT — exact package

- runtime/src/winshim.c
- runtime/include/d2r/winshim.h
- tests/astra_wave19/async_preflight_test.c
- docs/fleet/status/w19-async-preflight.md
- docs/fleet/outbox/w19-async-preflight.md

The runtime files contain inherited changes; this wave's delta is only the
read-buffer predicate and its header contract. runtime/src/winshim_test.c was
frozen/tested but not edited or newly claimed READY. Private evidence excluded.
READY means the bounded fix, not aggregate or full async acceptance.

## Implementation and actual path

kernel32_files_adapters.c k32_ReadFile routes nonzero OVERLAPPED through
`overlapped_io` to `d2r_overlapped_start`. This async engine recognizes sockets
through its resolver; disk-file overlapped requests remain unsupported.
Previously submission checked commitment only. Worker `io_progress` then
called recv before guest_write, consuming bytes before a protected write trapped;
`op_finish` still reported success, queued bytes=4 and signaled the event.

For nonempty read destinations, submission now uses d2r_mem_can_access with
D2R_PROT_WRITE over the entire requested range, before allocation, worker startup,
pending status or recv. Existing INVALID_PARAMETER return is preserved for bad
buffers (the unmodified files adapter translates it to ERROR_NOACCESS=998).
Write-source commitment checks retain their previous semantics via PROT_NONE.
Zero-length reads still need no buffer. No new ABI, hook, event reset or completion
behavior was introduced.

## VERIFY — exact commands and actual output

From repository root (replays the frozen deliverable, not subsequent live edits):

```sh
python3 build/w19-async-preflight/verify.py negative
python3 build/w19-async-preflight/verify.py positive
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/winshim.c runtime/include/d2r/winshim.h tests/astra_wave19/async_preflight_test.c docs/fleet/status/w19-async-preflight.md docs/fleet/outbox/w19-async-preflight.md
```

```text
gcc negative exit 1
read-only: rc=997 completion=1 bytes=4 traps=1 remaining=-1 events=1
execute-only: rc=997 completion=1 bytes=4 traps=1 remaining=-1 events=1
protected-tail: rc=997 completion=1 bytes=4 traps=1 remaining=-1 events=1
protected-low-event-bit: rc=997 completion=0 bytes=0 traps=1 remaining=-1 events=1
async_preflight_test: 226 checks, 4 failures
gcc focused exit 0
async_preflight_test: 320 checks, 0 failures
clang focused exit 0
async_preflight_test: 320 checks, 0 failures
clang sanitize exit 0
async_preflight_test: 320 checks, 0 failures
gcc fault exit 0
runtime winshim fault injection: PASS (22 injected failures)
iocp packet reservation: fault cases completed
runtime winshim: PASS
clang fault exit 0
runtime winshim fault injection: PASS (22 injected failures)
iocp packet reservation: fault cases completed
runtime winshim: PASS
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Diff check exit0/no output. Negative binary intentionally exits1; verifier
accepts that expected result. All builds C11/O1/Wall/Wextra/Werror, -pthread;
full commands in per-lane logs. Sanitizer uses ASan/UBSan, leak detection and
halt_on_error. GNU --wrap fault lanes include predecessor reservation and
160-event regressions. The printed 22 remains the old fault-suite subtotal.
No broad make poc/test/runtime gate was run (reserved for build/world owners).

The focused fixture covers read-only and execute-only mapped pages, protected
second-page tails, unmapped/wrapping/null ranges, write-only read destinations,
zero-length reads, accepted cancellation, and hEvent low-bit packet suppression.
Rejection checks unchanged full OVERLAPPED, no pending op/trap/event/packet,
four original bytes still peekable, and a successful retry using the same
OVERLAPPED/association. Accepted operations deliver one event and the expected
single packet (or suppressed packet), with no duplicates. Mappings are stable
until completion/cancellation; teardown joins workers before destroying arenas.

## Frozen evidence / drift

Snapshot: `build/w19-async-preflight/preflight-wdu3dyoz`.
Final negative logs: `negative-zv4qthl6/`; positive logs: `positive-_c0zj1g0/`.
`baseline.json` captures inherited inputs, `inherited-winshim.c` is unchanged
negative source, `frozen-sha256.json` hashes the tested package and dependency
headers/source. `prepublish-drift.json` is `{}`. Published implementation/header/
fixture bytes match their frozen tested inputs. `final-drift.json` records final
live comparison. Early private draft logs include a missing standalone thread
hook and invalid PROT_NONE fixture setup; corrected before final evidence above.

Published SHA256:

- winshim.c: `5f57ddbac048b609c81f00949f34e2874c50d5dfc1ff681564cffebbd4f4e4ba`
- winshim.h: `45cc86c455529bbffff56565e3d0cf997418c03ee03f58891d5928c61879695f`
- async_preflight_test.c: `8689b7a9a23d322e9d62931f582abf90ce4aa18350312fee239a09c86b992545`

## STATUS / PROPOSALS / NEXT

DONE for the demonstrated submission-time async read-buffer gap. Broader async
correctness remains partial: no pinning/revalidation against later mapping
changes, no OVERLAPPED permission or write-source permission preflight, no
port-token/generation validation, no concurrency-limit enforcement, no event
reset or full NTSTATUS mapping. Arena/mapping lifetime and external serialization
remain caller obligations; reset still requires quiescent submission and discards
pending work. No full async lifetime parity, game multiplayer, world or Apple
launch claim. Inherited boot context: initial save then D2.LNG failure; not rerun.

PROPOSALS: root/build owner register the standalone fixture and docs owner narrow
the IOCP.md writable-preflight limitation; exact suggestions in own outbox.
NEXT: integrate bounded package, run owner-controlled fresh aggregate, then
address independently demonstrated OVERLAPPED/source permission and lifetime gaps.
