# KERNEL32 memory-family import adapters

Files: `runtime/include/d2r/kernel32_memory_adapters.h`,
`runtime/src/kernel32_memory_adapters.c`, test
`tests/claude_wave4/kernel32_memory_test.c`.

## What this is (and is not)

The raw winshim bodies in `d2r/winshim.h` are **C functions**. They take
`d2r_memory *` as an extra first argument, and some parameter lists differ
from Win32. For example, `d2r_HeapCreate(mem, base, reserve)` is not
`HeapCreate(flOptions, dwInitialSize, dwMaximumSize)`. Declaring or
implementing those functions does **not** give the game any import coverage.

The adapters here are the x86 boundary. Each one is a `d2r_shim_fn` that:

- reads the Win32 prototype's stack dwords (`args[i]` = `[ESP+4+4i]`);
- calls the raw shim on the calling context's arena (`c->mem`);
- applies the Win32 return and LastError conventions; and
- returns the result for EAX.

The dispatcher pops `stack_bytes`, because all of these imports are `__stdcall`.

`d2r_register_kernel32_memory()` registers all 19 adapters with
`d2r_register_shim("KERNEL32.dll", name, fn, nargs, D2R_CONV_STDCALL)`. Call it
during frozen process setup: after `d2r_dispatch_init` and before any guest
thread runs. The process-wide import registry is still root's job.

## Coverage (fixed contracts, all `verified` in `metadata/win32-import-contracts.json`)

| Import | stack bytes | Adapter behaviour beyond the raw shim |
|---|---|---|
| GetProcessHeap | 0 | – (lazily created 4 MiB growable heap at 0x00C00000) |
| HeapCreate | 12 | Maps Win32 arguments to `d2r_HeapCreate(mem, 0, max(dwInitialSize, dwMaximumSize))`. `flOptions` is accepted and ignored. Allocation failure sets ERROR_NOT_ENOUGH_MEMORY (8) through the raw shim. |
| HeapDestroy | 4 | Refuses NULL and the process heap. Failure sets ERROR_INVALID_HANDLE (6). |
| HeapAlloc | 12 | Returns NULL on failure and preserves the caller's LastError, including allocation failure and a stale heap handle. The adapter restores LastError after the raw shim, which uses error 8 internally. |
| HeapReAlloc | 16 | Returns NULL and preserves LastError for a NULL, foreign or freed block and for allocation failure. `HEAP_REALLOC_IN_PLACE_ONLY` (0x10) returns the same pointer if the request fits the block's capacity; otherwise it returns NULL, preserves LastError and leaves the block intact. |
| HeapFree | 12 | `lpMem == NULL` returns TRUE and leaves LastError unchanged. A bad block or double free returns FALSE with error 87. |
| HeapSize | 12 | Returns `(SIZE_T)-1` and sets ERROR_INVALID_PARAMETER (87) on failure. |
| GlobalAlloc | 8 | Every block is `GMEM_FIXED` (`GMEM_MOVEABLE` is also treated as fixed, so handle == pointer). Failure sets error 8. |
| GlobalFree | 4 | Returns NULL on success. Returns hMem with ERROR_INVALID_HANDLE on failure. `GlobalFree(NULL)` returns NULL. |
| GlobalLock / GlobalUnlock | 4 / 4 | Identity / nonzero for fixed blocks (raw shim). |
| GlobalMemoryStatus | 4 | Adapter-native: writes the 32-byte x86 `MEMORYSTATUS` with **fixed synthetic** values (see the header `D2R_K32MEM_*`). |
| GetSystemInfo | 4 | – (raw shim: 36-byte x86 `SYSTEM_INFO`, 4 KiB pages, 64 KiB granularity, 1 CPU) |
| VirtualAlloc / VirtualFree | 16 / 12 | – (raw shim; it sets LastError) |
| VirtualProtect | 16 | `lpflOldProtect` must be non-NULL and point to a mapped DWORD; otherwise the call fails with ERROR_NOACCESS (998) **before** the protection changes. |
| VirtualQuery | 12 | `lpAddress > 0x7FFEFFFF` fails with error 87. An unmapped `lpBuffer` fails with error 998. `dwLength < 28` returns 0 with error 87 (raw). |
| IsBadReadPtr | 8 | `ucb == 0` is never bad. Otherwise the pointer is bad unless every byte is mapped and readable in the arena. Unlike the raw shim, this is not a bounds-only check. |
| IsBadCodePtr | 4 | Bad unless the byte at `lpfn` is mapped and readable. |

1.14b imports `GetSystemInfo` and `GlobalMemoryStatus` during Fog init
(BOOT.md stage 7). They are included here because they report page and
memory geometry.

These calls are **not** registered here: `GetLastError` and `SetLastError` (core
kernel32), `GlobalReAlloc`, `GlobalSize` and `IsBadWritePtr`. The last three
have no catalogue contract because 1.14b does not import them.

