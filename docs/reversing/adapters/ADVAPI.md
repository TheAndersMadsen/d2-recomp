# ADVAPI32 guest-import adapters

`d2r_register_advapi()` (`runtime/include/d2r/advapi_adapters.h`,
`runtime/src/advapi_adapters.c`) binds the **19 ADVAPI32 imports** of the
1.14b `Game.exe` boot slice through `d2r_register_shim`. It must be called
with guest threads quiescent, before the first guest instruction (the
`dispatch.h` freeze rule), once per process; calling it again just replaces
the bindings.

This document is the coverage statement. A declaration in `winshim.h` or a
body in `winshim.c` is **not** adapter coverage; only the table returned by
`d2r_advapi_entries()` is. Registration is checked against the catalogue
(`metadata/win32-import-contracts.json`, all 19 rows `verified`, `stdcall`)
by the dispatcher's contract mechanism in the test below and by a catalogue
diff (commands at the bottom).

## Registered imports

| import | stack bytes | body | notes |
|---|---:|---|---|
| `RegOpenKeyA` | 12 | real | boot stage 9 (`0x401A20`) |
| `RegOpenKeyExA` | 20 | real | boot CRT static init |
| `RegCreateKeyA` | 12 | real | boot stage 9 |
| `RegCreateKeyExA` | 36 | real | boot stage 8 (`0x4018F0`); disposition computed by the adapter |
| `RegQueryValueExA` | 24 | real | type / size query, `ERROR_MORE_DATA` |
| `RegSetValueExA` | 24 | real | persistence hook fires via winshim |
| `RegCloseKey` | 4 | real | open-count accounting, see below |
| `RegFlushKey` | 4 | real (trivial) | validates the handle; persistence is per-mutation |
| `RegEnumValueA` | 32 | **limited** | validates, then always `ERROR_NO_MORE_ITEMS` |
| `RegDeleteKeyA` | 8 | **limited** | missing → `ERROR_FILE_NOT_FOUND`; existing → `ERROR_ACCESS_DENIED`, key stays |
| `RegDeleteValueA` | 8 | **limited** | same pattern as `RegDeleteKeyA` |
| `GetUserNameA` | 8 | real | fixed name `player`; fog_init diagnostic |
| `FreeSid` | 4 | real | returns NULL (success); no SIDs are ever handed out |
| `OpenSCManagerA` | 12 | **unsupported status** | `0` + `ERROR_ACCESS_DENIED` |
| `OpenServiceA` | 12 | **unsupported status** | `0` + `ERROR_INVALID_HANDLE` |
| `CloseServiceHandle` | 4 | **unsupported status** | `0` + `ERROR_INVALID_HANDLE` |
| `StartServiceCtrlDispatcherA` | 4 | **unsupported status** | `0` + `ERROR_FAILED_SERVICE_CONTROLLER_CONNECT` (1063) |
| `RegisterServiceCtrlHandlerA` | 8 | **unsupported status** | `0` + `ERROR_SERVICE_DOES_NOT_EXIST` (1060) |
| `SetServiceStatus` | 8 | **unsupported status** | `0` + `ERROR_INVALID_HANDLE` |

Not covered: the dynamic `LoadLibraryA("advapi32.dll")` + `GetProcAddress`
×4 in boot stage 4 (`0x401B80`, process DACL). Those names are not imports
and not in the catalogue; the boot document already treats that stage as
replaced (no-op).

## Result codes versus LastError

* **Reg\*** functions return their `LSTATUS` and never touch `LastError`
  (the Win32 contract). The test sets a sentinel `LastError` and asserts it
  survives every registry call, success or failure.
* **BOOL / handle** functions (`GetUserNameA`, the service family) return 0
  and publish the code through `d2r_SetLastError` (the arena TEB, FS:[0x34]).
  A successful `GetUserNameA` leaves `LastError` alone.
* Status mapping used by the registry bodies: bad/closed/unknown `HKEY` →
  6 `ERROR_INVALID_HANDLE`; missing key or value → 2 `ERROR_FILE_NOT_FOUND`;
  NULL result pointer or data-without-size → 87 `ERROR_INVALID_PARAMETER`;
  unmapped guest pointer → 998 `ERROR_NOACCESS` (checked against the address
  space; never a host fault, never a memory trap); too-small buffer → 234
  `ERROR_MORE_DATA`; `GetUserNameA` too small → 122
  `ERROR_INSUFFICIENT_BUFFER`.

## In/out size contracts

