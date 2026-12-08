# W_ADAPTERS — KERNEL32 W-twins, file mapping, Toolhelp32, date formats

Wave 44 lane `glm2-adapter-w-twins`. Self-contained NEW adapter module for
the KERNEL32 subset of `docs/fleet/IMPORT_CENSUS.md`'s 62-missing list.
Files: `runtime/src/kernel32_w_adapters.c`, `runtime/include/d2r/kernel32_w_adapters.h`,
`tests/glm_wave2/kernel32_w_adapters_test.c` (test does not auto-build; the
module does join every `runtime/src/*_adapters.c` scan).

## Census acceptance

`python3 tools/import_census.py` with this module present: **300/371 bound
(80.9%), stub-known 46, missing 25; KERNEL32.dll 179/193 bound, 14 missing.**
All 21 KERNEL32 names this lane implements moved MISSING → BOUND (mechanisms
`registered` + `impl`; no census-tool edit needed — it already globs
`runtime/src/*_adapters.c`). The gap table's name literals are split
(`"FindResource" "A"`) so its 14 out-of-scope names stay honestly MISSING.

## Implemented (25 registered bodies, all KERNEL32.dll stdcall)

| name | family | contract highlights (tests in kernel32_w_adapters_test.c) |
|---|---|---|
| CreateFileMappingA/W | mapping | anon + file-backed; size 0 = file size; zero-length file → ERROR_FILE_INVALID; >4 GiB/size-0 anon → INVALID_PARAMETER; named coalescing + ERROR_ALREADY_EXISTS, size ignored; PAGE_WRITECOPY answered READWRITE; 16 MiB cap |
| MapViewOfFile | mapping | views alias the mapping region (coherent); 64 KiB offset granularity → ERROR_MAPPED_ALIGNMENT; range overflow → INVALID_PARAMETER; FILE_MAP_WRITE on PAGE_READONLY → ACCESS_DENIED; FILE_MAP_COPY → ERROR_NOT_SUPPORTED |
| UnmapViewOfFile | mapping | whole-view write-back; unknown base → ERROR_INVALID_ADDRESS; aliased views unmap per view |
| FlushViewOfFile | mapping | file-backed view pushed to the file; anonymous trivially TRUE; unknown range → ERROR_INVALID_ADDRESS |
| CopyFileW | W-twin | CP1252 wide paths over the winshim sandbox; bFailIfExists → ERROR_FILE_EXISTS; missing source propagates; é filename survives as byte 0xE9 |
| CreateDirectoryW | W-twin | canonical guest path → winshim body; ERROR_ALREADY_EXISTS / PATH_NOT_FOUND |
| FindFirstFileW | W-twin | narrow search + WIN32_FIND_DATAA→W transcode (592 B) via scratch; wide é in cFileName; unwritable buffer → NOACCESS |
| GetFileAttributesW | W-twin | thin conversion over the A body |
| GetTempPathW | W-twin | mirrors winshim's "C:\Temp\" + size contract exactly, widened |
| GetModuleHandleW | W-twin | NULL/"Game.exe" → D2R_MODULE_HANDLE; else MOD_NOT_FOUND (see deviations) |
| LoadLibraryW | W-twin | already-loaded only, via the winshim image path; MOD_NOT_FOUND |
| GetDateFormatA/W | dates | fixed en-US: M/d/yyyy, long "Thursday, January 5, 2006", yyyy-month, month-day; flag/SYSTEMTIME validation; query-size and INSUFFICIENT_BUFFER contracts; lpFormat non-NULL fails |
| GetTimeFormatA/W | dates | h:mm:ss AM/PM, FORCE24HOUR, NOMINUTESORSECONDS, NOTIMEMARKER; hour 0/12 → 12 |
| CreateToolhelp32Snapshot | toolhelp | valid-but-empty snapshot; flag/pid validation |
| Process32First/Next (+W) | toolhelp | dwSize 296/556 else ERROR_BAD_LENGTH; empty → ERROR_NO_MORE_FILES; struct untouched; foreign handle → INVALID_HANDLE |
| Thread32First/Next | toolhelp | dwSize 28; same error ladder |
| Module32FirstW/NextW | toolhelp | dwSize 1064; same error ladder |

