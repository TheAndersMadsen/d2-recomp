# KERNEL32 file adapters (guest ABI)

`runtime/src/kernel32_files_adapters.c` turns winshim's host-typed file API
(`d2r_CreateFileA(const char *…)`, `d2r_ReadFile(void *…)`, …) into the import
bodies the dispatcher calls with raw guest stack dwords (`d2r_shim_fn`).
`d2r_register_kernel32_files()` registers them with `d2r_register_shim`.
Call it during process setup, after `d2r_dispatch_init` and before any guest
thread runs (dispatch.h contract step 3).

## Registered imports

All imports are `KERNEL32.dll`, `__stdcall`, and the callee pops its arguments.
Each dword count equals `stack_bytes / 4` from
`metadata/win32-import-contracts.json`. Every entry has status `verified`,
and the cross-check below reports 0 mismatches.

| import | dwords | boot stage (metadata/boot/required_imports.txt) |
|---|---|---|
| CreateFileA | 7 | d2_main |
| ReadFile | 5 | fog_init |
| WriteFile | 5 | crt_entry |
| SetFilePointer | 4 | d2_main |
| GetFileSize | 2 | mpq_load |
| GetFileType | 1 | crt_entry |
| FlushFileBuffers | 1 | not listed for boot |
| CloseHandle | 1 | d2_main |
| FindFirstFileA | 2 | crt_static_init |
| FindNextFileA | 2 | fog_init |
| FindClose | 1 | crt_static_init |
| GetFileAttributesA | 1 | version_paths |
| GetCurrentDirectoryA | 2 | fog_init |
| SetCurrentDirectoryA | 1 | registry_install |

**GetModuleFileNameA is not registered here.** The misc lane owns that
import and implements the documented Windows truncation contract (returns
`nSize` with `ERROR_INSUFFICIENT_BUFFER` when the path does not fit; see
MISC.md and `tests/claude_wave4/misc_adapter_test.c`). This lane used to
register a second, thinner body, so whichever lane registered last silently
won; the duplicate is gone, and the files-lane test proves a
`GetModuleFileNameA` call now traps `no registered shim` when the misc lane
is absent instead of running a stale body.

A registered shim is not the same as proven ABI coverage. The binding only
succeeds when the contract catalogue agrees, and the test proves that for
these 14 imports. It covers a synthetic PE only. The real CRT→menu path has
not run.

**CloseHandle** is registered here and only here, and it closes in two
steps:

1. The raw guest handle is offered to `d2r_kernel32_sync_close_handle()`
   (`kernel32_sync_adapters.c`). It returns `1` after closing a sync-lane
   event handle (arena-resident, not a file handle), `-1` when the sync
   lane does not own the handle, and `0` is reserved for a failing close
   (treated as FALSE + `ERROR_INVALID_HANDLE`). It never touches LastError,
   so a successful close preserves the caller's LastError, as Win32 leaves
   it undefined.
2. Every other handle falls back to winshim's `d2r_CloseHandle`, which
   routes thread handles (`0x5448xxxx`), search handles and file handles.

Unknown handles fail with `ERROR_INVALID_HANDLE` on both paths — a double
close or a bogus value is never treated as success. Because of step 1 this
module has a strong link-time dependency on `kernel32_sync_adapters.c`:
combined builds link both lanes; a standalone consumer must supply the
symbol (this lane's test defines a not-owned stub returning `-1`, so only
the fallback path runs there; `tests/glm_wave1/files_adapter_test.c` links
both lanes and proves the event path).

## Marshaling rules

* **Input strings (LPCSTR).** The adapter copies the guest string into a
  bounded host buffer of `D2R_K32F_MAX_PATH` (260) bytes, including the NUL.
  It revalidates readability with `d2r_mem_host_ptr` at every page crossing.
  * A NULL pointer fails with `ERROR_INVALID_PARAMETER`.
  * An unreadable byte fails with `ERROR_NOACCESS` (998).
  * A string with no NUL within 260 bytes fails with
    `ERROR_FILENAME_EXCED_RANGE` (206).
  * None of these failures touch the file system, and none trap.