* `RegQueryValueExA`: `lpData == NULL` with `lpcbData` is a size (+ type)
  query; neither pointer is a type-only query. On success `*lpcbData` is the
  number of bytes written (not the capacity). Too small: `ERROR_MORE_DATA`,
  `*lpcbData` = bytes needed, `*lpType` is still written, **no data is
  copied**. `lpData` without `lpcbData` → `ERROR_INVALID_PARAMETER`. On any
  other failure no output is written. A NULL value name addresses the
  unnamed default value. Value names are case-insensitive.
* `RegCreateKeyExA`: `lpdwDisposition` is `REG_CREATED_NEW_KEY` = **1** /
  `REG_OPENED_EXISTING_KEY` = **2**; the pointer is optional.
* `GetUserNameA`: `*pcbBuffer` counts characters including the NUL, is set to
  the length needed on `ERROR_INSUFFICIENT_BUFFER`, and to the length written
  (7 for `player`) on success.
* Predefined roots: `0x80000000`..`0x80000003` and `0x80000005` are valid and
  survive any number of `RegCloseKey` calls; an empty or NULL subkey opens
  the key itself. `HKEY_PERFORMANCE_DATA` (`0x80000004`), `0x80000006`, NULL
  and unknown values are `ERROR_INVALID_HANDLE`.

## Open-key accounting

The winshim registry hands out subkey handles that are table indices and
never expire (`d2r_RegCloseKey` only validates). The adapter adds an atomic
per-handle open count: each successful open/create increments it, each
`RegCloseKey` decrements it, and a handle at zero is `ERROR_INVALID_HANDLE`
for close **and** for every later use. Opening the same key twice yields the
same handle value, so two closes are needed. Hosts that wipe the registry
must also call `d2r_advapi_reset()`.

## Deliberate deviations and limits (read before relying on it)

1. **Enumeration and deletion are not implemented.** winshim exposes no
   enumerate/delete primitive and this task could not edit it.
   `RegEnumValueA` ends every enumeration at index 0 and the delete calls
   refuse existing targets. Effect on the boot path: stage 9 first opens
   `HKLM\SOFTWARE\Blizzard Entertainment\Diablo II Beta`; with the key absent
   (the seeded default) the migration loop is never entered. If a Beta key
   *were* seeded, nothing would be migrated and the Beta key would stay.
   Proposal below.
2. **Services never exist.** `OpenSCManagerA` fails, which is the branch
   `0x401FB0` takes to conclude "not a service" (it only calls
   `OpenServiceA`/`StartServiceCtrlDispatcherA` after a non-NULL manager
   handle). The statuses 5 / 6 / 1063 are standard-user, non-service
   outcomes; 1060 for `RegisterServiceCtrlHandlerA` is a **chosen** status
   (no catalogue or SDK evidence in-tree) because the function is only
   reachable from the service main (`0x401F50`), which never runs.
3. **Key/value names longer than winshim stores** (components > 127 chars,
   value names > 127 chars, key paths > 255 chars): open/query report
   `ERROR_FILE_NOT_FOUND` (no such name can exist); create/set report
   `ERROR_INVALID_PARAMETER`. Value data > 1 MiB → `ERROR_NOT_ENOUGH_MEMORY`.
   winshim's table-full conditions map to `ERROR_NOT_ENOUGH_MEMORY` too.
4. **Access rights and options are ignored** (`samDesired`, `ulOptions`,
   security attributes, class string): every key is read/write.
5. **REG_SZ is stored and returned byte-for-byte**; the real ANSI API
   round-trips through UTF-16. No NUL is added or stripped.
6. **winshim's own `d2r_RegCreateKeyExA` returns swapped disposition values**
   (1 for "existing", 2 for "new"). The adapter does not use that value: it
   probes with `d2r_RegOpenKeyExA` first and reports the real Win32 codes.
7. Persistence: the adapter installs **no** persistence hook and writes no
   files. A host-installed `d2r_registry_set_persist()` hook receives
   `HKxx\<key path>\<value name>` for every successful `RegSetValueExA`; the
   key path keeps the case of whoever created each component first.
8. Pointer-fault policy: guest pointers are checked for being mapped, not for
   write permission; a store into a mapped read-only page still raises the
   address-space trap.

## Verification

All commands from the repo root. Everything private lives under
`build/claude-wave4/advapi/` (gitignored); no Blizzard bytes are involved
(the "guest" is an in-memory synthetic PE).