Unimported but implemented (brief-mandated symmetry, registered): CreateFileMappingW,
FlushViewOfFile, GetDateFormatW, GetTimeFormatW. The five catalogue-verified
rows (CreateFileMappingA 24 B, MapViewOfFile 20 B, UnmapViewOfFile 4 B,
GetDateFormatA 24 B, GetTimeFormatA 24 B) register at the catalogue stack
widths; the other names have no catalogue rows yet, so a contract-gated
dispatcher traps on their thunks until rows land (catalogue is not this
lane's file).

## Deviations (all in header doc comments too)

- Mapping/snapshot records are process-lifetime (reset clears them); the
  registered CloseHandle does not route these handles — see PROPOSALS.
- Flush/Unmap write back the whole view (Win32 writes the dirty range).
- File position of the backing handle moves on write-back (real mappings
  do not touch the handle's position).
- Mapping sizes capped at 16 MiB; 16 mappings / 16 views / 8 snapshots.
- GetModuleHandleW/LoadLibraryW answer via winshim's image path only; the
  misc lane's module table (kernel32.dll, ntdll.dll, …) is not reachable
  without a misc-lane export (see PROPOSALS).
- Dates are a fixed en-US policy (text-lane convention); custom format
  pictures fail ERROR_INVALID_PARAMETER.

## Test + exact commands

8911 checks through a synthetic PE IAT (real dispatcher, contract gate,
stdcall balance), 0 failures, gcc AND clang, ASan/UBSan clean:

    out=$(mktemp -d build/glm2-w-adapters/run-XXXXXXXX); mkdir -p "$out"
    for cc in gcc clang; do
      $cc -std=c11 -O0 -g -Wall -Wextra -Werror \
          -Iruntime/include -o "$out/$cc" \
          tests/glm_wave2/kernel32_w_adapters_test.c \
          runtime/src/kernel32_w_adapters.c \
          runtime/src/kernel32_files_adapters.c \
          runtime/src/winshim.c runtime/src/dispatch.c \
          runtime/src/cpu.c runtime/src/pe_image.c \
          runtime/src/address_space.c -pthread -lm
      timeout 120s "$out/$cc" "$out/fixtures"
    done

Run `python3 tools/import_census.py --json` after building nothing: the
21 implemented names are BOUND; the 14 gap names stay MISSING.

## Remaining KERNEL32 missing after this lane (14)

CreateProcessW, OpenProcess, OpenThread, GetProcessId, RtlCaptureContext
(real process/thread/context semantics); FindResourceA, LoadResource,
LockResource, SizeofResource, FreeResource (needs a PE .rsrc directory
walker — its own lane); GetFileTime, SetFileTime (winshim files carry no
timestamps); LocalAlloc, LocalFree (legacy heap; clean d2r_HeapAlloc
mapping for the memory lane).

## PROPOSALS (files this lane does not own)

1. `kernel32_files_adapters.c` `k32_CloseHandle`: offer the handle to a new
   `int d2r_kernel32_w_close_handle(uint32_t)` (already exported by this
   module) before the winshim fallback, exactly like the existing
   `d2r_kernel32_sync_close_handle()` cooperation, so guest CloseHandle on
   snapshot handles succeeds and mapping handles can be declined honestly:

   ```c
   --- a/runtime/src/kernel32_files_adapters.c
   +++ b/runtime/src/kernel32_files_adapters.c
   @@ k32_CloseHandle
       int rc = d2r_kernel32_sync_close_handle(a[0]);
       if (rc == 1) return 1u;
   +   if (d2r_kernel32_w_close_handle(a[0]) == 1) return 1u;
       if (rc == 0) { ... }
   ```

2. `misc_adapters.c`: export a lookup (e.g.
   `uint32_t d2r_misc_module_handle(const char *normalized)`) so
   GetModuleHandleW/LoadLibraryW resolve named DLLs through the module
   table and LoadLibraryW can maintain dyn-refs.
3. `metadata/win32-import-contracts.json` (ABI lane): add verified rows for
   the toolhelp/W names so the dispatcher binds them (CopyFileW 12,
   CreateDirectoryW 8, FindFirstFileW 8, GetFileAttributesW 4,
   GetTempPathW 8, GetModuleHandleW 4, LoadLibraryW 4,
   CreateToolhelp32Snapshot 8, Process32* 8, Thread32* 8, Module32W* 8).
