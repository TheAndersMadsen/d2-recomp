# Native completion-port bridge

The current bridge lives in `runtime/src/winshim.c`. The sync adapter binds
CreateIoCompletionPort (four stdcall arguments) and GetQueuedCompletionStatus
(five); the files adapter routes nonzero OVERLAPPED ReadFile/WriteFile calls to
this engine when the registered socket resolver recognizes the handle.
Existing disk-file overlapped requests still return ERROR_NOT_SUPPORTED.
No import metadata was changed for this work.

The native Winsock lane invalidates its guest token, releases its socket lock,
cancels pending operations, then closes the host descriptor. Submission resolves
the descriptor with the IOCP mutex held. Every recv/send also holds that mutex,
so cancellation removes operations before close can reuse the descriptor. The
poll snapshot can retain an old descriptor number until its wake is consumed;
no removed operation performs recv/send on that number.

Guest OVERLAPPED status and completion packets are written under the IOCP
mutex. Event callbacks run after releasing it. Completed operation nodes now
carry event delivery themselves, replacing two 64-entry arrays that silently
lost signals on larger progress/cancellation batches. This needs no additional
allocation at event-delivery time. The low event-handle bit still suppresses
port packets and is cleared before invoking the event callback.

`runtime/src/winshim_test.c` queues 160 pending reads, cancels them, and checks
all cancellation statuses, event signals, packet suppression and caller LastError.
A second 160-read batch becomes ready on peer EOF and checks every success
status and event signal. Using the inherited implementation with these new
tests produces exactly two failed event-count assertions. The revised source
passes GCC and Clang C11 `-Wall -Wextra -Werror` in the frozen wave11 snapshot.
Tests use local socket pairs and the native Winsock regression uses owned
loopback endpoints. This is not evidence of game multiplayer or Apple execution.

Wave12 reserves a completion packet for every operation before accepting it,
writing pending status, or issuing socket I/O. Allocation failure returns
ERROR_NOT_ENOUGH_MEMORY with guest OVERLAPPED and buffer unchanged. The packet
is transferred to the port queue at completion, or freed when no port remains
or hEvent suppresses delivery. Reset frees pending reservations too. Reserving
also for unassociated/suppressed operations preserves the existing completion-
time association lookup. Explicit PostQueuedCompletionStatus still allocates
synchronously and reports its own allocation failure.

The opt-in `D2R_SHIM_FAULT_TESTS` regression uses the existing GNU linker wrappers
(no production fault hook). It rejects read/write submission on packet allocation
failure, then forces the next malloc to fail during accepted read completion and
cancellation. Both completions and event signals arrive; a subsequent explicit
post consumes the still-armed allocation fault and fails. Port-close and reset
cleanup also run under leak-enabled ASan/UBSan. GCC/Clang normal and fault builds
pass; the inherited source fails 17 assertions in this negative control.
Exact frozen commands and hash evidence: `docs/fleet/status/w12-adapters.md`.

Wave19 adds a submission-time writable-destination preflight to the async
lane. For a nonempty read, `d2r_overlapped_start` requires write permission
across the whole requested guest range: under the IOCP mutex, after the
OVERLAPPED mapping check and before packet allocation, worker startup,
STATUS_PENDING and any recv, it calls `d2r_mem_can_access` with
D2R_PROT_WRITE and checks every page (flat backends accept any non-execute
range). The raw engine rejects with ERROR_INVALID_PARAMETER (87); the
kernel32 files adapter translates that to ERROR_NOACCESS (998) like its
other bad-buffer rejections. Zero-length reads still need no buffer. A
rejection leaves the guest OVERLAPPED (including the hEvent low bit),
events, completion queues and the peer's undelivered bytes untouched, and
the same OVERLAPPED and port association can be reused immediately. This
is a rejection gate, not pinning: pending operations are never revalidated
against later protection or unmap changes, and the caller keeps the arena,
mappings and permissions stable until all completion/cancellation guest
accesses finish. Disk-file overlapped requests remain
ERROR_NOT_SUPPORTED. Focused fixture:
`tests/astra_wave19/async_preflight_test.c` (read-only, execute-only,
protected second-page tail, protected low-event-bit, unmapped, wrapped,
null, write-only-output, zero-length, and cancellation cases; 320 checks,
0 failures under GCC, Clang and Clang ASan/UBSan; the inherited engine
fails the four rejection cases after accepting, consuming the peer bytes,
trapping and still reporting success). Frozen commands and hashes:
`docs/fleet/status/w19-async-preflight.md`.

