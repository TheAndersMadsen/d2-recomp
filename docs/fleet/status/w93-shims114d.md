# w93-shims114d status (1.14d Win32 Import Contracts & Adapter Lane)

Task: Close all 37 unbound static imports of Diablo II LoD 1.14d `Game.exe`
(`631066c1...`): add all 37 missing ABI contracts (16 existing `kernel32_w`
shims + 21 new `win32_114d` shims) to `metadata/win32-import-contracts.json`,
implement `runtime/include/d2r/win32_114d_adapters.h` and
`runtime/src/win32_114d_adapters.c`, verify with a full dispatcher test suite
under GCC 16, Clang 23, and Clang 23 ASan+UBSan+LSan, and unblock sibling
`w93-lift114d` to boot 1.14d past call #1204 (`KERNEL32!CreateEventW`).

## State: DONE — 371/371 1.14d imports contracted; 21/21 new shims implemented & verified

- **Import ABI contracts (`metadata/win32-import-contracts.json`):**
  - Expanded catalogue from 343 to **380 contracts** (+37 verified x86 `stdcall`
    rows; all 343 existing rows preserved unchanged).
  - Added 4 Microsoft Learn API evidence sources (`api:psapi.h`,
    `api:tlhelp32.h`, `api:wincrypt.h`, `api:wintrust.h`) alongside existing
    pinned Win32 SDK sources.
  - 16 `kernel32_w` rows contracted: `CopyFileW` (12B), `CreateDirectoryW` (8B),
    `CreateToolhelp32Snapshot` (8B), `FindFirstFileW` (8B), `GetFileAttributesW`
    (4B), `GetModuleHandleW` (4B), `GetTempPathW` (8B), `LoadLibraryW` (4B),
    `Module32FirstW` (8B), `Module32NextW` (8B), `Process32First` (8B),
    `Process32FirstW` (8B), `Process32Next` (8B), `Process32NextW` (8B),
    `Thread32First` (8B), `Thread32Next` (8B).
  - 21 `win32_114d` rows contracted:
    - `KERNEL32`: `CreateEventW` (16B), `CreateFileW` (28B),
      `CreateProcessW` (40B), `GetProcessId` (4B), `IsBadStringPtrA` (8B),
      `OpenProcess` (12B), `OpenThread` (12B), `RtlCaptureContext` (4B).
    - `ADVAPI32`: `AllocateAndInitializeSid` (44B / 11 args),
      `CheckTokenMembership` (12B).
    - `WINTRUST`: `WinVerifyTrust` (12B).
    - `CRYPT32`: `CertCloseStore` (8B), `CertFindCertificateInStore` (24B),
      `CertFreeCertificateContext` (4B), `CertGetNameStringW` (24B),
      `CryptMsgClose` (4B), `CryptMsgGetParam` (20B), `CryptQueryObject` (44B).
    - `PSAPI`: `GetModuleFileNameExA` (16B), `GetModuleInformation` (16B).
    - `SHELL32`: `ShellExecuteA` (24B).
  - `python3 tools/recomp/import_contracts.py audit priv/game/1.14d/Game.exe`:
    **371/371 cleanup known** (356 verified, 15 partial Bink/Smacker, 0 unknown,
    0 unverified).

