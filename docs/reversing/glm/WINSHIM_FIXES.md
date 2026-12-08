# WINSHIM_FIXES — layout contract fixes in `runtime/src/winshim.c`

GLM wave 1, task `winshim_layout_fixes`. Owned paths:
`runtime/src/winshim.c`, `tests/glm_wave1/winshim_layout_test.c`, this doc.
Build artifacts live under `build/glm-wave1/winshim_layout/` (gitignored).

**Revision (Opus wave 5, 2026-10-07)** after the independent `winshim_layout`
review, which accepted fixes 1, 2, the page rounding of fix 3 and the
flat-backend fix, but blocked the AllocationBase claim of fix 3 (finding F1):
the downward walk merged adjacent one-page system allocations. Changes:
AllocationBase/RegionSize now stop at the known one-page system mappings
(§3 below); the claim is narrowed to what the shim can know; the remaining
approximations are listed explicitly and pinned in the test as
`KNOWN_DEVIATION`; the test exits 77 (not 0) without a 4 GiB arena; the
root assertion in `runtime/src/winshim_test.c` is corrected (3 → 4 plus
last error 122); stale `winshim.h` comments and its duplicated declaration
block are fixed; the process lane forwards its SYSTEMTIME clocks to the
fixed raw bodies. Artifacts: `build/opus-wave5/winshim_layout_fixes/`.

