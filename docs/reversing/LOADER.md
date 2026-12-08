# LOADER.md — emulated memory map & PE loader (runtime/pe_image, address_space)

Status: **binding for M1+** (agent `pe-loader`, 2026-10-06). Every agent that
places anything in the emulated linear space — shims, platform shell,
dispatcher, lifter — follows this map. Implemented by
`runtime/src/address_space.c` (the arena) and `runtime/src/pe_image.c`
(the loader); verified by `runtime/src/pe_image_test.c`.

## 1. The arena

`d2r_memory` is a flat 32-bit linear space backed by one 4 GiB `PROT_NONE`
`mmap` reservation (`MAP_NORESERVE` where available) on 64-bit hosts.
Nothing is accessible until committed:

```c
d2r_memory *mem = d2r_mem_reserve();            /* whole 4 GiB, all trapping */
d2r_mem_map    (mem, addr, size, prot);         /* commit    (D2R_PROT_*)   */
d2r_mem_protect(mem, addr, size, prot);         /* re-protect committed      */
d2r_mem_unmap  (mem, addr, size);               /* back to guard state       */
```

* All lifted-code accesses go through `d2r_load8/16/32`, `d2r_store8/16/32`,
  `d2r_copy`. Each access is bounds- and permission-checked against a 4 KiB
  **shadow page table**; violations call the trap hook (`d2r_mem_set_trap`).
  **Trapping never relies on SIGSEGV handlers** — guard pages work identically
  under ASan/UBSan and on iOS.
* Permissions are `D2R_PROT_READ | D2R_PROT_WRITE | D2R_PROT_EXEC` (4 KiB
  granularity). `EXEC` is tracked in the shadow only — it is **never** passed
  to the host (the arena is data-only; lifted code is native C and iOS forbids
  W+X). A store to a read-only page traps; a load from unmapped space traps.
* Host page size may exceed 4 KiB (16 KiB on Apple Silicon). The arena keeps
  per-host-page reference counts so partially-shared host pages stay
  consistent; the *semantic* granularity for traps is always 4 KiB.
* `d2r_mem_host_ptr(mem, addr, len)` returns a host pointer for a validated,
  fully-committed, readable range — use it for bulk ops only, and honor the
  page protections when writing through it.
* `d2r_mem_create(size)` survives unchanged for old callers/tests: it
  reserves the full space and commits `[0, size)` RW, and `d2r_mem_size()`
  keeps bounding every access (legacy M0 contract).
* Allocation rule for everything in this file: **regions must be explicitly
  committed before first touch.** A shim or shell that needs heap/stack/TEB
  space must `d2r_mem_map` it first (see §5 proposals).

## 2. Linear memory map (binding)

