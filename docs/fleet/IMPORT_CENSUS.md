# IMPORT_CENSUS — 1.14d import surface vs runtime bindings

Wave 44 (glm2-import-census). Tool `tools/import_census.py` (stdlib, ~0.07 s);
tests `tests/glm_wave2/test_import_census.py`; artifacts in
`build/glm2-import-census/`; run `python3 tools/import_census.py [--json|--md]`.
**263/371 imports bound (70.9%) · 46 stub-known · 62 missing (82.5% known).**

## Methodology

- Imports: `priv/game/1.14d/Game.exe` via `tools/recomp/pe.py` — 19 DLLs, 371 thunks (342 by name, 29 by ordinal).
- **BOUND** = aliased in `winshim.h` (`#define <Name> d2r_<Name>`), a
  `d2r_<Name>` identifier in production `runtime/src/*.c` (no `*_test.c`),
  a Win32-shaped literal in an adapter table (`*_adapters.c`, feeds
  `d2r_register_shim`), or a token-pasted `ROW(Name, …)` row. Alias-only
  names are BOUND via mechanism `alias` (`GetEnvironmentStrings` →
  `d2r_GetEnvironmentStringsA`).
- **STUB-KNOWN** = not bound, but in `socket_stub_adapters.c` (WS2_32) or
  `audio_stub_adapters.c` (ddraw/binkw32/smackw32 + deferred dsound/ijl11
  ordinals), DLL-aware. 1.14d imports WS2_32/DSOUND/ijl11 **entirely by
  ordinal**; socket ordinals give honest name hints (`#115` → WSAStartup).
  DSOUND #1/#2, ijl11 #2/#3/#5 are deferred: bodies exist, but default boot
  never registers them.
- **MISSING** = neither; annotated with ABI catalogue status
  (`metadata/win32-import-contracts.json`; `verified` = implementable now).

## Per-DLL census

| DLL | imported | bound | stub-known | missing |
|---|---:|---:|---:|---:|
| KERNEL32.dll | 193 | 158 | 0 | 35 |
| USER32.dll | 61 | 61 | 0 | 0 |
| ADVAPI32.dll | 21 | 5 | 0 | 16 |
| WS2_32.dll | 24 | 0 | 24 | 0 |
| GDI32.dll | 23 | 23 | 0 | 0 |
| IMM32.dll | 11 | 11 | 0 | 0 |
| binkw32.dll | 9 | 0 | 9 | 0 |
| CRYPT32.dll | 7 | 0 | 0 | 7 |
| smackw32.dll | 6 | 0 | 6 | 0 |
| SHELL32.dll | 3 | 2 | 0 | 1 |
| ijl11.dll | 3 | 0 | 3 | 0 |
| PSAPI.DLL | 2 | 0 | 0 | 2 |
| DDRAW.dll | 2 | 0 | 2 | 0 |
| DSOUND.dll | 2 | 0 | 2 | 0 |
| WINTRUST.dll | 1 | 0 | 0 | 1 |
| WINMM.dll | 1 | 1 | 0 | 0 |
| VERSION.dll | 1 | 1 | 0 | 0 |
| ole32.dll | 1 | 1 | 0 | 0 |
| **Total** | **371** | **263** | **46** | **62** |

100% bound: USER32/GDI32/IMM32; 100% stubbed: WS2_32/binkw32/smackw32/ddraw.

## MISSING — top 50 (roles inferred; `cat.` = ABI catalogue status)

