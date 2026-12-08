# w22-async-source

## FILES / READY TO COMMIT

- runtime/src/winshim.c
- runtime/include/d2r/winshim.h
- tests/astra_wave22/async_source_test.c
- docs/fleet/status/w22-async-source.md
- outbox/w22-async-source.md

READY TO COMMIT means this bounded write-source fix and its regression fixture.
The source/header contain inherited changes; preserve them during integration.
Private build evidence is excluded. No default ABI, adapter, CPU or canonical
build changes. No git writes, remotes, delegation, installs, schedules or boot.

## Implementation

`d2r_overlapped_start` now requests D2R_PROT_READ for nonempty write sources
instead of D2R_PROT_NONE. Whole-range permission checking remains under the IOCP
mutex after resolver/OVERLAPPED mapping validation and before allocations,
source copying, worker creation, pending status, events or socket output.
Bad ranges retain ERROR_INVALID_PARAMETER (87); the unchanged files adapter
translates that to ERROR_NOACCESS (998). Adapter translation is source-inspected,
not newly exercised by this direct-engine fixture. Empty reads/writes still
require no buffer. The existing read-destination D2R_PROT_WRITE path is unchanged.
No API, signature, structure or build-default changes were made.

The fixture covers write-only, execute-only, write+execute, protected second-page
tails, low-event-bit rejection, unmapped/null/wrapping ranges, readable-only,
read+write, read+execute, readable cross-page ranges, event suppression, and four
zero-length source forms. Rejection preserves all five OVERLAPPED words,
LastError, pending count, event/queue state and empty peer input. The same
OVERLAPPED/association then succeeds with a readable source. Accepted transfers
check bytes, status, event, completion key/count and absence of duplicates.
Optional GNU malloc/calloc wrappers observe zero allocations in all nine
rejected submissions (531 checks versus 522 in the ordinary build).

## VERIFY — actual commands and output

From repository root:

```sh
python3 build/w22-async-source/verify.py
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/winshim.c runtime/include/d2r/winshim.h tests/astra_wave22/async_source_test.c docs/fleet/status/w22-async-source.md outbox/w22-async-source.md
```

The verifier was executed with stdout/stderr saved to
`build/w22-async-source/verification.log`. It replays the frozen snapshot,
not subsequent live inputs. Each run uses a new private output directory.
Actual output:

```text
gcc source exit 0
async_source_test: 522 checks, 0 failures
gcc read exit 0
async_preflight_test: 320 checks, 0 failures
gcc allocation exit 0
async_source_test: 531 checks, 0 failures
gcc fault exit 0
runtime winshim fault injection: PASS (22 injected failures)
iocp packet reservation: fault cases completed
runtime winshim: PASS
clang source exit 0
async_source_test: 522 checks, 0 failures
clang read exit 0
async_preflight_test: 320 checks, 0 failures
clang allocation exit 0
async_source_test: 531 checks, 0 failures
clang fault exit 0
runtime winshim fault injection: PASS (22 injected failures)
iocp packet reservation: fault cases completed
runtime winshim: PASS
clang source-san exit 0
async_source_test: 522 checks, 0 failures
clang read-san exit 0
async_preflight_test: 320 checks, 0 failures
clang fault-san exit 0
runtime winshim fault injection: PASS (22 injected failures)
iocp packet reservation: fault cases completed
runtime winshim: PASS
logs: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w22-async-source/source-f_h3ubus/verify-cwi79sxa
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Diff check: exit 0, no output. Every compiler ran sequentially with nice -n 10,
C11/O1/g/Wall/Wextra/Werror and -pthread. Full compiler commands appear in each
lane's .log. Clang sanitizer lanes use address+undefined sanitizers, leak detection
and halt_on_error. The existing fault suite covers allocation reservation,
cancellation and the 160-event batches; its printed 22 is the inherited subtotal.
No broad make poc/test/runtime gate was run: aggregate/canonical builds remain
with their owners. These are local authored socketpair tests, no remote endpoints.

## Evidence and limits

Snapshot: `build/w22-async-source/source-f_h3ubus`.
`baseline.json` hashes inherited inputs, including frozen peer CPU headers.
`frozen-sha256.json` hashes tested sources/headers, and `prepublish-drift.json`
was `{}`. Published C/header/test bytes equal tested snapshot bytes. The runtime
source's inherited hash is recovered exactly by reversing this wave's predicate
and comment changes. No game bytes or decompiled source were added.

Published hashes:

- `runtime/src/winshim.c`: `aa7c8e3c0488c939e4f07845fb9673f4dc83b5f9b7a7f63d0edd9fcace7a043a`
- `runtime/include/d2r/winshim.h`: `502ee37f567f7e2a88e609938d686dba30e8365a31ab53db9d504efc8fb63b59`
- `tests/astra_wave22/async_source_test.c`: `3ea5fec813b7285413bcffc57064a35033066f545d18a99a96808dbdc53b1f6c`

## STATUS

Bounded defensive implementation and verification: done. Requested pre-fix
vulnerability reproduction: not performed; no before-fix runtime failure claim.
The old PROT_NONE predicate was confirmed by source inspection. Regression
execution used only the patched implementation. Therefore the original mission
is partial specifically with respect to its requested pre-fix reproduction.

OVERLAPPED permissions/layout/lifetime, pinning/revalidation after submission,
port generations and other IOCP parity limits remain unresolved. Mappings and
permissions must remain stable until guest completion/cancellation access ends.
Current inherited native evidence is menu/creation/save, not world proof; branch
recovery is in progress. No world or multiplayer claim is made here.

## PROPOSALS

See `outbox/w22-async-source.md`: register the fixture under the aggregate owner
and update IOCP documentation under its owner. No cross-owner edits performed.

## NEXT

Root integrate the exact READY package; aggregate owner run fresh integration
checks. Handle OVERLAPPED permission/lifetime validation as a separate task.