- **Adapter lane (`runtime/include/d2r/win32_114d_adapters.h`, `runtime/src/win32_114d_adapters.c`):**
  - Exports `int d2r_register_win32_114d(d2r_memory *mem);` (auto-discovered by
    `tools/recomp/run_boot.py` as `status='linked', ret='int', param='mem'`),
    `void d2r_win32_114d_reset(void);`, `d2r_win32_114d_entries()`, and
    `d2r_win32_114d_get_stats()`.
  - `CreateEventW` delegates through `d2r_kernel32_sync_table()`'s `CreateEventA`
    body (with guest-heap narrow scratch for non-NULL UTF-16LE names, preserving
    `LastError` / `ERROR_ALREADY_EXISTS`), so events created by 1.14d's worker
    init (`0x402980`) live directly in `kernel32_sync`'s handle table and work
    seamlessly with `WaitForSingleObject`, `SetEvent`, `ResetEvent`, `OpenEventA`,
    and `CloseHandle`.
  - `CreateFileW` transcodes UTF-16LE to CP1252 (handling optional `\\?\X:\`
    local extended-path prefix), canonicalizes through
    `d2r_kernel32_files_full_path()`, and opens inside winshim's sandbox via
    `d2r_CreateFileA()`.
  - `IsBadStringPtrA` performs page-guarded readability scans via
    `d2r_mem_can_access()` without faulting on unmapped/wrap addresses.
  - `RtlCaptureContext` preflights write access across all 716 bytes of x86
    `CONTEXT`, zeroes it, and populates `ContextFlags`, selectors, GPRs, caller
    `EIP`, `EFlags`, and post-`ret 4` `ESP`.
  - `AllocateAndInitializeSid` (11 args / 44B) + `CheckTokenMembership` validate
    guest pointers, emit `D2R_W114D_FAKE_SID` (`0x53494421u`, paired with
    `advapi`'s no-op `FreeSid`), and answer deterministic non-admin (`*IsMember = 0`).
  - `GetProcessId`, `GetModuleInformation` (live guarded PE32 header parser for
    current process), and `GetModuleFileNameExA` (leak-free flat scratch read
    of winshim's module path + truncation contract) serve current-process queries
    and refuse foreign handles cleanly.
  - `CreateProcessW`, `OpenProcess`, `OpenThread`, `WinVerifyTrust`, all 7
    `CRYPT32!*` imports, and `ShellExecuteA` provide guarded, bounded Win32
    refusals (`ERROR_NOT_SUPPORTED`, `ERROR_ACCESS_DENIED`, `TRUST_E_NOSIGNATURE`,
    `CRYPT_E_NO_MATCH` / `CRYPT_E_NOT_FOUND` / `ERROR_INVALID_HANDLE`,
    `SE_ERR_ACCESSDENIED` <= 32).
  - Declared HLE body grades (`D2R_SHIM_FULL` / `D2R_SHIM_DIAG` / `D2R_SHIM_STUB`)
    align with `metadata/boot/required_imports_114d.txt` for zero `LEVEL-MISMATCH`.

- **Ghidra MCP inspection (read-only on `/Game114d.exe-af0ea9`):**
  - Verified caller expectations at `0x402980`/`0x4027c0` (`CreateEventW` + worker
    `WaitForSingleObject`/`SetEvent`), `0x402820`/`0x6a8b91` (`CreateFileW`),
    `0x407a80` (`AllocateAndInitializeSid` 11-arg + `CheckTokenMembership` + `FreeSid`),
    `0x407a20` (`OpenProcess` + `GetModuleFileNameExA`), `0x402a90`
    (`GetModuleInformation` 12B), `0x401cb0` (`GetProcessId`), `0x404ff0`/`0x404f80`
    (`IsBadStringPtrA`), `0x404660` (`RtlCaptureContext`), `0x404210`
    (`CreateProcessW`), `0x517ad6` (`WinVerifyTrust`), `0x517c30`/`0x517df5`
    (`CRYPT32!*`), and `0x51e9d0` (`ShellExecuteA`). No `agent.gpr` writes made.

## Files owned & delivered

- `metadata/win32-import-contracts.json` (modified: 343 -> 380 contracts, +4 `api:*` sources)
- `runtime/include/d2r/win32_114d_adapters.h` (new)
- `runtime/src/win32_114d_adapters.c` (new)
- `tests/w93/win32_114d_adapters_test.c` (new)
- `docs/fleet/status/w93-shims114d.md` (this file)

## Verification

- `python3 tools/recomp/import_contracts.py validate`:
  `import_contracts: valid — 380 contracts; 365 verified, 15 partial, 0 unverified`
- `python3 tools/recomp/test_import_contracts.py`: 33/33 OK
- `python3 tools/recomp/import_contracts.py audit priv/game/1.14d/Game.exe`:
  `TOTAL: 371 imports; 356 verified, 15 partial, 0 unverified, 0 unknown; cleanup known 371/371`
- `tests/w93/win32_114d_adapters_test.c` (artifacts in `build/w93-114d/shims114d/`):
  - GCC 16.1.1 (`-std=c11 -O1 -g -fno-strict-aliasing -Wall -Wextra -Werror`): PASS (0 warnings)
  - Clang 23.1.5 (`-std=c11 -O1 -g -fno-strict-aliasing -Wall -Wextra -Werror`): PASS (0 warnings)
  - Clang 23.1.5 ASan+UBSan+LSan (`-fsanitize=address,undefined -fno-sanitize-recover=all`, `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`): PASS (0 leaks, 0 UB, 0 traps)
- `run_boot.discover_lanes(...)`: `win32_114d` discovered as `status='linked', function='d2r_register_win32_114d', ret='int', param='mem'`.
- `python3 tests/claude_wave4/boot_runner_test.py`: 18/18 OK (`test_lane_discovery`, `test_preflight_only`, `test_returns_with_registered_lane`, etc.).
- `python3 tools/recomp/test_pe.py` & `python3 tools/recomp/test_boot_trace.py` & `python3 tools/recomp/lift_poc.py --self-test`: all PASS.
- `python3 tools/repo_guard.py tree`: clean (0 violations).
- **Live 1.14d integration confirmation (`w93-lift114d`):**
  - Preflight: **371/371 IAT bound, 0 unbound, 0 LEVEL-MISMATCH, 0 warnings** (`LANE win32_114d linked rc=0 registered=21`, `contracts=380`).
  - Live 1.14d menu boot (`entry114d`): 501 GDI presents, 800x600 main menu (`V 1.14D`), 67,044,052 imports, 0 unresolved (`KERNEL32!CreateEventW` x2, `WINTRUST!WinVerifyTrust` x1).
  - Live 1.14d world boot (`single-player-create.txt`): 39/39 input steps, 1,082 GDI presents, 81,125,292 imports, 0 unresolved, 0 traps — entered Rogue Encampment (`Save/FleetHero.d2s` written). Zero tuning needed on any of the 21 shims.

## Proposals (outside lane file ownership)

1. **`tests/glm_wave1/abi_contract_test.py:86`**: currently asserts exact count
   `self.assertEqual(len(self.catalogue.index), 343)`, which fails with `380 != 343`
   now that the 37 1.14d contracts are in `metadata/win32-import-contracts.json`.
   Update to `self.assertGreaterEqual(len(self.catalogue.index), 343)` (or `380`).
2. **`runtime/src/advapi_adapters.c:1541-1551, 1628`**: tier-2 (`d2r_advapi_ext_register`,
   not called by default) has `AllocateAndInitializeSid` registered at 40 bytes
   (10 args) returning `PSID` instead of the real 44-byte (11-arg, `[out] PSID *pSid`)
   `BOOL`-returning Win32 signature. Recommend fixing or removing duplicate tier-2
   SID entries in favor of `win32_114d`'s verified 11-arg implementation.
3. **`Makefile`**: add a `test-win32-114d` / `test-win32-114d-sanitize` target
   wired to `tests/w93/win32_114d_adapters_test.c` (kept out of `runtime/src/*_test.c`
   because it links `kernel32_sync_adapters.c`, `kernel32_files_adapters.c`, and
   `advapi_adapters.c`).

## READY TO COMMIT

All 5 owned tracked files are clean, verified, and ready for root review and
commit. No git writes performed by this lane.