* **Paths.** Relative paths are joined to the guest current directory and
  canonicalized:
  * `/` becomes `\`.
  * Empty and `.` components are dropped.
  * `..` pops a component and stops at the drive root, as Win32 does.
  * The result is `X:\…` and must also fit in 260 bytes.

  winshim then maps that path under the sandbox root
  (`d2r_file_set_root`). The root is the guest drive root, and every drive
  letter maps to the same root. UNC paths (`\\…`) are rejected with
  `ERROR_INVALID_PARAMETER`. Because `..` is resolved before winshim sees
  the path, a guest cannot climb above the root.
* **Guest buffers.** Every range below is preflighted with
  `d2r_mem_can_access` (wide-address arithmetic and all touched pages)
  before any host I/O or enumeration; see
  [FILES_PREFLIGHT.md](FILES_PREFLIGHT.md).
  * WriteFile validates the whole source range (READ) with the same
    preflight and passes winshim that host pointer directly.
  * ReadFile validates the whole destination (WRITE) before any I/O, reads
    into a host bounce buffer, then copies to the guest through the guarded
    store, which stays in place after the preflight. A read-only page
    therefore fails with FALSE + `ERROR_NOACCESS` before any I/O instead of
    trapping in the guarded store; the tests check this.
  * An unmapped, unreadable, unwritable or wrapping range returns FALSE
    with `ERROR_NOACCESS`. The file pointer does not move.
* **DWORD outputs** (`lpNumberOfBytesRead/Written`, `lpFileSizeHigh`,
  `lpDistanceToMoveHigh`) are validated first, then written with
  `d2r_store32`. ReadFile and WriteFile zero the count before doing any
  work, as Win32 does.
* **SetFilePointer.**
  * If `lpDistanceToMoveHigh` is non-NULL, the distance is the signed 64-bit
    value `high:low`, with the low half unsigned. Otherwise
    `lDistanceToMove` is a signed 32-bit distance.
  * The adapter computes the absolute target itself. FILE_END combines both
    DWORDs supplied by the raw size query. FILE_CURRENT still depends on the
    raw API, which exposes only a low position DWORD.
    * Addition is checked before execution, including `INT64_MAX` distances;
      an unrepresentable positive sum fails with `ERROR_INVALID_PARAMETER`.
    * A negative target fails with `ERROR_NEGATIVE_SEEK` (131).
    * A target of 4 GiB or more fails with `ERROR_INVALID_PARAMETER`.
    * Any other target seeks with FILE_BEGIN and writes the high dword
      (0) back.
  * These validation failures leave the cursor and guest high word unchanged.
    Raw query/seek failures retain their error and do not publish a high word.
    The final raw call is checked for both its sentinel and LastError before
    a sentinel-valued success is reported.
  * This also avoids winshim's sign-extension of the low half.
  * A valid position of `0xFFFFFFFF` sets `NO_ERROR`, so callers that check
    GetLastError see success.
* **GetFileSize.** A successful `0xFFFFFFFF` low size clears LastError with
  or without a guest high pointer. A raw failure keeps its error and leaves
  the guest high output untouched. The adapter disambiguates the sentinel by
  clearing LastError before the raw call and checking it afterwards.
* **Handle checks.** ReadFile, WriteFile, SetFilePointer and GetFileSize
  check `d2r_GetFileType(h) == FILE_TYPE_DISK` before doing anything.
  Non-file handles fail with `ERROR_INVALID_HANDLE`. GetFileType returns 0
  with `ERROR_INVALID_HANDLE` for non-file handles.
* **Current directory.** The adapter keeps process-global state, protected
  by a mutex, with a default of `C:\`. `GetCurrentDirectoryA` follows the
  exact Win32 size protocol:
  * If the path fits, it returns the length without the NUL.
  * Otherwise it returns the required size including the NUL and leaves the
    buffer untouched.

  `SetCurrentDirectoryA` checks that the target exists through winshim:
  * A missing directory fails with `ERROR_FILE_NOT_FOUND`.
  * A path that is a file fails with `ERROR_DIRECTORY` (267).
  * On success it stores the canonical path with the guest's own casing.

  The shell can preset the directory with
  `d2r_kernel32_files_set_current_directory("C:\\…")`.

## Unsupported (reported explicitly)

* Non-NULL `lpOverlapped` on ReadFile/WriteFile routes recognized native socket
  handles to the [IOCP engine](IOCP.md), returning FALSE + `ERROR_IO_PENDING`
  after acceptance. The engine preflights submission readability first: a
  nonempty ReadFile destination needs WRITE and a nonempty WriteFile source
  needs READ permission across the whole guest range, checked before any
  allocation, pending status, event or socket I/O; zero-length requests still
  need no buffer. A rejected range returns FALSE + `ERROR_NOACCESS` (998) and
  counts in `d2r_kernel32_files_stats().bad_guest_pointer`, with the zeroed
  count and guest OVERLAPPED untouched. Unsupported handles (including disk
  files) still return FALSE + `ERROR_NOT_SUPPORTED` (50), increment
  `d2r_kernel32_files_stats().overlapped_rejected`, and print one stderr line
  per API. Positioned or asynchronous disk-file I/O is not implemented.
* `lpSecurityAttributes` and `hTemplateFile` are ignored, as in winshim.
  `dwShareMode` and `dwFlagsAndAttributes` are passed through, and winshim
  ignores them.
* Seek targets of 4 GiB or more are rejected by this adapter, even when a
  high output pointer is supplied. This is a project limit, not full Win32
  support. Size high is forwarded from the raw query; large-file acceptance
  also requires that raw implementation to preserve size and cursor width.

## Known deviations and remaining integration work

* The initial repair snapshot's raw GetFileSize truncated a synthetic
  4 GiB + 7 file to 7 and its raw position API exposed only the low DWORD.
  The adapter now consumes the high size word, but cannot recover bits the
  raw layer has already lost. The Winshim maker owns full-width size queries,
  failed-query cursor restoration and explicit rejection of unrepresentable
  raw positions. Large-file compatibility remains partial pending combined
  verification; a correct size query alone does not establish seek support.
* The initial raw layer did not retain guest read-access rights and could
  allow reads on write-only handles or leave stale LastError after read
  failure. The Winshim maker owns access state and host-error translation.
* Cross-drive relative paths still use the current directory of the wrong
  drive. Per-drive state/policy is deferred to the coordinated path owner.
* Closing a search handle through CloseHandle is a project extension, not
  proof of Win32 ownership compatibility: Windows documents FindClose for
  these handles. Existing file/sync ownership tests retain this behavior.
* `GetFileAttributesA` returns NORMAL (0x80) or DIRECTORY (0x10). It never
  returns ARCHIVE or READONLY.
* Win32 FindFirstFileA treats a pattern ending in `\` as an error. The
  adapter canonicalizes the trailing separator away, so the directory
  itself is found. Win32 trimming of trailing dots and spaces in components
  is not modeled.
* `ReadFile`/`WriteFile` with a NULL count pointer and no OVERLAPPED is
  undefined in Win32. The adapter simply skips the count write.
* `SetFilePointer` with FILE_CURRENT or FILE_END reads the base position
  and then seeks, so it is not atomic against another thread using the
  same handle.

## Verification

Run from the repo root. Private artifacts go to the ignored
`build/claude-wave4/kernel32_files/` and `build/glm-wave1/files_adapter/`.

```sh
mkdir -p build/claude-wave4/kernel32_files
cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
   -o build/claude-wave4/kernel32_files/kernel32_files_test \
   tests/claude_wave4/kernel32_files_test.c runtime/src/kernel32_files_adapters.c \
   runtime/src/dispatch.c runtime/src/winshim.c runtime/src/cpu.c \
   runtime/src/pe_image.c runtime/src/address_space.c -pthread -lm