Three independently measured defects were fixed (measurements: the wave-4
adapter-acceptance audit, `docs/reversing/ADAPTER_ACCEPTANCE.md` "Live
findings" 2–4, and the boot probe's main-stack queries), plus one adjacent
region-fact inversion found while fixing the third. All Win32 behavior below
was verified against primary Microsoft documentation (facts only; no
third-party or disassembled material).

## 1. SYSTEMTIME overrun — `write_systemtime`

**Defect.** `GetSystemTime`/`GetLocalTime` emitted **16 WORDs (32 bytes)**
into the **16-byte** SYSTEMTIME, scribbling 16 zero bytes past every guest
`SYSTEMTIME`. The lifted CRT reads clock values on the startup path, so any
adjacent local was being zeroed.

**Documented layout** (minwinbase.h, `SYSTEMTIME`): eight `WORD` members —
`wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds` —
16 bytes, identical on every architecture (x86 included). Documented member
ranges: wYear 1601–30827, wMonth 1–12, wDayOfWeek 0–6, wDay 1–31,
wHour 0–23, wMinute 0–59, wSecond 0–59, wMilliseconds 0–999.

**Fix.** Write exactly the 8 WORDs (`st[8]`, loop bound 8). No other
behavior changed.

**Test evidence.** Canary bytes after the struct survive; with the struct
placed in the last 16 bytes of a mapped page the old code fired **8 guard
traps per call, 16 across the two edge calls** (one per extra WORD), and the fixed code fires none
(`tests/glm_wave1/winshim_layout_test.c`, mutation `m1_systemtime`).

## 2. `GetModuleFileNameA` truncation return

**Defect.** On truncation the shim returned the copied character count
(`nSize-1`). CRT code that sizes buffers from the return value (the classic
`GetModuleFileNameA` + retry idiom) would loop or under-allocate.

**Documented contract** (libloaderapi, `GetModuleFileNameA`):

- success: return value = string length copied, **not** including the NUL;
- buffer too small: the string is truncated to *nSize* characters
  **including the terminating null character**, the function **returns
  nSize**, and the last error is set to **ERROR_INSUFFICIENT_BUFFER** (122);
- Windows XP note: return value is still nSize, the truncated string is not
  guaranteed NUL-terminated, and the last error stays ERROR_SUCCESS — so
  callers must key off the return value, never the error;
- `nSize == 0`: return 0.

**Fix.** Truncated calls copy `nSize-1` chars + NUL (the modern documented
termination), set last error `D2R_ERROR_INSUFFICIENT_BUFFER`, and return
`nSize`. Success and `nSize==0` paths unchanged.

**Test evidence.** `size=8` over an 18-char path returns 8 with 7 chars +
NUL and error 122; exact fit (19) still returns 18 with error untouched;
mutation `m2_filename` (restored old return) fails 4 checks.

## 3. `VirtualQuery` foreign/main-stack `BaseAddress` rounding

**Defect.** For memory the shim does not manage (the PE image, the main
thread stack at `[0x00200000, 0x00300000)` per LOADER.md §2, IAT thunk
pages), `BaseAddress` was rounded down to **64 KiB** (allocation
granularity). A query at `0x002FF123` answered `0x2F0000`; the documented
answer is the page `0x2FF000`.

**Documented semantics** (memoryapi `VirtualQuery` + winnt
`MEMORY_BASIC_INFORMATION`):

- `lpAddress` "is rounded down to the next **page** boundary" — 4 KiB on
  x86 (the shim's own `GetSystemInfo` answers `dwPageSize = 4096`);
- `BaseAddress` = base of the region of pages (the page containing the
  query address);
- `RegionSize` = size of the region beginning at `BaseAddress` in which all
  pages have identical attributes (state, protection, allocation);
- `AllocationBase` = base of the allocation containing that page;
- x86 MBI layout (`MEMORY_BASIC_INFORMATION32`) is 28 bytes:
  BaseAddress, AllocationBase, AllocationProtect, RegionSize, State,
  Protect, Type — matches `D2R_MBI_SIZE`.

**Fix** (`virtual_query_impl`, foreign branch):

- `BaseAddress = address & ~0xFFF` — the 4 KiB page;
- `RegionSize` is now accumulated **page by page** from `BaseAddress` while
  the next page has the same free/committed state (previously 64 KiB
  chunks from a 64 KiB-rounded base, so mid-page queries reported regions
  that did not start at `BaseAddress`);
- `AllocationBase` (arena backend, committed case) is **inferred**, because
  foreign mappings carry no allocation record: it is the start of the
  contiguous mapped run below the page, stopping at the first unmapped page,
  a shim-managed region, or a **known one-page system allocation**. The
  runtime maps these as separate one-page `d2r_mem_map` calls, several of
  them adjacent:

  | Page(s) | Mapped by |
  |---|---|
  | `0x7FFDE000` main TEB | `dispatch.c` `d2r_thread_setup_main` (`D2R_MAIN_TEB`) |
  | `0x7FFDF000` PEB | same call sequence (`D2R_PEB`) |
  | `0x7FFE1000` CPUID results | `cpu.c` `d2r_cpuid` (`D2R_CPUID_PAGE`) |
  | `0x7FFD4000` down to `0x7FDD5000` | worker TEB slots, winshim `teb_slot_take` (512 slots) |

  Each of those pages answers itself as AllocationBase and RegionSize
  `0x1000`; the `RegionSize` run of any neighbouring mapping stops at them.
  The values are mirrored in `winshim.c` (`D2R_SYS_*`; `cpu.h` cannot be
  included there because it needs `unsigned __int128`) and were checked
  against the production mapping paths (Verification below). With that, the
  main stack answers `0x00200000` and a PE image answers its image base, as
  long as nothing else is mapped directly below them;
- free runs still answer `AllocationBase = 0`, `AllocationProtect = 0`,
  `State = MEM_FREE`, `Protect = PAGE_NOACCESS`, `Type = 0`;
- the run limit logic is unchanged (memory size, `D2R_QUERY_LIMIT`, next
  shim VM region start) — reserved shim regions still bound free-space
  runs; committed runs additionally stop at the one-page system pages.

**Adjacent fix in the same branch (flat fallback backend).** The
`d2r_mem_create_flat` path had its state predicate inverted: in-bounds
pages of the calloc backend (all committed) were reported `MEM_FREE`, and
only out-of-bounds space was reported committed. Now in-bounds flat pages
answer `MEM_COMMIT` and only pages past `mem_size` answer free. The flat
`AllocationBase` stays the legacy 64 KiB-granularity estimate (the backend
carries no allocation metadata). No other test in the tree exercises this
path (`d2r_mem_create_flat` is used only by `pe_image_test` and the
address-space self-test, neither calls `VirtualQuery`).

**Remaining approximations** (not the Win32 contract; each is pinned in
`tests/glm_wave1/winshim_layout_test.c` with `KNOWN_DEVIATION`, counted
separately, so fixing one is progress rather than a regression):

1. *Arbitrary adjacent foreign mappings merge.* Two ordinary foreign
   mappings made by separate `d2r_mem_map` calls with nothing between them
   are indistinguishable without an allocation record; the shim reports one
   AllocationBase and one RegionSize across both. Only the system pages in
   the table above are split. Candidates in the current runtime: the
   `user32shim.c` scratch band (page-by-page maps of one logical band) and
   the IAT thunk pages above `D2R_QUERY_LIMIT` (never queried as runs).
2. *Foreign protection and type are not reported.* `Protect` and
   `AllocationProtect` are always `PAGE_READWRITE`, `Type` always
   `MEM_PRIVATE`, and RegionSize does not stop at protection changes — the
   arena has no per-page protection query. A PE image's `.text` therefore
   answers RW/PRIVATE, not EXECUTE_READ/IMAGE.
3. *Decommitted foreign ranges.* A foreign range decommitted in the middle
   has no reservation metadata (decommitted == unmapped == free), so its
   AllocationBase is the start of the contiguous *committed* run, not the
   original reservation base.
4. *Shim-managed BaseAddress.* The managed branch reports the committed
   piece start as BaseAddress (and the whole piece as RegionSize) instead
   of the queried page — inconsistent with the foreign branch. Also pinned
   in `runtime/src/winshim_test.c` with a comment.
5. *Flat backend.* AllocationBase is a 64 KiB-granularity estimate; a final
   partial page of a non-page-multiple flat size answers FREE. Only tests
   use this backend.

The durable fix for 1–3 is an allocation record for foreign mappings
(`dispatch.c`, `pe_image.c`, `user32shim.c` registering with winshim) plus a
per-page protection query in `address_space` — outside this task's
ownership (Proposals).

**Test evidence.** Main TEB, PEB, CPUID page and worker TEB slots 0, 1, 2
and 511 each answer BaseAddress = AllocationBase = the page and RegionSize
`0x1000`, including with ordinary foreign pages mapped directly beside them;
the real `d2r_CreateThread` path is checked in `runtime/src/winshim_test.c`
(slots `0x7FFD4000`/`0x7FFD3000`). `0x2FF123 → BaseAddress 0x2FF000,
AllocationBase 0x200000, RegionSize 0x1000, State COMMIT, Protect RW, Type
PRIVATE`;
exact page start and last byte of a page agree; free space below the stack
returns an exact one-page free run; a reserved shim VM region at `0x310000`
bounds the free run to `[0x305000, 0x310000)`; shim-managed
reserve/commit/release queries are unchanged; flat backend returns
`0x12000 / 0x10000 / 0xEE000 / COMMIT`. Mutation `m3_vq64k` (restored
64 KiB rounding) fails 16 checks.

## Deferred: GetSystemInfo processor fields vs CPUID

`d2r_GetSystemInfo` answers `dwProcessorType 586`, `wProcessorLevel 5`,
`wProcessorRevision 0`, while `cpu.c` CPUID leaf 1 reports EAX `0x633`
(family 6, model 3, stepping 3). This is a known, documented inconsistency.
It is **not** changed here: no primary SYSTEM_INFO processor-field encoding
citation was available in this session (no network, no SDK headers), and
whether Game.exe reads offsets 32/34 is unknown. When fixed, the fix belongs
in `d2r_GetSystemInfo` only (the memory lane forwards the raw body and
`tests/glm_wave1/process_adapter_test.c` compares against it).

## Verification (run from the repo root)

Wave-5 revision, all with `-std=c11 -Wall -Wextra -Werror` (winshim and the
layout/raw suites also `-pedantic`), normal `-O0` and
`-O1 -fsanitize=address,undefined -fno-sanitize-recover=all` with
`ASAN_OPTIONS=detect_leaks=1`, no suppressions:

```
E=build/opus-wave5/winshim_layout_fixes
cc -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime/include -O0 -g \
   -o $E/bin/layout_norm tests/glm_wave1/winshim_layout_test.c \
   runtime/src/winshim.c runtime/src/address_space.c -pthread -lm
$E/bin/layout_norm
  → winshim_layout_test: 196 checks (7 pinned known deviations), 0 failures, 0 traps
(sanitizer build: identical line, exit 0)
(ulimit -v 2000000; $E/bin/layout_norm)
  → winshim_layout_test: SKIP (exit 77, not a pass): no 4 GiB arena on this host
make runtime  → runtime winshim: PASS (and every other runtime suite)
```

Negative controls: `foreign_single_page` forced to 0 (the old merge
heuristic) fails 13 layout checks, 2 real-CreateThread checks in
`winshim_test.c`, and 4 of 6 queries in a private fixture that maps through
the production `d2r_thread_setup_main`, `d2r_cpuid` and `d2r_CreateThread`
paths (main TEB RegionSize `0x2000`, PEB AllocationBase `0x7FFDE000`, worker
TEB slot 0 AllocationBase `0x7FFD3000`). The same fixture with the fixed shim
answers all six (main TEB, PEB, CPUID page, worker slots 0/1, main stack ESP
page) correctly against the header constants `D2R_MAIN_TEB`, `D2R_PEB`,
`D2R_CPUID_PAGE`, `D2R_MAIN_STACK_*`.

Wave-1 original verification (126-check version of the suite):

```
cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
   -o build/glm-wave1/winshim_layout/winshim_layout_test \
   tests/glm_wave1/winshim_layout_test.c runtime/src/winshim.c \
   runtime/src/address_space.c -pthread -lm
./build/glm-wave1/winshim_layout/winshim_layout_test
  → winshim_layout_test: 126 checks, 0 failures, 0 traps
```

Mutation checks (copies of the pre-fix bodies built from
`build/glm-wave1/winshim_layout/mut/`) each fail the suite:
`m1_systemtime` 4 check failures + 16 traps; `m2_filename` 4 failures;
`m3_vq64k` 16 failures.

`python3 tools/repo_guard.py tree` → clean.

## Proposals (files outside this task's ownership)

1. Give foreign mappings an allocation record: have `dispatch.c`
   (`d2r_thread_setup_main`), `pe_image.c` (image + thunks) and
   `user32shim.c` (scratch band) register their mappings with winshim, so
   AllocationBase comes from a record instead of inference and the
   `D2R_SYS_*` mirrors in `winshim.c` can go. Add a per-page protection
   query to `address_space` so foreign Protect/RegionSize can be real.
2. Optionally a tracked agreement check that the `D2R_SYS_*` mirrors equal
   `dispatch.h`/`cpu.h` constants in a test that already includes `cpu.h`
   (e.g. `tests/glm_wave1/thread_cleanup_test.c`, built by `make
   test-threads`).
3. Shim-managed VirtualQuery page rounding (approximation 4) as its own task,
   with its `winshim_test.c` and layout-test pins updated together.