| Range | Size | Use | Committed by | Protection |
|---|---|---|---|---|
| `0x00000000–0x0000FFFF` | 64 KiB | **NULL-page guard** — never mapped; catches lifted-code null derefs | — (stays guard) | traps |
| `0x00010000–0x001FFFFF` | ~2 MiB | low memory hole (DOS-era compat area). Unmapped; do not use | — | traps |
| `0x00200000–0x002FFFFF` | 1 MiB | **main thread stack**, grows down. TEB records `stack_limit=0x00200000`, `stack_base=0x00300000`; initial `ESP = 0x002FF000` (args/env block, if any, goes at the very top) | shell at thread start | R/W |
| `0x00400000–0x009A5FFF` | 0x5A6000 | **image**: Game.exe at its preferred ImageBase (1.14b: base `0x400000`, SizeOfImage `0x5A6000`, entry `0x6854F2`) | `d2r_pe_load` | headers R; `.text` R-X; `.rdata` R; `.data` R-W (bss tail zeroed); `.rsrc`, `.reloc` R |
| `0x00C00000–0x00FFFFFF` | 4 MiB | **initial process heap** (winshim `HeapAlloc`/`GlobalAlloc`); may grow into the next range | winshim | R/W |
| `0x01000000–0x0FFFFFFF` | 240 MiB | process-heap growth and additional heaps / big game allocations, coordinated by winshim's reservation registry | winshim/shell | R/W |
| `0x10000000–0x7F7FFFFF` | ~1.8 GiB | free arena: native-side buffers, file views, video surfaces mirrored for lifted code, future modules. Allocate top-down from `0x7F000000` to keep the low end dense | consumers | as needed |
| `0x7F800000–0x7F91FFFF` | 1.1 MiB | **native D2Gfx driver region** (`d2r_d2gfx_install`): 54-slot table, native entry addresses, 8-bit framebuffer at `+0x10000` — see VIDEO_SEAM.md | d2gfx_driver | R/W |
| `0x7FF50000–0x7FFEFFFF` | 640 KiB | **system region** (XP x86 style): `PEB = 0x7FFDF000`, main-thread `TEB = 0x7FFDE000`, further TEBs at `0x7FFD4000`, `0x7FFD3000`, … descending | shell per thread | R/W |
| `0x7FFF0000–0xFFEFFFFF` | ~2.1 GiB | unmapped. Win32 "kernel" space (`0x80000000+`) reads trap loudly | — | traps |
| `0xFFF00000–0xFFFFFFF0` | ~1 MiB | **IAT thunk region** (see §3). Committed 4 KiB pages stay R/W | `d2r_pe_load` | R/W |
| `0xFFFFFFF0–0xFFFFFFFF` | 16 B | reserved; no thunk addresses allocated | — | no byte-granular guard guarantee |

Legacy/test note: `d2r_mem_create(size)` commits `[0, size)` so ad-hoc tests
can ignore mapping; production code must not rely on that convenience.

## 3. Synthetic imports: thunk addresses & the dispatcher contract

Windows resolves imports to DLL code; we resolve them to **native shims**.
The loader walks the import directory and, for *every* import, writes a unique
synthetic "thunk address" into the image's IAT slot:

```
thunk region  : 0xFFF00000 .. 0xFFFFFFF0, 16-byte stride, process-global bump
thunk address T: 0xFFF00000 + 16 * n          (unique per imported function)
IAT slot       : [image_base + FirstThunkRVA + 4*i] = T
```

Each allocated thunk address backs a small marker **record** readable in the
arena (pure bookkeeping for dumps and the dispatcher; never executed):

```
T+0 : 0x4B4E4854 "THNK"      T+8 : linear address of the patched IAT slot
T+4 : thunk index            T+12: 0
```

Lookup API (`d2r/pe_image.h`):

```c
const d2r_pe_thunk *t = d2r_pe_thunk_lookup(img, T);  /* NULL if not a thunk */
/* t->dll ("KERNEL32.dll"), t->name ("GetTickCount"), or
   t->by_ordinal + t->ordinal (e.g. WS2_32!9) ; t->iat_slot = linear slot  */
```

Dispatcher rule (indirect `call [eax+0x14]` whose target lands in
`0xFFF00000–0xFFFFFFF0`): look the target up in the process thunk table and
call the registered native shim; a thunk with **no** registered shim traps
loudly in debug builds (hook it with a `not implemented` stub, never silence).
Thunk pages stay committed R/W so successive `d2r_pe_load` calls can share
pages; a stray *write* there only damages marker words, never game data.
Example (1.14b Game.exe): `KERNEL32!GetTickCount` lives at IAT slot
`0x006CD234`, currently pointing at thunk `0xFFF00570`.

## 4. What `d2r_pe_load` does (Windows-loader order)

```c
d2r_pe_image *img;
if (d2r_pe_load(mem, file_bytes, len, base /* 0 = preferred */, &img)) ...
```

1. Parse headers/tables **from the file bytes only** (never the half-built
   image; mirrors `tools/recomp/pe.py`). PE32/i386 only; sane
   `SizeOfImage`/`SizeOfHeaders`/section table enforced.
2. Choose the linear base (requested `base`, or the preferred ImageBase).
   Requires: section-aligned, ≥ 64 KiB, below the thunk region, and the whole
   `[base, base+SizeOfImage)` range still guard space (`d2r_mem_is_free`).
