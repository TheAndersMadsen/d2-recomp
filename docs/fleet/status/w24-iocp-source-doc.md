# w24-iocp-source-doc

## FILES / READY TO COMMIT

- docs/reversing/adapters/IOCP.md
- docs/reversing/adapters/KERNEL32_FILES.md
- docs/fleet/status/w24-iocp-source-doc.md
- docs/fleet/outbox/w24-iocp-source-doc.md

READY TO COMMIT means this docs-only update. `docs/reversing/adapters/IOCP.md`
is a new (currently untracked) file inherited from the w19/w21 doc owners;
`docs/reversing/adapters/KERNEL32_FILES.md` carries uncommitted inherited
content from earlier wave owners, preserved unchanged except the one scoped
overlapped bullet described below. No runtime, test, suite, Makefile or code
changes; no git writes, installs, delegation, schedules or boot.

## What changed (docs only)

`docs/reversing/adapters/IOCP.md`, after direct comparison of the current
`runtime/src/winshim.c` source and the authored fixtures:

- Removed the stale claim that a write source's readability is not
  preflighted (the inherited "commitment-only mapped/PROT_NONE" sentence).
- Added the wave22 semantics: for a nonempty write,
  `d2r_overlapped_start` requires D2R_PROT_READ across the whole guest
  source range, under the IOCP mutex, after resolver/OVERLAPPED mapping
  checks and before packet reservation, source copy/allocation, worker
  startup, STATUS_PENDING, events and any socket I/O; rejection is
  ERROR_INVALID_PARAMETER (87) raw, translated to ERROR_NOACCESS (998) and
  counted in `d2r_kernel32_files_stats().bad_guest_pointer` by the kernel32
  files adapter's overlapped lane; zero-length reads and writes still need
  no buffer; a rejected submission leaves guest OVERLAPPED (including the
  hEvent low bit), events, queues and undelivered peer bytes untouched and
  the same OVERLAPPED/association is reusable.
- Kept explicitly open: OVERLAPPED permissions/layout/lifetime, no
  revalidation of sources/destinations/OVERLAPPED while pending (submission
  gate, not pinning), port-slot generations, reset obligations, disk-file
  overlapped ERROR_NOT_SUPPORTED. No full parity claim anywhere.
- Captured current hashes with scope: current `runtime/src/winshim.c`
  `6aac1c533f4dda708bdebb6e729c0146d0774c21a2223d7f84e24c9d5364ba4c`
  (includes active Bink/Winshim changes outside this scope, hence different
  from the w22 frozen `aa7c8e3c0488c939e4f07845fb9673f4dc83b5f9b7a7f63d0edd9fcace7a043a`)
  and `tests/astra_wave22/async_source_test.c`
  `3ea5fec813b7285413bcffc57064a35033066f545d18a99a96808dbdc53b1f6c`
  (equal to the w22 published hash).
- Preserved all inherited wave11/12/19 doc content, including the unrelated
  active Bink/Winshim runtime changes note at the end of the file.

`docs/reversing/adapters/KERNEL32_FILES.md`: extended only the existing
overlapped-routing bullet in "Unsupported (reported explicitly)" with the
submission readability preflight (destination WRITE / source READ, ordering,
zero-length exemption, ERROR_NOACCESS translation and stat counter). All
other inherited content untouched.

## VERIFY — actual commands and output

From repository root (gcc only per wave24 one-compiler rule; GCC/Clang and
sanitizer evidence for the frozen snapshot lives in
`docs/fleet/status/w22-async-source.md`):

```sh
RUN=$(mktemp -d build/w24-iocp-source-doc/run-XXXXXX)
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -Iruntime/include \
   -o "$RUN/async_source_test" tests/astra_wave22/async_source_test.c \
   runtime/src/winshim.c runtime/src/address_space.c -pthread
nice -n 10 "$RUN/async_source_test"
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -Iruntime/include \
   -o "$RUN/async_preflight_test" tests/astra_wave19/async_preflight_test.c \
   runtime/src/winshim.c runtime/src/address_space.c -pthread
nice -n 10 "$RUN/async_preflight_test"
python3 "$RUN/check_paths.py"   # exact path/link/symbol checks over both docs
python3 tools/repo_guard.py tree
git diff --check -- docs/reversing/adapters/IOCP.md docs/reversing/adapters/KERNEL32_FILES.md
```

Actual output (run dir `build/w24-iocp-source-doc/run-gPsdWS`):

```text
write-only: rejected before I/O, status/event/queue unchanged, peer empty
execute-only: rejected before I/O, status/event/queue unchanged, peer empty
write-execute: rejected before I/O, status/event/queue unchanged, peer empty
protected-tail: rejected before I/O, status/event/queue unchanged, peer empty
inaccessible-tail: rejected before I/O, status/event/queue unchanged, peer empty
protected-low-event-bit: rejected before I/O, status/event/queue unchanged, peer empty
unmapped: rejected before I/O, status/event/queue unchanged, peer empty
wrapped: rejected before I/O, status/event/queue unchanged, peer empty
null: rejected before I/O, status/event/queue unchanged, peer empty
async_source_test: 522 checks, 0 failures
async_preflight_test: 320 checks, 0 failures
docs/reversing/adapters/IOCP.md: links+paths checked
docs/reversing/adapters/KERNEL32_FILES.md: links+paths checked
D2R_ASYNC_SOURCE_FAULT_TESTS in fixture: True
adapter translates INVALID_PARAMETER->NOACCESS: True
bad_guest_pointer in stats: True
write source checked with D2R_PROT_READ: True
IOCP.md stale claim gone: True
RESULT: ALL OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check` on the two owned docs: exit 0, no output. The fixtures
were executed against the current working tree (winshim.c with active Bink/
Winshim changes), not the frozen w22 snapshot — that is the point of the
direct source/test comparison. sha256 of both fixtures' inputs:

- `runtime/src/winshim.c`: `6aac1c533f4dda708bdebb6e729c0146d0774c21a2223d7f84e24c9d5364ba4c`
- `runtime/src/kernel32_files_adapters.c`: `f3d72aaa9fcec168fd7497859d7c270e251ad23d5778c40f0b152fb9f50c4203`
- `tests/astra_wave22/async_source_test.c`: `3ea5fec813b7285413bcffc57064a35033066f545d18a99a96808dbdc53b1f6c`
- `tests/astra_wave19/async_preflight_test.c`: `8689b7a9a23d322e9d62931f582abf90ce4aa18350312fee239a09c86b992545`

## STATUS

Docs update done and verified: the IOCP doc no longer claims write-source
permissions are unchecked, the wave22 submission-readability semantics are
documented with current hashes and scope, and KERNEL32_FILES.md's overlapped
bullet matches the engine doc. Limits: Linux synthetic socketpair fixtures
only; no Windows differential, no game boot/menu/save or multiplayer claim,
no Apple execution claim; OVERLAPPED permissions/lifetime, pending
revalidation, port generations and full IOCP parity remain open and are
documented as such. No runtime suites or code were changed.

## PROPOSALS

None outside ownership. The w22 outbox request to this owner ("update
docs/reversing/adapters/IOCP.md") is fulfilled; fixture registration under
the aggregate owner already belongs to w24-test-catalogue.

## NEXT

Root commits the four owned files. A later owner may document
OVERLAPPED permission/lifetime validation once an implementation exists.
