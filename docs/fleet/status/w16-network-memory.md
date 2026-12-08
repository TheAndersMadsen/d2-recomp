# w16-network-memory — bounded handoff (2026-10-07)

STATUS: defensive implementation and fixed-path verification complete; partial
against the full mission because the requested vulnerable-version receive
reproduction was not executed. The predecessor failure mechanism was inspected
in source, not reproduced dynamically. Do not report a pre-fix failing run.

Read docs/FLEET.md, docs/fleet/README.md, wave16, complete w15-network status
and outbox, available net-winsock predecessor findings/responses and the network
mission/ownership rows in wave10–13/15. No wave14 roster or w13-network report
was present. Read completed w15-memory status/outbox and predicate contract.
Preserved dirty inherited changes. No git writes, subagents, installs,
schedules, watchers, external messages, actual game, canonical build, remote
endpoints or address_space edits. Tests use authored fixtures and owned loopback.

## Changes

- Native socket preflight now uses d2r_mem_can_access: READ inputs, WRITE
  outputs, READ|WRITE in/out lengths and select sets. Null/zero-length rules
  retained; WSADATA invalid output leaves depth and last error unchanged.
- Validation precedes receive consumption, accept/adoption and getsockopt
  SO_ERROR consumption. Write-only output buffers work through guarded stores.
  Cached native hostent output also receives a WRITE check before stores.
- Added fixed-adapter TCP receive non-consumption cases: read-only,
  execute-only, cross-page writable/read-only, unmapped, overflow and null.
  Each queued payload is subsequently received intact into valid memory;
  nonblocking empty receive then confirms no residual data. Cross-page
  rejection also leaves the writable prefix unchanged.
- Added UDP source-address and in/out-length rejection preserving payload and
  output buffer, queued accept preservation, WSADATA/FIONREAD/name/hostname/
  getsockopt/select permission checks, read-only send and write-only output
  success. Existing zero-length datagrams and optional null sockaddr retained.
- Verifier keeps private source/header snapshots and unique outputs, now under
  build/w16-network-memory. One nice10 compiler at a time.

## READY TO COMMIT — exact changed files

- runtime/src/winsock_adapters.c
- tests/astra_wave10/winsock_test.c
- tests/astra_wave10/winsock_verify.py
- docs/reversing/adapters/WINSOCK.md
- docs/fleet/status/w16-network-memory.md
- docs/fleet/outbox/w16-network-memory.md

runtime/include/d2r/winsock_adapters.h was read and remains unchanged.
Root owns integration/staging/commits. Published code/test/verifier bytes equal
the tested snapshot. Docs were updated before promotion.

## VERIFY — commands actually executed

Frozen input root: build/w16-network-memory/snapshot-flf10kkv (53 files,
including documentation/verifier; each nested verifier hashes its compilation
closure). GCC and Clang C11 -O1 -Wall -Wextra -Werror; serial compilers.
ASan+UBSan use leak detection and halt-on-error.

```sh
snapshot=build/w16-network-memory/snapshot-flf10kkv
nice -n 10 python3 "$snapshot/tests/astra_wave10/winsock_verify.py" --cc gcc
nice -n 10 python3 "$snapshot/tests/astra_wave10/winsock_verify.py" --cc clang
nice -n 10 python3 "$snapshot/tests/astra_wave10/winsock_verify.py" --cc gcc --sanitize
nice -n 10 python3 "$snapshot/tests/astra_wave10/winsock_verify.py" --cc clang --sanitize
```

All exited 0. Actual output excerpts:

```text
winsock_test: permission preflight, non-consuming TCP/UDP receive, accept and write-only outputs passed
winsock_test: 64 cleanup/reset rounds, 256 ordered cancellations, no EOF/duplicates passed
winsock_test: two fresh-arena restarts, offline/native rebinding and IOCP resolver registration passed
winsock_test: all checks passed (two processes, 30 ordinals, exact guest stdcall frames)
socket_stub_test: all checks passed (24 ordinals, 7 dual-proof)
socket_adapter_test: all checks passed (24 ordinals: 7 dual-proof, 17 catalogue-proof, all registered)
winsock_verify: source hash drift: none
winsock_verify: 3/3 PASS (gcc, sanitizer=False)
winsock_verify: 3/3 PASS (clang, sanitizer=False)
winsock_verify: 3/3 PASS (gcc, sanitizer=True)
winsock_verify: 3/3 PASS (clang, sanitizer=True)
```

Full outer logs: gcc-final.log, clang-final.log, gcc-sanitize-final.log,
clang-sanitize-final.log. Nested logs/inputs.json/drift.json under snapshot's
build/w16-network-memory/{gcc-ll9h5yex,clang-hu2zjhcr,gcc-san-mquhetys,
clang-san-_ousqkqt}. Initial gcc.log records a draft fixture failure because
PROT_NONE is rejected by mem_protect. Corrected to an execute-only committed
page before the four final passing runs; this was not a receive failure.

## Frozen dependencies / drift

Outer baseline.json retains original inputs; final-inputs.json hashes final
snapshot bytes; published-sha256.json hashes the four promoted files.
live-drift-before-promotion.json and live-drift.json are both empty objects.
No source or header drift at the bounded handoff. Frozen memory dependency:

- address_space.c: dd64685959b4d1781be34631ec596908498c003fc5a1bebd51966a6503e3656d
- address_space.h: 48aebf399bb462e5fe060a06cea9d3d7c7e18e7f4769a81a88c9268b256b5e1c

These match the w15-memory published dependency. No broad live-tree aggregate
or repo_guard tree sweep was run while peers edit. Root/build owner retains
aggregate/guard acceptance. No proprietary bytes/assets were read or added.

## Limits / next

The requested pre-fix dynamic reproduction remains unperformed. Fixed-path
regressions are the evidence here. Mapping/protection mutation must remain
serialized through host calls and guest copies; this predicate does not pin
memory. Delegated offline pure helpers and winshim asynchronous I/O retain
separate contracts. No exhaustive Windows parity, actual gameplay, Apple,
determinism or fleet-wide build claim. w16-world alone owns actual boot and
canonical build. Existing registration-failure and ordered-teardown proposals
remain in w15-network outbox; this lane does not certify their integration.

NEXT: root/build owner integrates this package with the published w15-memory
predicate and reruns the four commands on its frozen integrated closure.