./build/claude-wave4/kernel32_files/kernel32_files_test
# sanitizers
cc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
   -fno-omit-frame-pointer -Wall -Wextra -Werror -Iruntime/include \
   -o build/claude-wave4/kernel32_files/kernel32_files_test_san \
   tests/claude_wave4/kernel32_files_test.c runtime/src/kernel32_files_adapters.c \
   runtime/src/dispatch.c runtime/src/winshim.c runtime/src/cpu.c \
   runtime/src/pe_image.c runtime/src/address_space.c -pthread -lm
./build/claude-wave4/kernel32_files/kernel32_files_test_san
# binding table vs the catalogue
./build/claude-wave4/kernel32_files/kernel32_files_test --bindings | python3 -c "
import json,sys
c={(x['dll'].lower(),x.get('symbol')):x for x in json.load(open('metadata/win32-import-contracts.json'))['contracts']}
bad=0
for l in sys.stdin:
    n,k=l.split(); x=c.get(('kernel32.dll',n))
    bad+=not(x and x['calling_convention']=='stdcall' and x['stack_bytes']==4*int(k) and x.get('status')=='verified')
print('mismatches',bad)"
```

The standalone test defines a not-owned
`d2r_kernel32_sync_close_handle` stub returning `-1`, because the sync lane
is not linked there; it therefore covers the winshim fallback path of
CloseHandle only.

Combined-lane regression (CloseHandle closing real sync-lane event handles
plus file/search/thread fallbacks, through the real dispatcher):

```sh
mkdir -p build/glm-wave1/files_adapter
cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
   -o build/glm-wave1/files_adapter/files_adapter_test \
   tests/glm_wave1/files_adapter_test.c runtime/src/kernel32_files_adapters.c \
   runtime/src/kernel32_sync_adapters.c runtime/src/dispatch.c \
   runtime/src/winshim.c runtime/src/cpu.c runtime/src/pe_image.c \
   runtime/src/address_space.c -pthread -lm
