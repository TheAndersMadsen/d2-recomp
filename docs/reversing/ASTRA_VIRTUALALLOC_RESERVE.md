# Bounded reserve-only VirtualAlloc protection repair

The diagnostic reserve request `VirtualAlloc(NULL, 65536, MEM_RESERVE,
PAGE_NOACCESS)` was rejected because Winshim required READ permission before
checking whether any pages would be committed. The repair makes that READ
requirement conditional on MEM_COMMIT. Reserve-only NOACCESS and EXECUTE now
record allocation protection without mapping pages. Existing READONLY,
READWRITE, EXECUTE_READ and EXECUTE_READWRITE reservations keep their behavior.
No header, adapter, address-space, dispatcher, Makefile or old test changes.

## Primary contracts

Microsoft describes MEM_RESERVE as claiming address space without physical or
paging-file storage; subsequent commits can cover part of that reservation and
newly committed storage starts zeroed. An explicit reservation address rounds
down to allocation granularity; NULL sizes round up to pages. The test uses
this runtime's existing 64 KiB allocation granularity and 4 KiB guest pages.
[VirtualAlloc](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualalloc).

VirtualQuery groups pages by allocation, state and protection. AllocationProtect
records initial allocation protection. For reserved pages, Protect is undefined;
the test deliberately does not turn the shim's current reserved Protect value
into a Windows contract. Initial reserve and partial-commit queries verify the
allocation base, allocation protection, state, private type and run extents.
Existing managed interior-query deviations remain pinned by the old layout
suite, outside this repair.
[VirtualQuery](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualquery),
[MEMORY_BASIC_INFORMATION](https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-memory_basic_information).

Decommit returns committed pages to reserved state; release requires the
allocation base and a zero size, and frees the entire reservation. Tests check
these transitions, failed release/decommit ownership and zeroed recommit.
[VirtualFree](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualfree).

NOACCESS and EXECUTE are recognized protection constants, whereas WRITECOPY
and EXECUTE_WRITECOPY are unsupported for VirtualAlloc. This bounded change
accepts the former two only as reserve metadata. Committed NOACCESS and
execute-only remain explicitly unsupported; no implicit READ or host EXEC is
granted. Modifier combinations remain outside the supported subset and fail
rather than being silently ignored.
[Memory protection constants](https://learn.microsoft.com/en-us/windows/win32/memory/memory-protection-constants).

## Failure ownership and scope

VirtualAlloc, VirtualFree, VirtualProtect and VirtualQuery now reject an arena
whose backend has entered terminal rollback failure. A metadata-only release
must not erase a reservation in that state; a query must not write an MBI into
an inaccessible arena. New reserve+commit failures remove the shim record only
when backend rollback did not become terminal. Quiescent reset/destruction
remains the final cleanup path, with existing cleanup code unchanged.

Synthetic faults cover reservation-table allocation, commit snapshot/table
allocation, map, protection, unmap and native mprotect rollback. Recoverable
failures retain the reservation and any existing committed bytes, allowing a
later retry/release. Repeated mprotect failure leaves the arena terminal and
blocks subsequent VM operations. No protected host bytes are accessed by the
test; guarded guest loads/stores count traps. The test verifies that host
mprotect never requests EXEC.

The native test host is Linux aarch64 with 16 KiB pages. The separate 4 KiB
model wraps sysconf, mmap, mprotect and madvise: backing is RW, modeled
mprotect performs no kernel permission change, and discard is suppressed to
avoid native 16 KiB rounding erasing model neighbors. This model verifies guest
permission logic, not native 4 KiB kernel enforcement. Neither run is Apple
SDK, macOS or iOS proof. Flat fallback fidelity, MEM_RESET, general Windows
fidelity, full-product restart and the legacy-constructor combined-failure
limitation remain outside scope. No native-game rerun or canonical promotion.

## Reproduction and evidence

Artifacts are confined to
`build/astra-fleet-wave5-20261007/virtualalloc_reserve_repairs_round1/`.
The frozen original Winshim is from HEAD
`7a175cb9949f1cc6deac512df0f8ba3ed6ba3f51`, SHA256
`e1c177d114033cb7430ef8f9669c573b1c1188165980b9ccec4f1eab59991b36`.
`manifest.json` freezes required core, headers and old tests. `regression-before.c`
is the authored test run before the production edit. `candidate-test.c` and
`candidate-winshim.c` capture the final focused inputs. `verify.json` separates
intentional owned changes from unrelated live drift. `report.txt` records
exact hashes, commands and results; `*-commands.json` contains compiler/run
argument vectors and exit codes.

From the repository root:

```sh
python3 -B build/astra-fleet-wave5-20261007/virtualalloc_reserve_repairs_round1/run.py focused
python3 -B build/astra-fleet-wave5-20261007/virtualalloc_reserve_repairs_round1/run.py suites
python3 -B build/astra-fleet-wave5-20261007/virtualalloc_reserve_repairs_round1/run.py raw
python3 -B build/astra-fleet-wave5-20261007/virtualalloc_reserve_repairs_round1/run.py baseline-suites
```

Focused normal and ASan/UBSan/LSan runs pass on native 16 KiB and modeled 4 KiB.
Old-source controls fail at the authored `p != 0` reservation assertion, both
normally and with sanitizers. The existing 474-check semantics suite,
196-check layout suite/seven pins and raw Winshim/22 injected failures pass
with the candidate. All compiler runs use C11, Wall/Wextra/Werror; no more than
two compiler processes at once. Root retains integration/build ownership.

## Proposed integration

Root can add `test-virtualalloc-reserve` and a sanitizer counterpart, compiling
`tests/astra_wave5/virtualalloc_reserve_test.c` with `runtime/src/winshim.c` and
`runtime/src/address_space.c`, `-Iruntime/include -pthread`, and linker wrappers
for malloc, realloc, sysconf, mmap, madvise, mprotect, d2r_mem_map,
d2r_mem_protect and d2r_mem_unmap. Run once without arguments for native pages
and once with the other grouping (4096 on this host; 16384 on a 4 KiB host).
These GNU/LLVM linker wrappers need a separate strategy on Apple toolchains.
Sanitizer flags are `-fsanitize=address,undefined -fno-omit-frame-pointer`,
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`, and
`UBSAN_OPTIONS=halt_on_error=1`. The private runner gives exact working commands.

Request fresh independent review of the candidate and failure ownership before
commit or another separately authorized game probe.