Wave22 closes the write-source half of that gate. For a nonempty write,
`d2r_overlapped_start` now requires D2R_PROT_READ across the whole guest
source range, checked like the read destination: under the IOCP mutex,
after the resolver and OVERLAPPED mapping checks and before packet
reservation, source copy or allocation, worker startup, STATUS_PENDING,
events and any socket I/O, it calls `d2r_mem_can_access` over the full
range with D2R_PROT_READ (flat backends accept any non-execute range).
The raw engine rejects with ERROR_INVALID_PARAMETER (87); the kernel32
files adapter's overlapped lane translates that to ERROR_NOACCESS (998)
and counts it in `d2r_kernel32_files_stats().bad_guest_pointer` like its
other bad-buffer rejections. Zero-length reads and writes still need no
buffer. A rejection leaves the guest OVERLAPPED (including the hEvent low
bit), events, completion queues and the peer's undelivered bytes
untouched, and the same OVERLAPPED and port association can be reused
immediately with a readable source. This is a submission gate, not
pinning: sources, destinations and OVERLAPPED storage are not revalidated
while an operation is pending, and the caller must keep the arena,
mappings and permissions stable until all completion/cancellation guest
accesses finish.

Focused fixture: `tests/astra_wave22/async_source_test.c` rejects nine
invalid write-source cases (write-only, execute-only, write+execute,
protected and execute-only second-page tails, protected low-event-bit,
unmapped, wrapping and null ranges) with no guest status/event/queue
changes, traps, allocations or peer output, then completes the same
OVERLAPPED with a readable source; it also covers readable cross-page and
low-event-bit forms and four zero-length source forms. 522 checks,
0 failures under GCC and Clang; the optional `D2R_ASYNC_SOURCE_FAULT_TESTS`
build adds GNU malloc/calloc wrappers and 9 extra zero-allocation
assertions (531 checks, 0 failures); Clang ASan/UBSan lanes pass. The
existing w19 read fixture still passes unchanged. Frozen commands and
published snapshot hashes: `docs/fleet/status/w22-async-source.md`.

Direct comparison for this update (2026-10-07) ran both fixtures against
the current working tree, not the frozen w22 snapshot; current SHA256:

- `runtime/src/winshim.c`:
  `6aac1c533f4dda708bdebb6e729c0146d0774c21a2223d7f84e24c9d5364ba4c` —
  also carries active Bink/Winshim changes outside this doc's scope, so it
  differs from the w22 frozen record
  (`aa7c8e3c0488c939e4f07845fb9673f4dc83b5f9b7a7f63d0edd9fcace7a043a`);
  the submission-readability predicate above is the current source.
- `tests/astra_wave22/async_source_test.c`:
  `3ea5fec813b7285413bcffc57064a35033066f545d18a99a96808dbdc53b1f6c` —
  equal to the w22 published hash.

Known limits retained after wave12:

- Port creation does not validate every nonzero file/socket token, and the
  concurrency limit is not enforced.
- Event reset at submission and full NTSTATUS mapping are not complete.
- The wave19/wave22 submission checks run once at submission — read
  destination D2R_PROT_WRITE, nonempty write source D2R_PROT_READ — and are
  not revalidated while pending. OVERLAPPED permissions and lifetime are
  not preflighted. Guest buffers/OVERLAPPED storage must remain valid and
  keep their mappings and permissions while pending.
- Reset requires quiescent submission, discards pending operations, and joins
  the worker; it is not a substitute for per-socket cancellation before teardown.
- Port slots may be reused; closed-handle generation protection is not implemented.
- Apple native stack sizing, file-sharing enforcement and pointer/TLS portability
  findings remain open in the adapter outbox. No SDK/device execution was available.

The inherited VirtualAlloc(NULL, MEM_COMMIT), existing-directory error,
MoveFileA existing-destination check, and qualified module-path changes remain
in the same uncommitted winshim source. The MoveFileA existence check is not an
atomic no-replace rename against concurrent external filesystem mutation.