| DLL | name | cat. | apparent role (inferred) |
|---|---|---|---|
| KERNEL32.dll | CopyFileW | - | wide-char file copy |
| KERNEL32.dll | CreateDirectoryW | - | wide-char directory create |
| KERNEL32.dll | CreateFileMappingA | verified | shared/file mapping |
| KERNEL32.dll | CreateProcessW | - | launching another process |
| KERNEL32.dll | CreateToolhelp32Snapshot | - | process/module snapshot |
| KERNEL32.dll | FindFirstFileW | - | wide-char file enumeration |
| KERNEL32.dll | FindResourceA | verified | embedded PE resource lookup |
| KERNEL32.dll | FreeResource | verified | resource release |
| KERNEL32.dll | GetDateFormatA | verified | date formatting |
| KERNEL32.dll | GetFileAttributesW | - | wide-char attribute query |
| KERNEL32.dll | GetFileTime | verified | file timestamp query |
| KERNEL32.dll | GetModuleHandleW | - | wide-char module lookup |
| KERNEL32.dll | GetProcessId | - | process id of a handle |
| KERNEL32.dll | GetTempPathW | - | wide-char temp path |
| KERNEL32.dll | GetTimeFormatA | verified | time formatting |
| KERNEL32.dll | LoadLibraryW | - | wide-char DLL load |
| KERNEL32.dll | LoadResource | verified | resource data access |
| KERNEL32.dll | LocalAlloc | - | legacy local heap |
| KERNEL32.dll | LocalFree | - | legacy local heap |
| KERNEL32.dll | LockResource | verified | resource pointer |
| KERNEL32.dll | MapViewOfFile | verified | map a file mapping |
| KERNEL32.dll | Module32FirstW | - | toolhelp module walk |
| KERNEL32.dll | Module32NextW | - | toolhelp module walk |
| KERNEL32.dll | OpenProcess | - | handle to another process |
| KERNEL32.dll | OpenThread | - | handle to a thread |
| KERNEL32.dll | Process32First | - | toolhelp process walk |
| KERNEL32.dll | Process32FirstW | - | toolhelp process walk |
| KERNEL32.dll | Process32Next | - | toolhelp process walk |
| KERNEL32.dll | Process32NextW | - | toolhelp process walk |
| KERNEL32.dll | RtlCaptureContext | - | capture caller context |
| KERNEL32.dll | SetFileTime | verified | file timestamp write |
| KERNEL32.dll | SizeofResource | verified | resource size |
| KERNEL32.dll | Thread32First | - | toolhelp thread walk |
| KERNEL32.dll | Thread32Next | - | toolhelp thread walk |
| KERNEL32.dll | UnmapViewOfFile | verified | unmap a file mapping |
| ADVAPI32.dll | AllocateAndInitializeSid | - | SID construction (rights check) |
| ADVAPI32.dll | CheckTokenMembership | - | group-membership test |
| ADVAPI32.dll | CloseServiceHandle | verified | service-control cleanup |
| ADVAPI32.dll | FreeSid | - | SID release |
| ADVAPI32.dll | GetUserNameA | verified | current user name |
| ADVAPI32.dll | OpenSCManagerA | verified | service database open |
| ADVAPI32.dll | OpenServiceA | verified | service lookup |
| ADVAPI32.dll | RegCreateKeyA | verified | legacy ANSI registry create |
| ADVAPI32.dll | RegDeleteKeyA | verified | legacy ANSI registry delete |
| ADVAPI32.dll | RegDeleteValueA | verified | legacy ANSI value delete |
| ADVAPI32.dll | RegEnumValueA | verified | legacy ANSI value enum |
| ADVAPI32.dll | RegOpenKeyA | verified | legacy ANSI key open |
| ADVAPI32.dll | RegisterServiceCtrlHandlerA | verified | service control handler |
| ADVAPI32.dll | SetServiceStatus | verified | service status reporting |
| ADVAPI32.dll | StartServiceCtrlDispatcherA | verified | service dispatch entry |

Remaining 12: ADVAPI32 `RegFlushKey`; CRYPT32 `CertCloseStore`,
`CertFindCertificateInStore`, `CertFreeCertificateContext`,
`CertGetNameStringW`, `CryptMsgClose`, `CryptMsgGetParam`,
`CryptQueryObject`; WINTRUST `WinVerifyTrust`; PSAPI `GetModuleFileNameExA`,
`GetModuleInformation`; SHELL32 `ShellExecuteA`. Families: W-twins of bound A functions; resource/mapping (verified ABI);
toolhelp32 walks; Reg*A twins; service/SID group; Authenticode (no ABI rows).

## Honesty notes

Static classification only — no runtime call-frequency evidence: a MISSING
name may be dead code in 1.14d; a BOUND name may still trap. BOUND is
DLL-agnostic for the alias/impl layers; registered-literal and stub layers
are DLL-aware. Ordinal hints come from the runtime's own stub tables; over
named thunks only: 263/342 = 76.9%.
