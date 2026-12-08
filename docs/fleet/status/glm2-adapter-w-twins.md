# status — glm2-adapter-w-twins (wave 44)

Lane: KERNEL32 W-twins + resource/mapping family from IMPORT_CENSUS.md's
62-missing list, as NEW files only. Done 2026-10-08.

- `runtime/src/kernel32_w_adapters.c` + `runtime/include/d2r/kernel32_w_adapters.h`:
  25 registered stdcall bodies — file mapping (CreateFileMappingA/W,
  MapViewOfFile, UnmapViewOfFile, FlushViewOfFile) over d2r_VirtualAlloc
  regions with file-backed seeding/write-back, W-twins (CopyFileW,
  CreateDirectoryW, FindFirstFileW, GetFileAttributesW, GetTempPathW,
  GetModuleHandleW, LoadLibraryW) over CP1252 conversion + existing A
  paths, honest empty Toolhelp32 snapshots (Process/Thread/Module W walks
  with exact dwSize ladders), fixed en-US GetDateFormatA/W + GetTimeFormatA/W.
- `tests/glm_wave2/kernel32_w_adapters_test.c`: 8911 checks through a
  synthetic PE IAT + real dispatcher; 0 failures on gcc and clang at
  -O0/-O2 and under ASan+UBSan (found and fixed two real bugs: a
  wide-string pointer stride error and an A/W find-data offset mixup).
- Census acceptance: `python3 tools/import_census.py --json` → 300/371
  bound (80.9%), KERNEL32 179/193; all 21 lane names MISSING → BOUND with
  zero census-tool edits; the 14 out-of-scope names stay honestly MISSING
  (gap-table literals deliberately split so the tool cannot overcount).
- Gates: `make poc test runtime` rc=0; `tools/repo_guard.py tree` clean.

Details: docs/fleet/W_ADAPTERS.md. Proposals (files not owned): a
CloseHandle cooperation hook in the files lane, a misc-lane module-handle
export, ABI-catalogue rows for the unverified names.
