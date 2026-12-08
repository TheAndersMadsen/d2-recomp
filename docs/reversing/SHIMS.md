# SHIMS.md — Win32 shim surface for recompiled Diablo II

Status: **focused Linux tests pass** (wave 3, 2026-10-07). Guest import
binding and Apple SDK validation are separate checks.
Contract: `runtime/include/d2r/winshim.h`. Implementation:
`runtime/src/winshim.c`. Tests: `runtime/src/winshim_test.c`
(auto-built by `make runtime` as `build/winshim_test`; passes clean under
`-fsanitize=address,undefined`). Coverage tool:
`tools/recomp/shim_coverage.py`.

## 1. Memory model / marshaling

Recompiled code sees guest pointers as 32-bit linear addresses in the
`d2r_memory` arena. Guest reads/writes normally use `d2r_load*`/
`d2r_store*`/`d2r_copy`/`d2r_mem_write_proto_seed` with marker PC
`0xFFFFFFFC` so trap logs identify shim faults. Arena-resident TEBs,
event primitives, and VM rollback byte backups use checked
`d2r_mem_host_ptr` spans; guest addresses are never cast directly to
host pointers.

Marshaling rules per API class:

| Class | Examples | Rule |
|---|---|---|
| Arena heap ops | Heap*, Global* | take `d2r_memory*` first (the lifter's import thunk inserts the current address space); handles are linear addresses |
| C-string INPUTS (LPCSTR) | CreateFileA name, registry paths, INI sections | host `const char *` — the thunk copies guest bytes out |
| Caller OUTPUT buffers (LPSTR/LPVOID) | GetModuleFileNameA, GetStartupInfoA, MB2WC dest, INI results | `uint32_t` guest address, written through the guarded store |
| APIs RETURNING a pointer the guest reads directly | GetCommandLineA, GetEnvironmentStringsA | the shim allocates a block in the arena (process heap) and returns its linear address |

## 2. Thread safety

One **recursive** shim lock (`pthread_once`-initialized, recursive
mutex) guards all process-global state: heap metadata, the process-heap
cache, the VM region/piece registry (§5), the thread table (§6), the
file handle table, the search-handle table (§7), the registry tree, the
TLS allocation bitmap, and the environment. Internal `*_impl` helpers
assume the lock is held; public entry points lock/unlock once.
Recursion is required and supported: the registry `load()` persistence
hook legally calls back into `d2r_registry_import`.

Critical sections and events carry their own pthread primitives and do
**not** take the shim lock, so a wait never blocks unrelated shims.
Event and thread condvars prefer `CLOCK_MONOTONIC`. Darwin lacks
`pthread_condattr_setclock`, so its condvars use the default
`CLOCK_REALTIME`; rejected clock selection on other hosts also falls
back to realtime. Each condvar records the selected clock and computes
its matching absolute deadline once per wait. Spurious wakeups do not
restart the timeout; realtime waits can be affected by wall-clock jumps.
Lock order is always shim lock → per-thread mutex;
`pthread_join` of an exiting worker never runs under the shim lock
(the finishing trampoline needs it to release its stack/TEB).

## 3. Heaps (inside the arena)

`HeapCreate` pins `[base, base+reserve)` of the arena; the handle is the
base. Metadata is 32 bytes at the base; blocks are contiguous with a
16-byte header (`BLK1` magic, size, free-list next, flags), 16-byte
alignment, first-fit through a singly-linked free list, adjacent-free
coalescing on free (full list rebuild, O(n), fine for D2's allocation
profile).

**Placement (LOADER.md §2, wave 3):** the process heap lives at
`0x00C00000` (the old default `0x00800000` sat inside the loaded
Game.exe image — bug fixed and regression-tested) and is **growable**:
the initial span is 4 MiB. An allocation that does not fit extends it
in 64 KiB steps into
the extra-heap band `[0x01000000, 0x10000000)`, exactly like Win32's
default heap. `HeapCreate(base=0, …)` carves a 64 KiB-aligned sub-range
from that band (first fit, tracked in the shim VM registry, §VM); a
repeat `HeapCreate` never collides with the grown process heap. An
explicit base pins the span verbatim and must not overlap a tracked
region (collision → 0).

Every heap span is committed with `d2r_mem_map` **before** the heap
magic is written (unmapped writes trap on the production arena).
`HeapDestroy` unmaps the span (when the shim mapped it), releases the
registry entry, and forgets the process-heap cache. Stale handles are
checked with `d2r_mem_is_mapped` **before** any guarded read, so
destroy-then-use fails cleanly instead of trapping. On the legacy
`d2r_mem_create` backend (span pre-committed) the heap is used as-is
and destroy only zeroes metadata — behavior unchanged for old tests.

Bug found by the test suite (previous agent's code, never executed): the
free-list **split path linked the remainder behind the just-allocated
block while the head still pointed at that block**, so every subsequent
allocation walked onto a live block and returned "corrupted list"
failures forever. The old test never caught it because it only refilled
exact-size blocks (no split). Fixed: `prev`/head relink to the
remainder. Behavior notes: `HeapAlloc(…, 0)` returns a 16-byte payload
and `HeapSize` reports 16 (Win32 reports 0 — documented deviation);
double free / bogus free return 0; `HEAP_ZERO_MEMORY` zeroes the whole
rounded payload. Global* are GMEM_FIXED (handle == address) on the
process heap.

## 4. Critical sections & events

`CRITICAL_SECTION` is a static-storage struct embedding a recursive
`pthread_mutex_t` (Win32 CSs are recursive on the owner); the struct
keeps `depth`/`owner` diagnostics. Un-magic'd CSs auto-initialize on
enter (Win32 does not, but it turns latent guest bugs into working
executions during bring-up). `InitializeCriticalSectionAndSpinCount`
accepts and ignores the spin count (we never spin).

Events are condvar-backed, manual-reset (`SetEvent` broadcasts, state
stays) and auto-reset (`pthread_cond_signal` wakes exactly one waiter
which consumes the state under the lock). Verified with 2-thread tests:
auto-reset wakes exactly one of two parked waiters; manual-reset wakes
both. Named events return NULL (D2 only creates anonymous ones).

## 5. Virtual memory (VirtualAlloc / VirtualFree / VirtualProtect / VirtualQuery)

Mapped straight onto the arena primitives. A process-global **VM
registry** (per-arena region table + committed "piece" sub-ranges) is
the allocation authority for everything the shims place outside the PE
image: heaps (§3), `VirtualAlloc` regions, and thread stacks (§6) — so
those ranges can never collide, and `VirtualQuery` answers
`MEMORY_BASIC_INFORMATION` (28-byte x86 layout) from the table without
needing a shadow per-page query.

* `VirtualAlloc(NULL, n, RESERVE|COMMIT, prot)` picks a 64 KiB-aligned
  span top-down from `0x7F000000` (LOADER.md §2 free-arena rule).
  Explicit addresses round down to the 64 KiB allocation boundary;
  committing inside an existing reservation is 4 KiB-granular, keeps
  already-committed page contents (protection via `d2r_mem_protect`,
  never unmap+remap, which would zero), and zeroes virgin pages.
* `VirtualFree`: `MEM_DECOMMIT` unmaps pages (page granularity);
  `MEM_RELEASE` requires the allocation base and size 0, like Win32.
* `VirtualProtect` requires every page committed (Win32 rule), writes
  the old `PAGE_*` to guest memory, and re-protects via
  `d2r_mem_protect`.
* `PAGE_NOACCESS`/`PAGE_EXECUTE`-only commits are rejected (arena pages
  are always readable — `d2r_mem_map` contract); WRITECOPY maps as
  normal RW (documented deviation).
* `VirtualQuery` answers: tracked regions exactly (commit/reserve/
  protect/type per piece); foreign mapped ranges (image, thunk pages)
  as committed `PAGE_READWRITE`/`MEM_PRIVATE` with 64 KiB-aligned
  bases; free space as `MEM_FREE` runs bounded by the next tracked
  region or the `0xFFF00000` thunk region.

Committed pieces retain their allocation base, so adjacent allocations
with equal protections never merge into one query or release identity.
Table growth and split capacity are checked before mapping changes;
metadata OOM returns failure. Rounded requests that overflow fail rather
than becoming zero-sized allocations.

Multi-run commit/decommit snapshots the original runs before calling the
backend. A single failed map/protect/unmap rolls earlier runs back;
multi-run decommit also saves the committed bytes so rollback preserves
contents. Snapshot, byte-backup, and table-allocation failures occur
before backend changes. If the backend fails again during rollback,
the registry records the remaining partial effects; full rollback under
persistent backend/OOM failures is not guaranteed. Decommitting multiple
committed runs temporarily needs a backup of their bytes.

Regression-tested: reserve→commit→protect(read-only trap)→decommit
(trap)→release (`d2r_mem_is_free` again), overlap rejection, adjacent
allocation release in both orders, repeated splits beyond 256 piece
entries, and a synthetic image beside a growing 64 MiB process heap.
These tests do not prove that lifted game imports bind to these APIs.

## 6. Threads: one pthread per guest thread

`CreateThread` starts one native `pthread` per guest thread. Handles
are `0x54480000 | slot` (tag "TH"); `GetCurrentThread()` pseudo-handles
work for suspend/resume/priority/exit-code paths.

* **Guest stack**: a 64 KiB-rounded region (`dwStackSize`, default
  1 MiB, floor 64 KiB) committed top-down from `0x7F000000` through the
  VM registry; released (unmapped) when the thread exits. TEB records
  `stack_base`/`stack_limit` (FS:[4]/FS:[8]).
* **TEB** (teb.h mode 2): one arena page per thread at `0x7FFD4000`
  descending (LOADER.md §2 system region), installed with
  `d2r_teb_install` on entry: `self` = linear address (FS:[0x18]),
  SEH head `0xFFFFFFFF` (FS:[0]), TLS slots zeroed, LastError 0. TEB
  pages are unmapped and slots recycled at exit.
* **Entry contract**: the pthread trampoline calls
  `d2r_thread_entry_hook(start_address, parameter)` — PROVIDED BY THE
  DISPATCHER (runtime/src/dispatch.c; tests link a native fake). The
  hook runs lifted guest code at `start_address` on the calling thread
  with a fresh CPU context; its stack is the current thread's guest
  stack (read TEB FS:[4]/[8]; Win32 ThreadProc convention: `[ESP]` =
  sentinel return address, `[ESP+4]` = parameter; a `ret` to the
  sentinel returns to the hook). The hook's return value (guest EAX) is
  the thread exit code, exactly like a ThreadProc returning. Guest code
  calling `ExitThread` terminates natively from inside the shim
  instead — both paths tested.
* **Exit/exit codes**: `ExitThread(code)` and returning from the hook
  unbind the current TEB, release stack + TEB, then mark the handle
  exited + signaled (condvar broadcast). Cleanup retries one failed
  unmap and retains allocation authority on persistent failure. The
  control block is refcounted across table, trampoline, and waiters.
  `GetExitCodeThread` answers `STILL_ACTIVE` (0x103) until then.
* **Suspend/resume**: `CREATE_SUSPENDED` is exact (the trampoline gates
  on a condvar; counts nest: suspend twice → resume twice). Suspending
  an already-running thread is **cooperative** — the count is recorded
  but a running guest thread is only stopped at its next gate; real
  async suspension needs signals (deliberate M1 cut, revisit with the
  platform shell).
* **Waits**: `d2r_WaitForObject(mem, handle, ms)` is the generic
  dispatcher entry point for the imported `WaitForSingleObject`: thread
  handles wait for exit (matching condvar-clock deadline, same scheme as
  events), arena-resident events (magic-checked) delegate to
  `d2r_WaitForSingleObject`, anything else is `WAIT_FAILED`. Self-wait
  returns `WAIT_TIMEOUT` immediately (Win32 would deadlock; documented
  deviation).
* **CloseHandle** on a thread handle reaps exited threads (join) and
  detaches running ones (they keep running, like Win32); a suspended
  thread is cancelled and joined before its first instruction. Waiters
  keep their own control-block reference when a handle is closed.
  `SetThreadPriority`
  is recorded, never enforced. `GetCurrentThreadId` returns stable
  per-shim-thread ids (counter), distinct from the pthread_self
  fallback used by non-shim threads.

The host must keep each guest arena alive until its workers have finished.
Close completed handles before destroying it. `d2r_registry_reset` joins
tracked workers before clearing global VM metadata and belongs to host
teardown after guest work is done. Running threads whose handles were
already closed are detached and must finish before that teardown; reset
cannot join them. This pthread implementation is tested on POSIX Linux;
flat arenas do not supply arena-resident worker TEBs.

## 7. File enumeration: FindFirstFileA / FindNextFileA / FindClose

Patterns support `*` and `?` with ASCII case-insensitive compares; the
directory part resolves through the sandboxed/case-insensitive file
layer (§8), so `DATA\*.txt` enumerates `data/` on a case-sensitive
host. The 320-byte x86 `WIN32_FIND_DATAA` (attributes, three FILETIMEs,
size, `cFileName[260]`, empty `cAlternateFileName`) is written to guest
memory through the guarded store. Bare paths without wildcards report
the file itself with its on-disk casing (Win32 behavior); `*` returns
`.` and `..`; misses → `ERROR_FILE_NOT_FOUND`, bad directories →
`ERROR_PATH_NOT_FOUND`, exhaustion → `ERROR_NO_MORE_FILES`. Search
handles sit just above the file-handle range and close through the same
`CloseHandle`.

## 8. Files: sandboxed, case-insensitive

The platform shell calls `d2r_file_set_root(host_dir)`; every guest path
is then mapped under that directory:

1. normalize: `\` → `/`, drop drive prefixes (`C:`), reject UNC and any
   `..` component (sandbox escape), fold `//`, drop `.`;
2. resolve component-by-component: exact `stat` first, else a
   `readdir` scan with `strcasecmp` — so `DATA\GLOBAL\X` finds
   `data/global/x` on a case-sensitive host FS;
3. missing tail components keep the requested casing (they are about to
   be created); but intermediate directories must already exist, like
   Win32 (`CreateFileA` returns `ERROR_PATH_NOT_FOUND`, it does not
   mkdir -p).

Dispositions follow Win32: `CREATE_NEW` → `ERROR_FILE_EXISTS` when
present; `OPEN_EXISTING` → `ERROR_FILE_NOT_FOUND`; `OPEN_ALWAYS`
creates only with write access; `TRUNCATE_EXISTING` requires existence.
Reads report EOF as success with 0 bytes. `ReadFile`/`WriteFile`/
`CloseHandle` etc. all set `LastError`. Without a root, paths pass
through relative to the host CWD (dev/test mode only — no case
folding).

`GetPrivateProfileInt/StringA`, `WritePrivateProfileStringA` and
`GetProfileInt/StringA` (win.ini) are real INI files under the sandbox:
case-insensitive sections/keys, quotes stripped, `;`/`#` comment lines,
replace-in-place without duplication, key/section deletion via NULL
value/key.

## 9. Registry

In-memory tree (handles `0x40000000|idx` under the real root constants),
case-insensitive keys and value names, `RegQueryValueExA` with
MORE_DATA size semantics, persistence hooks (`save` after every
mutation, `load` replays via `d2r_registry_import` which bypasses
re-saving). Apple backend: NSUserDefaults; Linux: INI file — wired by
the platform shell, not the shim.

## 10. CRT-startup / process surface

`GetCommandLineA` (arena-resident string; shell registers it with
`d2r_shim_set_command_line`), `GetStartupInfoA` (68-byte STARTUPINFOA,
cb=68, all zero), `GetModuleHandleA` (NULL/"Game.exe" → pseudo handle
`0x00400000`), `GetModuleFileNameA` (registered path, always
NUL-terminated on truncation — deviation from Win32 which returns nSize
and leaves the buffer unterminated), `GetVersionExA` (5.1.2600 NT, SP3
string; rejects cb < 148), `GetSystemInfo` (1 CPU, 4096-byte pages,
64 KiB granularity, i586 — deterministic; revisit when the shell brings
real worker threads), `GetVersion` (0x0A280105), environment
(empty start, `d2r_shim_setenv` seeding, case-insensitive names,
arena-resident block + Free), `Interlocked*` (atomic under the shim
lock; contract is that guests only touch the target via Interlocked*),
`IsBad*Ptr` (in-arena range checks — no per-page permission model at
M1), `TlsAlloc/Free/Get/SetValue` (64 TEB slots per `teb.h`),
`SetUnhandledExceptionFilter`/`UnhandledExceptionFilter` (logged,
continue-search), `RtlUnwind` (no-op), `IsDebuggerPresent` (0),
`GetStdHandle`/`SetStdHandle` (pseudo handles), console functions
(stderr echoes / fixed CPs), `FatalAppExitA` (log + abort).

NLS: `GetACP` 1252, `GetOEMCP` 437, `GetCPInfo` single-byte, code pages
0/1/1252/28591/437 accepted. `MultiByteToWideChar`/`WideCharToMultiByte`
map bytes↔UCS-2 with Latin-1 identity plus the printable CP1252
0x80–0x9F glyphs (`€‚ƒ„…†‡ˆ‰Š‹ŒŽ''""•–—˜™š›œžŸ`); unmappable wide
chars become the default char (`?`) with `*used_default` set.
`LCMapStringA` does ASCII upper/lower only (sort keys unsupported).
`GetStringTypeA` fills real CT_CTYPE1 words. `CompareStringA` supports
`NORM_IGNORECASE`.

System queries are deterministic fakes: `GetDriveTypeA` → DRIVE_FIXED,
`GetDiskFreeSpaceA` → ~2 GiB free, `GetComputerNameA` → "D2RECOMP",
`GetWindowsDirectoryA` → `C:\Windows`, `GetTempPathA` → `C:\Temp\`,
`GetTempFileNameA` (creates the file inside the sandbox),
`GetSystemTime`/`GetLocalTime` write real 16-WORD SYSTEMTIMEs.
`GetSystemTimeAsFileTime` is real time.

## 11. Time

`GetTickCount`/`timeGetTime` — one monotonic ms clock (wraps at 2^32,
relative deltas match Windows). `QueryPerformanceCounter/Frequency` —
ns ticks (frequency 10^9). `Sleep` — nanosleep with EINTR resume.

## 12. Deliberate deviations

* 0-byte heap allocations report `HeapSize` = 16 (Win32: 0).
* `GlobalUnlock` always returns nonzero (GMEM_FIXED simplification).
* Module filename truncation NUL-terminates (Win32 does not).
* Event/CS structs are statically embedded — `CloseHandle` on a file
  handle only; static events use `d2r_CloseEvent`.
* Named events, named mutexes/semaphores: unsupported (D2 does not use
  them; add at need).
* Registry `RegQueryValueExA` requires the full value length (no
  truncating reads with MORE_DATA).
* console/locale functions answer with fixed values; nothing enumerates
  real consoles or locales.
* Thread suspension of an already-running guest thread is cooperative
  (count-only, §6); self-wait returns TIMEOUT instead of deadlocking.
* VirtualAlloc commits with PAGE_NOACCESS/PAGE_EXECUTE-only are
  rejected and WRITECOPY maps as RW (arena pages are always readable,
  §5); VirtualQuery reports foreign mappings as committed RW/PRIVATE.

## 13. Coverage (1.14b Game.exe, `tools/recomp/shim_coverage.py`)

Header-name inventory for static imports: 334 functions across 15 DLLs,
**119 declared matches (35.6%)**. `shim_coverage.py` compares import names
with header declarations; this is not a count of bound imports, working
guest ABI adapters, or exercised game paths. The table uses that tool's
historical "shimmed" label only for declared matches:

| DLL | shimmed | notes |
|---|---|---|
| KERNEL32.dll | 113/168 | all CRT-startup + core Storm/Fog init surface + VirtualAlloc family + thread family + Find* |
| ADVAPI32.dll | 5/19 | RegOpen/Create/Query/Set/Close; service APIs are Battle.net-era, stubbed later |
| WINMM.dll | 1/1 | timeGetTime |
| USER32.dll | 0/62 | native window layer (platform shell), not shims |
| GDI32.dll | 0/23 | native video layer |
| IMM32.dll | 0/11 | IME — ignore |
| WS2_32.dll | 0/24 | TCP/IP transport (D2Net rework) |
| DSOUND/DDRAW | 0/4 | native audio/video backends |
| binkw32/smackw32/ijl11 | 0/18 | replaced by FFmpeg/libjpeg-turbo |
| SHELL32/ole32/VERSION | 0/4 | small; add per-need |

**Dynamic imports** (LoadLibrary/GetProcAddress candidates — DLL name
strings in the image that are not in the import table):
`d2game.dll`, `dbghelp.dll`, `glide3x.dll`, `imagehlp.dll`,
`keyhook.dll`, `mscoree.dll`, `psapi.dll`, `tlhelp32.dll`. Reading:
crash-dump + tool-help diagnostics (dbghelp/imagehlp/psapi/tlhelp32),
optional Glide renderer (glide3x), a global-hotkey hook (keyhook), a
.NET presence check (mscoree), and a leftover `d2game.dll` reference —
none needed for M1; note them in the ABI manifests so the lifter can
route the GetProcAddress pairs to no-ops.

`lstrlenA/lstrcpyA/lstrcatA` are deliberately NOT shimmed: the lifter
binds those import names straight to libc `strlen/strcpy/strcat`.

## 14. Not yet shimmed (deliberate, with plan)

* **CreateFileMapping/MapViewOfFile**: file views over the arena; the
  VM registry (§5) is the natural base once the recompiled code first
  memory-maps an MPQ member.
* **GetThreadContext/SetThreadContext/TlsExpansion***: context get/set
  needs the dispatcher's CPU-context layout; TlsExpansion slots when a
  guest actually allocates them (D2 does not).
* **GetTimeZoneInformation/FileTime conversions/GetDateFormatA/
  GetTimeFormatA/GetLocaleInfoA/EnumSystemLocalesA**: localization long
  tail; D2 runs fine on the fixed answers until fonts/locale UI matter.
* **Sockets (WS2_32), DSound/DDraw, USER32/GDI32**: native backend
  milestones (ADR-001), not shims.
* **SetCurrentDirectoryA/GetCurrentDirectoryA**: trivial once needed.
* **service APIs (OpenSCManagerA et al.)**: Battle.net paths; stub.

## 15. Focused verification

Normal and fallback-clock tests build with C11, `-Wall -Wextra -Werror`:

```sh
cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o build/winshim_strict_test runtime/src/winshim_test.c runtime/src/winshim.c runtime/src/address_space.c -pthread
./build/winshim_strict_test
cc -std=c11 -O0 -g -Wall -Wextra -Werror -DD2R_SHIM_REALTIME_CONDVARS -Iruntime/include -o build/winshim_realtime_test runtime/src/winshim_test.c runtime/src/winshim.c runtime/src/address_space.c -pthread
./build/winshim_realtime_test
```

Both print `runtime winshim: PASS`. The GNU linker fault mode injects one
failure at a time into VM table growth, snapshots/backups, host mappings,
thread allocation/setup/launch, and cleanup. It also checks a waiter
overlapping handle close and realtime fallback when clock selection
fails. The same executable runs the normal suite afterward:

```sh
cc -std=c11 -O1 -g -Wall -Wextra -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -DD2R_SHIM_FAULT_TESTS -Iruntime/include -o build/winshim_fault_sanitize_test runtime/src/winshim_test.c runtime/src/winshim.c runtime/src/address_space.c -pthread -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=d2r_mem_map,--wrap=d2r_mem_protect,--wrap=d2r_mem_unmap,--wrap=pthread_create,--wrap=pthread_mutex_init,--wrap=pthread_cond_init,--wrap=pthread_condattr_setclock,--wrap=pthread_cond_timedwait
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./build/winshim_fault_sanitize_test
```

Verified output is `runtime winshim fault injection: PASS (22 injected
failures)` and `runtime winshim: PASS`. The `UnhandledExceptionFilter` diagnostic comes
from its deliberate normal test.

No Apple SDK is available on this Linux host. The synthetic compilation
below enables the Apple preprocessor branch while adapting Darwin's
`stat` field spelling to Linux headers. Its undefined symbols contain
no `pthread_condattr_setclock`; this checks source branching only, not
Apple ABI, linking, or device behavior:

```sh
cc -std=c11 -Wall -Wextra -Werror -D__APPLE__ -Dst_mtimespec=st_mtim -Iruntime/include -c runtime/src/winshim.c -o build/winshim_apple_branch.o
nm -u build/winshim_apple_branch.o
```