```sh
mkdir -p build/claude-wave4/advapi
SRC="tests/claude_wave4/advapi_test.c runtime/src/advapi_adapters.c \
     runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
     runtime/src/pe_image.c runtime/src/address_space.c"

# normal
cc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include \
   -o build/claude-wave4/advapi/advapi_test $SRC -pthread
./build/claude-wave4/advapi/advapi_test

# sanitizers
cc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
   -Wall -Wextra -Iruntime/include -o build/claude-wave4/advapi/advapi_test_san $SRC -pthread
./build/claude-wave4/advapi/advapi_test_san
cc -std=c11 -O1 -g -fsanitize=thread -Wall -Wextra -Iruntime/include \
   -o build/claude-wave4/advapi/advapi_test_tsan $SRC -pthread
./build/claude-wave4/advapi/advapi_test_tsan

# catalogue diff: the test's hand-transcribed contract rows vs the JSON
./build/claude-wave4/advapi/advapi_test --dump-contracts | sort > /tmp/rows.txt
python3 -I -c "import json;d=json.load(open('metadata/win32-import-contracts.json'));\
[print(c['symbol'],c['calling_convention'],c['stack_bytes']) for c in d['contracts'] if c['dll']=='advapi32.dll']" | sort > /tmp/cat.txt
diff /tmp/rows.txt /tmp/cat.txt && echo match
```

What the test covers: the synthetic PE imports all 19 names from
`ADVAPI32.dll`; hand-written lifted code calls them via the IAT with the
catalogue contract table installed (a wrong nargs / convention for any body
traps at bind time and fails the run), checks the guest stack is balanced
after each call, and asserts every import was exercised. Scenarios: save-path
(`InstallPath` REG_SZ) and preference (DWORD / SZ / BINARY) queries against a
seeded, isolated registry (`d2r_registry_reset()` before and after); size and
type queries, `ERROR_MORE_DATA`, case-insensitive names, default value;
create/open/disposition; set/overwrite/persistence-path capture; close
accounting; bad guest pointers (no traps); the Beta-migration, service-probe
and `GetUserNameA` paths; and LastError discipline.

## Proposals outside the owned paths

* `winshim.c`: add `d2r_RegEnumValueA`, `d2r_RegDeleteKeyA`,
  `d2r_RegDeleteValueA` (and optionally key enumeration); the adapter bodies
  marked **limited** then forward to them and the limited-behaviour rows
  above disappear.
* `winshim.c`: let `d2r_RegCloseKey` reject a never-opened subkey handle;
  the adapter already accounts for its own opens. Raw create dispositions
  were corrected in the 2026-10-07 Astra repair.
* Whoever owns the shim registry (B2 in BOOT.md): call
  `d2r_register_advapi()` next to the other `d2r_register_*` calls, before
  `d2r_thread_setup_main`/`d2r_call_guest`, and add
  `tests/claude_wave4/advapi_test.c` to the test sweep with
  `DEPS = advapi_adapters.c winshim.c dispatch.c cpu.c pe_image.c -pthread`.

## Raw registry repair (2026-10-07)

Raw key creation/open preflights the entire subkey path (under 512 bytes,
components under 128 bytes), and raw set-value rejects names of 128 bytes
or more before creating an entry or invoking persistence. Import validates
its under-520-byte input, exact root token, subpath and value name before
creating any ancestor. These are **local storage limits**, smaller than
Windows' limits; rejection is preferable to successful truncation/aliasing.
They are not a claim that Windows rejects 128-character names or returns
the shim's chosen error for them. Deep ancestry assembled through successive
relative opens can still exceed the fixed persistence-path buffer; persistence
format/length support is not completed by this repair.

The three earlier candidate hunks were reviewed separately:

- Exact root-token matching is accepted as internal persistence grammar
  validation; `HKCUgarbage` must not import into `HKCU`.
- Raw disposition values now follow
  [RegCreateKeyExA](https://learn.microsoft.com/en-us/windows/win32/api/winreg/nf-winreg-regcreatekeyexa):
  new = 1, existing = 2. The raw test's reversed expectations were corrected.
- Query prechecks a mapped data range before publishing the type. Its new
  adapter fixture verifies unchanged type/count on an unmapped-buffer failure.
  This is a shim failure-order policy, **not** an undocumented Windows promise
  about outputs after any failed
  [RegQueryValueExA](https://learn.microsoft.com/en-us/windows/win32/api/winreg/nf-winreg-regqueryvalueexa).
  The check still cannot establish writability; read-only guest outputs remain
  a separate address-space limitation.

See [ASTRA_WINSHIM.md](../glm/ASTRA_WINSHIM.md) for the frozen negative controls,
normal/sanitizer checks and remaining lifecycle restrictions. Existing access,
enumeration, deletion and handle-lifetime limitations remain.
