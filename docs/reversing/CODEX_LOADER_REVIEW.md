# Codex loader review — 2026-10-07

Owned work is complete. Verification ran on Linux aarch64, GCC 16.1.1,
with native 16 KiB host pages. No macOS/iOS execution or guest game execution
is claimed. No public runtime API was added or removed; guest addresses
remain `uint32_t`, and host pointers remain in host-side records.

Only the assigned address-space/PE-loader headers, implementations and tests,
this document, and `tools/recomp/test_loader_boundaries.py` were edited.
No git writes or edits to another fleet owner's files were performed.
All generated harnesses, binaries and fixtures from isolated verification
live in `build/codex-loader/`. The ordinary repository make targets use their
existing `build/` destinations. All new runtime/test code is independently
authored; this report contains findings and addresses only.

## Corrections

- Every memory region operation, query and bulk host-pointer request now
  honors the exact legacy `create(size)` bound. An internal 64-bit limit
  distinguishes a full reservation from the `UINT32_MAX` legacy size without
  changing the public `d2r_mem_size()` representation.
- Newly mapped pages are zeroed even on read-only remaps. Mapping identical
  permissions preserves existing bytes. Host permissions are restored from
  the union of shadow-page permissions, including shared native 16 KiB pages;
  the temporary host write permission used for zeroing never changes guest
  permissions. Guest EXEC is still never passed to host `mprotect`.
- Map/protect/unmap retain shadow-state snapshots and restore shadow
  permissions, host reference counts and host mappings after a failed host
  protection operation. Tests inject one syscall failure at a time, allowing
  the rollback syscalls to succeed.
- The PE optional directory table must fit inside the optional header, the
  section table inside `SizeOfHeaders`, and image/header sizes must respect
  their alignments. The supported directories must have consistent extents
  entirely inside the image.
- The loader validates, copies and protects each section's full
  `max(VirtualSize, SizeOfRawData)` extent. Zero VirtualSize retains initialized
  bytes; virtual tails and page padding stay zero. Aligned sections cannot
  overlap each other or header pages. This prevents raw copies or final
  permissions from reaching outside the validated section/image layout.
- File-backed RVA reads must fit wholly inside one initialized section or
  header extent. File adjacency cannot supply missing thunk words, names or
  export-table bytes from the next section's raw storage.
- Import descriptors must terminate within the import directory extent.
  Thunk source arithmetic is widened before validation; every IAT word,
  including the terminator slot, must fit inside the image. Missing OFT still
  falls back to FirstThunk. Imports by name and ordinal retain their API.
- Non-preferred loads require base relocations. HIGH/LOW/HIGHLOW arithmetic
  remains supported, with widened target checks and bounded block lengths.
  Missing or malformed relocation input cannot silently load a rebased image.
- Export targets/ordinals cannot wrap; a zero export RVA retains VA zero.
  TLS pointers preserve zero during rebase and must stay inside the image;
  callback arrays must terminate within the image and the existing 64-callback
  limit. Callbacks are recorded, never invoked by this test.
- IAT slots are patched while the image is writable, but process-global
  thunk allocation/markers are finalized only after image protection succeeds.
  A rejected image cannot consume thunk addresses, leave new marker pages, or
  damage an earlier loaded image's IAT/markers. Lookup remains exact and
  per-image, including when images share a thunk page.

The [Microsoft PE specification](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format)
defines the alignment, zero-fill and relocation fields used for this review;
the loader's explicit section-extent policy is described above.

## Verification

These exact entrypoint commands were run successfully; the Python runner
prints its complete compiler and executable commands. All three C programs
compile with `-std=c11 -O0 -g -Wall -Wextra -Werror`.

```sh
python3 tools/recomp/test_loader_boundaries.py
python3 tools/recomp/test_loader_boundaries.py --sanitize
python3 tools/repo_guard.py tree
git diff --check
```

The sanitizer command additionally uses `-fsanitize=address,undefined
-fno-omit-frame-pointer`, `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`, and
`UBSAN_OPTIONS=halt_on_error=1`. Both normal and sanitizer runs reported:

