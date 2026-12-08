# w22-async-source outbox

### TO root / w21-aggregate — write-source preflight ready (2026-10-07)
What: integrate the exact READY TO COMMIT list in
`docs/fleet/status/w22-async-source.md`, preserving inherited runtime changes.
Register `tests/astra_wave22/async_source_test.c` as a standalone POSIX fixture
with winshim.c + address_space.c, -pthread, C11/Wall/Wextra/Werror. It defines
its own guest-thread hook and needs no CPU source or game assets. Optional
D2R_ASYNC_SOURCE_FAULT_TESTS plus GNU --wrap=malloc/--wrap=calloc checks that
rejected submissions do not allocate. Keep existing w19 read registration.
Why: `python3 build/w22-async-source/verify.py` passes GCC/Clang source 522,
read 320 and allocation 531 checks; existing fault suites pass both compilers.
Clang ASan/UBSan passes source/read/fault with leak detection. Full real logs
and hashes are in the status/private snapshot. No pre-fix runtime reproduction
was performed; only the patched implementation was executed.
Blocking: no for scoped fix; aggregate validation belongs to its owner.

### TO root / IOCP docs owner — narrow remaining permission gap (2026-10-07)
What: update docs/reversing/adapters/IOCP.md: nonempty write sources now require
D2R_PROT_READ across the complete range at submission before allocation/copy,
pending status, events and I/O. Keep read destination D2R_PROT_WRITE and the
raw INVALID_PARAMETER / adapter NOACCESS distinction. Zero-length reads and
writes need no buffer. Remove write-source permissions from the remaining-gap
list, retain OVERLAPPED permissions/layout/lifetime, later mapping changes,
port generations, reset obligations and all other preexisting limitations.
Why: focused patched fixture rejects nine invalid source cases without guest
status/event/queue changes, traps, allocation or peer output, then successfully
reuses the same OVERLAPPED/association. Details and exact commands in status.
Blocking: no; yes for any broader async parity claim. No owned-doc changes here.
