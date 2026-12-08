# net-winsock — wave 11 terminal handoff (2026-10-07)

STATUS: done for bounded native socket lane and integration contract. Root alone
stages/commits. HEAD inspected: 80c922e. No git writes, game boot, new agents,
external messaging, third-party network probes or peer-file edits performed.
Read FLEET.md, fleet/README.md, FLEET_WAVE11.md, predecessor status/outbox,
and net-protocol status/outbox. Preserved inherited source and all prior outbox
findings. The inherited cancel_all two-pass fix was already present; this turn
validated it and expanded the regression rather than replacing correct code.

## Completed

- Retained cancellation of every live socket handle before any socket shutdown
  in final WSACleanup and reset. No socket mutex held across IOCP cancellation.
- Added four interleaved pending peer/server reads, exact per-handle FIFO and
  fixture slot-order checks, 995/zero-byte/key/OVERLAPPED/STATUS_CANCELLED checks,
  no duplicates, startup nesting and stale-token checks. 32 cleanup + 32 reset
  rounds = 256 verified cancellation packets per native test invocation.
- Preserved select/poll transport and explicit offline behavior; two-process
  loopback and both legacy offline suites pass. Tests use owned loopback only.
- Verifier now freezes all compilation source/header inputs, records hashes and
  drift, and uses one nice-10 compiler at a time with unique ignored outputs.
- Documented precise boot registration, mode, polling Host path, teardown,
  loopback containment and net-protocol capture acceptance in WINSOCK.md.

## Verification actually completed

Final snapshot: `build/net-winsock-wave11/final-w3p841c2`.
Commands (run serially, each exit 0):

```sh
nice -n 10 python3 build/net-winsock-wave11/final-w3p841c2/tests/astra_wave10/winsock_verify.py --cc gcc
nice -n 10 python3 build/net-winsock-wave11/final-w3p841c2/tests/astra_wave10/winsock_verify.py --cc clang
nice -n 10 python3 build/net-winsock-wave11/final-w3p841c2/tests/astra_wave10/winsock_verify.py --cc gcc --sanitize
nice -n 10 python3 build/net-winsock-wave11/final-w3p841c2/tests/astra_wave10/winsock_verify.py --cc clang --sanitize
python3 tools/repo_guard.py tree
```

Real output excerpts:

```text
winsock_test: 64 cleanup/reset rounds, 256 ordered cancellations, no EOF/duplicates passed
winsock_test: all checks passed (two processes, 30 ordinals, exact guest stdcall frames)
socket_stub_test: all checks passed (24 ordinals, 7 dual-proof)
socket_adapter_test: all checks passed (24 ordinals: 7 dual-proof, 17 catalogue-proof, all registered)
winsock_verify: source hash drift: none
winsock_verify: 3/3 PASS (gcc, sanitizer=False)
winsock_verify: 3/3 PASS (clang, sanitizer=False)
winsock_verify: 3/3 PASS (gcc, sanitizer=True)
winsock_verify: 3/3 PASS (clang, sanitizer=True)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Full logs: snapshot `gcc.log`, `clang.log`, `gcc-sanitize.log`,
`clang-sanitize.log`; per-test build/run logs and inputs.json in its nested
build/net-winsock-wave11 output directories. C11 -O1 -Wall -Wextra -Werror;
both sanitizer runs use ASan+UBSan with leak detection and halt-on-error.
Snapshot baseline.json and final live-drift.json document zero final drift.
Final winshim.c SHA256:
`749aff3752380125f351c985e51abb4c6b27d77aa3aacbcab0dfb6195ad4202f`.

First snapshot `frozen-sj7qlbfh` also passed all four configurations, but live
winshim.c changed its event delivery list during that run. Inspected that diff
and refreshed the entire matrix above. An interrupted Clang sanitizer run in
that first snapshot was rerun to completion, not counted from partial logs.
An initial unpublished test assertion confused Win32 995 with guest NTSTATUS;
corrected it to STATUS_CANCELLED before all reported passing runs.

## Retained predecessor evidence / limits / next step

Wave10 inventory reported 24 WS2_32 imports, no WSOCK32 imports, 148 direct sites
in 13226 exported functions; not re-extracted this turn. Its script and factual
documentation are preserved. Menu Host statically passes (0,1) at 0x44715D,
selecting 0x6C4F40 polling; alternate IOCP support does not prove Host uses it.
The installed-data main-menu report supersedes the stale empty-sandbox boot
baseline but does not prove gameplay, determinism, or networking.

No Apple SDK/device execution, real game Host/Join, cross-version compatibility,
Battle.net service work or exhaustive Windows semantic parity is claimed.
Guest writable-range preflight remains unavailable: protected output memory
may trap instead of returning WSAEFAULT. IPv4/process-global socket limitations
and other predecessor caveats remain in WINSOCK.md. Cross-socket completion
order asserted here describes this fixture/implementation, not a Windows promise.

No broad live-tree aggregate run during peer edits. Predecessor aggregate
failed stale sync/files registration tables; optimized mixer warning is another
fleet-reported issue. Their current resolution belongs to the respective
owners/root; this report does not claim the fleet aggregate is green.

NEXT: root reruns frozen acceptance after integrating adapters; boot-lead alone
runs a contained same-version loopback Host/Join probe with the documented
polling-path observations, then supplies payload evidence to net-protocol.
Integration and remaining writable-range request are in own outbox.

## READY TO COMMIT

Exact owned package (includes complete inherited wave10 source/inventory):

- runtime/src/winsock_adapters.c
- runtime/include/d2r/winsock_adapters.h
- tests/astra_wave10/winsock_test.c
- tests/astra_wave10/winsock_inventory.py
- tests/astra_wave10/winsock_verify.py
- docs/reversing/adapters/SOCKETS.md
- docs/reversing/adapters/WINSOCK.md
- docs/fleet/status/net-winsock.md
- docs/fleet/outbox/net-winsock.md

Root verification commands (serial; each automatically freezes its inputs):

```sh
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc gcc
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc clang
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc gcc --sanitize
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc clang --sanitize
python3 tools/repo_guard.py tree
```
