# w21-iocp-doc — DONE, IOCP doc preflight update

Read FLEET.md, fleet/README.md, FLEET_WAVE21.md, full w19-async-preflight
status/outbox, docs/reversing/adapters/IOCP.md, winshim.c/winshim.h,
kernel32_files_adapters.c, address_space.c and
tests/astra_wave19/async_preflight_test.c. Docs-only wave: no runtime,
test, Makefile or boot changes; no git writes, installs, delegation or
schedules. Inherited dirt preserved; nothing outside ownership edited.

## Exact documentation path (correction to wave brief)

The wave brief lists `docs/reversing/IOCP.md`. The w19-async-preflight
outbox names the existing doc at `docs/reversing/adapters/IOCP.md`, and
every existing inbound link (KERNEL32_FILES.md, KERNEL32_SYNC.md,
adapters status/outbox, w12-adapters status, INTEGRATION_QUEUE.md)
resolves to `docs/reversing/adapters/IOCP.md`. No `docs/reversing/IOCP.md`
existed. Per brief, this wave owns the exact existing doc
`docs/reversing/adapters/IOCP.md` instead of creating a duplicate.

## FILES / READY TO COMMIT — exact package

- docs/reversing/adapters/IOCP.md
- docs/fleet/status/w21-iocp-doc.md
- docs/fleet/outbox/w21-iocp-doc.md

Private evidence (gitignored): `build/w21-iocp-doc/verify-20261007/`.

## Semantics applied (source/test comparison)

Verified against live `runtime/src/winshim.c` `d2r_overlapped_start`
(check order under the IOCP mutex: socket resolver, OVERLAPPED mapping,
then `d2r_mem_can_access(mem, buffer, length, write ? D2R_PROT_NONE :
D2R_PROT_WRITE)`, then allocation/packet/write-snapshot/worker/pending),
the `winshim.h` contract, `kernel32_files_adapters.c` `overlapped_io`
(INVALID_PARAMETER -> ERROR_NOACCESS 998) and the fixture's rejection
assertions. The doc now states: nonempty async socket-read destinations
require D2R_PROT_WRITE over the whole range at submission, before packet
allocation, worker startup, STATUS_PENDING and recv; raw API returns
INVALID_PARAMETER (87), files adapter maps to ERROR_NOACCESS (998);
zero-length reads need no buffer; write sources keep commitment-only
(PROT_NONE) checks; rejection leaves OVERLAPPED (incl. hEvent low bit),
events, queues and peer bytes untouched with immediate same-OVERLAPPED
reuse; it is a rejection gate, not pinning. Unresolved limits preserved
in the known-limits list: OVERLAPPED and write-source permissions not
preflighted, no revalidation against later protection/unmap, buffer/
OVERLAPPED lifetime a caller obligation, event reset at submission and
full NTSTATUS mapping incomplete, port-token/generation validation and
concurrency enforcement absent, quiescent-reset obligation, disk-file
async still ERROR_NOT_SUPPORTED.

## VERIFY — exact commands and actual output

From repository root (full log: `build/w21-iocp-doc/verify-20261007/evidence.txt`):

```sh
sha256sum runtime/src/winshim.c runtime/include/d2r/winshim.h tests/astra_wave19/async_preflight_test.c
git diff --check -- docs/reversing/adapters/IOCP.md docs/fleet/status/w21-iocp-doc.md docs/fleet/outbox/w21-iocp-doc.md
python3 tools/repo_guard.py tree
```

```text
5f57ddbac048b609c81f00949f34e2874c50d5dfc1ff681564cffebbd4f4e4ba  runtime/src/winshim.c
45cc86c455529bbffff56565e3d0cf997418c03ee03f58891d5928c61879695f  runtime/include/d2r/winshim.h
8689b7a9a23d322e9d62931f582abf90ce4aa18350312fee239a09c86b992545  tests/astra_wave19/async_preflight_test.c
(published w19 hashes identical — doc describes live source, zero drift)
clean
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Link/target check (all `IOCP.md` file references exist): w12-adapters
status, w19-async-preflight status, winshim.c, winshim_test.c,
async_preflight_test.c — all OK. Other doc claims spot-checked against
source: winshim_test.c 160-read batches (lines 2462/2488), disk-file
ERROR_NOT_SUPPORTED routing, wave12 packet reservation text.

## STATUS / PROPOSALS / NEXT

DONE for the requested doc update: the stale "writable-page preflight is
not complete" bullet is replaced by accurate submission-time semantics
with preserved unresolved limitations. No runtime/test changes, no new C
(no redundant suite), no boot/multiplayer/Apple claims made or implied.

PROPOSALS (files not owned by this wave):
- `docs/reversing/adapters/KERNEL32_FILES.md` "Unsupported" section could
  mention that a rejected non-writable async read buffer surfaces as
  FALSE + ERROR_NOACCESS (998) via the IOCP engine, cross-linking
  [IOCP.md](../../reversing/adapters/IOCP.md). Left to the files-doc
  owner; see own outbox.

NEXT: root commits the package; a later wave can address the
independently demonstrated OVERLAPPED/source-permission and lifetime
gaps (w19 NEXT item) before any full async-parity claim.