3. Commit the range R/W; copy `SizeOfHeaders` + every section's raw data;
   zero each section's virtual tail (`.data` of 1.14b Game.exe has a
   0x27D440−0x43000 ≈ 2.4 MiB bss tail).
4. Apply base relocations (`HIGH`, `LOW`, `HIGHLOW`; `ABSOLUTE` skipped) when
   the base differs from the preferred one (delta ≠ 0).
5. Walk imports and reserve prospective thunk addresses without advancing
   the process-global allocator. Patch the writable IAT with those addresses;
   allocation and marker records are finalized only after image protections
   succeed (§3).
6. Record exports (name + ordinal + forwarder strings) and the TLS directory
   (`d2r_pe_tls_info`: raw range, index, callbacks VAs post-relocation,
   callback count). TLS callbacks are *recorded*, not invoked — the shell
   decides when/whether to run them.
7. Final protections from section characteristics: whole image R first, then
   `.text` etc. per `MEM_*` flags (`EXEC`/`WRITE`/`READ`; read-implied).
   Alignment gap pages inside the image read as R, matching loader behavior
   closely enough for data reads; writes there trap.
8. Finalize thunk addresses and marker records. A rejected image cannot
   consume allocator slots or damage previously loaded images' thunk markers.

The last 16 bytes of the guest address space are excluded from thunk
allocation. Since memory permissions use 4 KiB shadow pages, those bytes
can still be mapped when a thunk occupies their page; this is not a
byte-granular top guard.

`d2r_pe_destroy` unmaps the image range; thunk pages stay committed by design.

Known deviations from the real loader (all deliberate): no delay-load
imports yet, no bound-import shortcut, no `LOAD_LIBRARY_*` security flags, no
SEH/exception-directory handling, exports/TLS parsed but not "activated".
Game-side note: 1.14b Game.exe imports 334 functions from 15 DLLs (incl.
`WS2_32` by ordinal) and exports 23 functions.

## 5. Cross-agent agreements & open proposals

* **Stacks**: commit the full 1 MiB up front (`d2r_mem_map` R/W). Stack-overflow
  detection: lifted code touching below `stack_limit` traps via the shadow —
  good enough for M1; a dedicated guard page below the limit can be added by
  mapping `[limit-4KiB, limit)` as unmapped.
* **TEB/PEB**: shell maps `0x7FFDE000`/`0x7FFDF000` R/W and installs arena
  TEBs per `d2r/teb.h` mode 2; `TEB.self` = the linear address, exactly like
  Windows.
* **Heaps**: `D2R_HEAP_DEFAULT_BASE` is `0x00C00000`, beyond the image's
  `0x009A6000` endpoint. Process and explicit heaps map their reservations
  before writing heap metadata. `HeapDestroy` unmaps explicit heaps; stale
  handles must be rejected before reading their headers.
* **PROPOSAL to dispatcher owner**: keep one process-wide `T → shim` table
  populated from `d2r_pe_thunk_at()` after load; `d2r_pe_thunk_lookup()`
  answers per-image lookups.
* **Version note**: this map documents the **1.14b** `PC/Game.exe` in
  `priv/game/`. The 1.14d target (ADR:Architecture §3) has a different
  SizeOfImage/entry; re-run `pe_image_test` against that file when supplied —
  nothing in the map above is version-specific except the image span.

## 6. Verify

```sh
make runtime                       # runs build/address_space_test + build/pe_image_test
cc -std=c11 -O0 -g -Wall -Wextra -fsanitize=address,undefined -Iruntime/include \
  -o /tmp/pe_image_test runtime/src/pe_image_test.c runtime/src/pe_image.c \
  runtime/src/address_space.c && /tmp/pe_image_test
python3 tools/recomp/pe.py inspect priv/game/1.14b/PC/Game.exe   # cross-check
```

`pe_image_test` skips the Game.exe section gracefully when `priv/` is absent
(CI carries no game files) — fib.exe is generated with
`python3 tools/recomp/make_fib_pe.py` when missing.