```text
runtime address_space: arena suite PASS
runtime address_space: boundary suite PASS
runtime address_space: PASS
pe_image: boundary suite PASS (22 malformed cases + positive edges)
fib.exe loader: PASS
Game.exe rebased load/unload: PASS (base 0x02000000)
Game.exe loader: PASS
runtime pe_image: PASS
Linux native host page size: 16384 bytes
loader syscall rollback: PASS (12 failure points, 16384-byte grouping)
shared thunk rollback and lookup: PASS (10 failure points, 16384-byte grouping)
loader syscall rollback: PASS (9 failure points, 65536-byte grouping)
shared thunk rollback and lookup: PASS (7 failure points, 65536-byte grouping)
mapping rollback and modeled shared host pages: PASS
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The 16 KiB cases use the native Linux host page size. The 64 KiB cases model
larger host-page grouping inside the Linux reservation, using real Linux
`mprotect`; they are not tests on a 64 KiB-page OS or an Apple platform.

Read-only load/unload of `priv/game/1.14b/PC/Game.exe` reported 3,590,120 input
bytes, preferred base `0x00400000`, SizeOfImage `0x5A6000`, entry `0x006854F2`,
334 patched imports across 15 DLLs, and 23 exports. The image layout was:

```text
.text   RVA 0x001000  VirtualSize 0x2CB8F1  R-X
.rdata  RVA 0x2CD000  VirtualSize 0x0381CE  R--
.data   RVA 0x306000  VirtualSize 0x27D440  RW-
.rsrc   RVA 0x584000  VirtualSize 0x001988  R--
.reloc  RVA 0x586000  VirtualSize 0x01FDE6  R--
```

The same file loaded at `0x02000000`, exercising its relocation directory;
all patched IAT slots resolved back to their own import records. Both image
ranges returned to guard state after unload. No 1.14d or Apple test is claimed.

## Repository failure captured during implementation

`make poc test runtime` passed the PoC, PE parser, owned loader/memory suites
and the other completed runtime suites, then exited 2 in `winshim_test`:

```text
== build/winshim_test
d2r: TRAP load from unmapped page addr=0x00100000 pc=0xfffffffc width=4 read
make: *** [Makefile:27: runtime] Error 1
```

The failure reproduced independently using the original address-space source
from HEAD and the concurrently edited shim/test:

```sh
git show HEAD:runtime/src/address_space.c > build/codex-loader/address_space_before.c
cc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include -o build/codex-loader/winshim_before runtime/src/winshim_test.c runtime/src/winshim.c build/codex-loader/address_space_before.c && build/codex-loader/winshim_before
```

This command exited 134, with the same trap and two unused-function warnings
for the in-progress `teb_slot_take`/`teb_slot_free` additions in winshim.c.
At inspection, `HeapDestroy` unmapped the heap, then `heap_ok` read its magic
without checking that its header remained mapped. The winshim owner should
validate mapped/readable heap headers before accessing them, including stale
handles after destruction.

Other proposals, outside this ownership:

- CPU owner: 64-bit loads/stores, buffer helpers and wide-register stores still
  form `addr + offset` in `uint32_t` before separate accesses. Validate complete
  widths before splitting so a top-of-space access cannot alias low memory.
  The owned 8/16/32-bit memory helpers already reject their own wrapping ranges.
- Loader-document owner/root: update LOADER.md's phase order to describe
  deferred thunk finalization. Its final 16-byte guard promise cannot be
  represented by 4 KiB shadow pages if allocation reaches the last page;
  `D2R_PE_THUNK_END` prevents allocating those addresses but does not enforce
  byte-granular traps there. The header comment now describes that accurately.
  Changing the thunk endpoint or adding sub-page guards requires coordination.

Root integration subsequently confirmed that the winshim owner corrected
the stale-heap validation and its standalone suite passed. Root reran the
normal and sanitizer loader entrypoints successfully. The aggregate runtime
gate still fails in the separately owned MPQ and User32 suites; it is not a
loader-only acceptance result. Root also corrected LOADER.md's phase order,
top-of-space permission description, and process-heap placement.

Next: complete the remaining runtime integration and run the same loader
verification on a complete, version-identified 1.14d executable when supplied.