## Known deviations / gaps (honest list)

- **Heap caps:** `HeapCreate` with a nonzero `dwMaximumSize` commits the
  whole maximum span up front. Shim heaps created with base 0 are always
  growable, so the maximum is not a hard cap.
- **Ignored heap flags:** `HEAP_GENERATE_EXCEPTIONS` never raises, because
  there is no SEH delivery. `HEAP_NO_SERIALIZE` is ignored because the shim
  lock always serializes.
- **HeapSize:** it returns the 16-byte-rounded capacity, not the requested
  size. For example, `HeapAlloc(…, 100)` reports `HeapSize` 112. As a result,
  in-place `HeapReAlloc` with `HEAP_ZERO_MEMORY` cannot zero bytes between the
  old logical size and the old capacity.
- **Shrinking:** `HeapReAlloc` without `IN_PLACE_ONLY` always moves the block,
  even when shrinking.
- **Writability checks:** the address space has no write-permission query.
  The `lpflOldProtect` and `VirtualQuery` buffer checks only prove that the
  range is mapped and readable. A read-only target still faults through the
  guarded store (trap hook). The same applies when `VirtualProtect` makes the
  page that holds `lpflOldProtect` read-only.
- **No page access:** `PAGE_NOACCESS` and `PAGE_EXECUTE` protections are
  rejected by the raw shim (arena pages must stay readable).
- **Faulting `void` APIs:** `GlobalMemoryStatus` and `GetSystemInfo` with a
  bad pointer fault through the guarded stores. That matches the Win32 access
  violation, but there is no SEH to catch it.
- **LastError codes:** the error 998 for `VirtualProtect`/`VirtualQuery` follows
  observed Windows behaviour (also asserted by Wine's tests). The exact
  dwLength error from `VirtualQuery` is the raw shim's 87; this was not
  checked against Windows.
- **Not verified on Windows:** none of this was compared with a real Windows
  run. Every behaviour above is asserted only by the synthetic test.

## Verification

```sh
mkdir -p build/claude-wave4/kernel32_memory
SRCS="tests/claude_wave4/kernel32_memory_test.c runtime/src/kernel32_memory_adapters.c \
  runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
  runtime/src/pe_image.c runtime/src/address_space.c"
cc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include \
  -o build/claude-wave4/kernel32_memory/kernel32_memory_test $SRCS -pthread
./build/claude-wave4/kernel32_memory/kernel32_memory_test
# sanitizers
cc -std=c11 -O1 -g -Wall -Wextra -fsanitize=address,undefined -Iruntime/include \
  -o build/claude-wave4/kernel32_memory/kernel32_memory_test_san $SRCS -pthread
./build/claude-wave4/kernel32_memory/kernel32_memory_test_san
# registered table vs JSON catalogue
./build/claude-wave4/kernel32_memory/kernel32_memory_test --list
```

The test builds an in-memory PE32 that imports the 19 names. It loads the PE
with `d2r_pe_load` and installs a contract table with the catalogue's
`stack_bytes`. Every call goes through the IAT thunk via `d2r_dispatch`, the
same path as a lifted `call [IAT]`. After each call the test checks ESP and EIP
(callee pop and return address), then checks results and the guest-visible
`TEB.LastErrorValue` (`fs:[0x34]`). It also covers:

- a lifted-shape function that chains three imports under `d2r_call_guest`;
- private-heap growth past its initial 64 KiB span (640 KiB in 16 KiB
  blocks) and destroy/unmap;
- reserve/commit/protect/decommit/release with MBI checks, including a
  trapped store to a read-only page; and
- a mis-registered `HeapAlloc` that the catalogue refuses at bind time.

## Raw allocation corrections (Astra repair, 2026-10-07)

The raw shim now validates allocation flags before mutation, rejects private
WRITECOPY protections, and refuses a non-NULL unreserved COMMIT with
ERROR_INVALID_ADDRESS (487). System-picked allocation bases remain 64 KiB
aligned; reservation and commitment lengths are rounded to 4 KiB pages,
including explicit-address ranges that cross a page boundary. Recommit
preserves existing bytes. Unsupported flags (including RESET, WRITE_WATCH,
and TOP_DOWN) are rejected rather than silently removed. NULL COMMIT-only
remains unsupported; this does not implement Windows' compatibility exception.
These rules follow [VirtualAlloc](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualalloc)
and [protection constants](https://learn.microsoft.com/en-us/windows/win32/memory/memory-protection-constants).

`tests/astra_wave2/winshim_semantics_test.c` includes raw allocation negative
controls and regressions. The existing 113-call adapter suite remains a
separate dispatch/ABI check. Heap logical-size zeroing, fixed maxima,
and wrong-owner HeapSize validation
remain unresolved; this repair does not turn those prior findings into passes.
The seven layout-suite deviation pins are unchanged. See
[ASTRA_WINSHIM.md](../glm/ASTRA_WINSHIM.md) for scope and verification.