./build/glm-wave1/files_adapter/files_adapter_test
# sanitizers
cc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
   -fno-omit-frame-pointer -Wall -Wextra -Werror -Iruntime/include \
   -o build/glm-wave1/files_adapter/files_adapter_test_san \
   tests/glm_wave1/files_adapter_test.c runtime/src/kernel32_files_adapters.c \
   runtime/src/kernel32_sync_adapters.c runtime/src/dispatch.c \
   runtime/src/winshim.c runtime/src/cpu.c runtime/src/pe_image.c \
   runtime/src/address_space.c -pthread -lm
./build/glm-wave1/files_adapter/files_adapter_test_san
```

The standalone test builds an independently authored PE32 in memory, with
one `KERNEL32.dll` descriptor and 15 named imports (the 14 this lane binds
plus GetModuleFileNameA, deliberately unregistered). It loads the PE with
`d2r_pe_load` and installs contracts that mirror the catalogue. Each call
pushes the arguments and a return address, then dispatches the IAT slot's
synthetic thunk the way lifted `call [IAT]` does. After every call it checks
ESP and EIP, which proves the callee popped exactly the contract's bytes.
The combined test uses the same call shape with both lanes registered.

Coverage (standalone test):

* registration and binding for all 14 imports; CloseHandle exactly once;
  GetModuleFileNameA absent from the table
* a call to GetModuleFileNameA traps `no registered shim` (misc owns it)
* a deliberate catalogue mismatch on CloseHandle, which traps as expected
* path canonicalization
* current-directory get/set and its size protocol
* relative, case-insensitive open
* reads, seeks in all three forms, and short or EOF reads
* NOACCESS preflight rejections, including a read-only destination that
  fails before any I/O instead of trapping in the guarded store
* rejection of OVERLAPPED
* invalid handles and double close
* PATH_NOT_FOUND, FILE_EXISTS and FILE_NOT_FOUND
* writing a temp file, flushing it and reading it back, with a host-side
  byte check
* wildcard enumeration to NO_MORE_FILES
* single-file find closed through CloseHandle
* MAX_PATH bounds and page-spanning strings

Coverage (combined test, real dispatcher, both lanes):

* duplicate-free registration across lanes (files binds CloseHandle once;
  the sync table does not bind it)
* unnamed event close through CloseHandle: handle leaves the sync
  registry, SetEvent/wait on the dead handle fail with
  ERROR_INVALID_HANDLE, double close fails, LastError is preserved on the
  successful close
* named event with two opens: refcounted close, object destroyed on the
  last close, the name is gone afterwards
* file close through the fallback with a host-side byte check
* search handle close through CloseHandle (FindClose afterwards fails)
* thread handle close through the fallback after a real guest thread ran
  and was waited on
* bogus handles (0, small, 0xDEADBEEF, 0xFFFFFFFF) all fail with
  ERROR_INVALID_HANDLE

Sandbox files live under
`build/claude-wave4/kernel32_files/run-<pid>/` and
`build/glm-wave1/files_adapter/run-<pid>/` and are removed at the end of
the run.

## Seek/size repair verification (2026-10-07)

Primary contracts:
[SetFilePointer](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-setfilepointer)
defines a signed high:low distance, unchanged cursor for negative targets,
and sentinel/error disambiguation;
[GetFileSize](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfilesize)
requires the high size output when supplied and NO_ERROR on sentinel-valued
success. The exact overflow rejection code 87 is the adapter's explicit
unsupported-range policy, not a measured Windows differential result.

The authored tracked regression in `tests/claude_wave4/kernel32_files_test.c`
adds INT64_MAX/INT64_MIN and exact-boundary moves, unchanged cursor/high-word
checks, signed versus unsigned low-word controls, successful sentinel seeks,
and a sparse UINT32_MAX-byte size query with and without the high output.
It keeps all original binding, count, EOF and CloseHandle assertions.

Private frozen evidence: `build/astra-fleet-wave2-20261007/file_seek_overflow/`.
Reproduce from the repository root:

```sh
python3 build/astra-fleet-wave2-20261007/file_seek_overflow/run.py
python3 build/astra-fleet-wave2-20261007/file_seek_overflow/run_faults.py
```

Both normal and ASan/UBSan builds pass the original 359 checks with old and
repaired adapters, the expanded 517 checks with the repair, and all 154
combined file/sync checks. The same expanded test against the prior adapter
fails five assertions normally and terminates on signed overflow under UBSan.
Private raw-error/high-size doubles pass 419 checks with the repair and fail
13 assertions with the prior adapter in both modes; those are adapter-only
contract tests, not proof of raw filesystem behavior. Every compile uses
`-Wall -Wextra -Werror`; sanitizers have no suppression environment.

Dependencies are frozen and SHA256-manifested before verification. Concurrent
changes in other lanes are recorded separately in `changes.json`. These are
scope-specific Linux synthetic checks. Root owns the authoritative combined
repository gate. No Windows differential, game boot/menu or Apple execution
acceptance is implied.

A second independently frozen integration snapshot includes the concurrent
Winshim maker's size/seek changes. Run
`python3 build/astra-fleet-wave2-20261007/file_seek_overflow/run_integration.py`.
It passes 548 checks and the unchanged 154 combined checks in normal and
ASan/UBSan builds. The extra synthetic 4 GiB + 7 fixture now returns high:low
`1:7`; seeking to EOF is explicitly rejected with error 87 and cursor 1
unchanged, while subtracting 4 GiB from EOF reaches 7. This proves these bounded
combined behaviors, not support for positions at or beyond 4 GiB. The raw
read-access changes visible in this second snapshot were not independently
retested by this repair round.

## Preflight fixture integration (2026-10-07)

The [output preflight](FILES_PREFLIGHT.md) regression
(`tests/astra_wave17/file_access_test.c`, 313 checks, GCC and Clang) is now
integrated into this suite's expectations. The inherited behavior — a
readable read-only destination consuming a real read, returning success and
trapping in the guarded store — was incorrect: it is now FALSE +
`ERROR_NOACCESS` before any I/O, with the cursor and the zeroed count
output untouched. The protected-read block in
`tests/claude_wave4/kernel32_files_test.c` asserts exactly that (no trap,
count 0, cursor preserved), and the subsequent cursor expectation follows
the un-consumed read (5, not 9). No assertion was removed; one trap check
became four result/error/trap/count checks.

Verification builds each suite with GCC and Clang at
`-std=c11 -O1 -Wall -Wextra -Werror` into private ignored output
directories, e.g. `build/w18-file-fixture/<run>/`. This lane is a Linux
synthetic check only; it implies no Windows differential conformance and no
game boot claim.
