# MISC import adapters (IMM32, SHELL32, VERSION, ole32, KERNEL32 modules)

Status: implemented and tested on Linux, 2026-10-07. `d2r_register_misc()`
binds 21 imports through `d2r_register_shim()`. This is **not** a boot run:
the focused tests do not establish CRT-to-menu execution, and nothing here
has run on Apple hardware. The default test binds through the dispatcher
with a synthetic PE; `--real-image` additionally checks the real 1.14b import
table from native test code (no lifted game code).

Owned files: `runtime/include/d2r/misc_adapters.h`,
`runtime/src/misc_adapters.c`, `tests/claude_wave4/misc_adapter_test.c` and
this document. See [IMPORT_CONTRACTS.md](../IMPORT_CONTRACTS.md) for the ABI
catalogue, [BOOT.md](../BOOT.md) §3.3/§4 for the boot policy this implements,
and [SHIMS.md](../SHIMS.md) for the raw winshim bodies that are reused.

## Registered set (exactly the catalogue's verified stdcall contracts)

Every row is `verified`/`stdcall` in `metadata/win32-import-contracts.json`;
`nargs*4` equals the catalogue `stack_bytes`. Only imports with a contract
are registered: winshim/user32shim bodies without a catalogue entry are not
exposed.

| import | bytes | behaviour |
|---|---|---|
| KERNEL32 `GetModuleHandleA` | 4 | NULL / process image → `D2R_MODULE_HANDLE`; a present DLL → pseudo handle; otherwise 0 + `ERROR_MOD_NOT_FOUND` |
| KERNEL32 `GetModuleFileNameA` | 12 | process image → winshim path; DLL handle → `C:\WINDOWS\system32\<dll>`; unknown handle → 0 + `ERROR_MOD_NOT_FOUND` |
| KERNEL32 `LoadLibraryA` / `LoadLibraryExA` | 4 / 12 | like `GetModuleHandleA` but counts a reference; `LoadLibraryExA` needs `hFile == 0` (else `ERROR_INVALID_PARAMETER`) |
| KERNEL32 `FreeLibrary` | 4 | present module / process image → 1 (statically imported modules never unload); anything else → 0 + `ERROR_MOD_NOT_FOUND` |
| KERNEL32 `GetProcAddress` | 8 | guest thunk / export VA, or 0 + `ERROR_PROC_NOT_FOUND` (127) |
| IMM32 ×11 | 4–16 | "no IME": delegates to the already tested `d2r_Imm*` bodies in user32shim (context 0, status 0, composition `-1`) |
| SHELL32 `SHGetFolderPathA` | 20 | synthesises a guest path (below); `E_INVALIDARG` on bad input |
| SHELL32 `SHAppBarMessage` | 8 | returns 0 for every message (no taskbar); `*pData` untouched |
| VERSION `VerQueryValueA` | 16 | always 0; mapped outputs receive guarded zero stores; `ERROR_RESOURCE_DATA_NOT_FOUND` (1812) |
| ole32 `CoTaskMemFree` | 4 | deliberate no-op (no COM task allocator is emulated) |

`GetVersion` / `GetVersionExA` are **not** registered here: they are
KERNEL32 process-info imports owned by another lane (winshim already has the
raw bodies). Registering them twice would silently replace the other lane's
adapter, so this module leaves them alone.

## Dynamic module model

No host library is ever loaded and no host pointer is ever returned.

* **Presence.** A module exists when an image added with
  `d2r_misc_add_image()` imports its DLL, plus a KERNEL32 + NTDLL baseline
  (the CRT aborts on a NULL `GetModuleHandleA("KERNEL32.DLL")`; the game also
  looks up `NTDLL.DLL`). Names follow the
  Windows rule: directories ignored, case-insensitive, `.dll` appended when
  there is no extension (a trailing `.` means "no extension").
* **Handles.** `0x7C000000 + index * 0x100000`, deterministic by first
  appearance, never mapped, never to be dereferenced. The process image keeps
  winshim's `D2R_MODULE_HANDLE` (0x00400000).
* **Absent modules.** `dbghelp`, `imagehlp`, `psapi`, `tlhelp32`, `keyhook`,
  `mscoree`, `glide3x`, `d2game` (the dynamic-name list of
  [SHIMS.md](../SHIMS.md)) are not imported, so `LoadLibraryA`/
  `GetModuleHandleA` return 0 + `ERROR_MOD_NOT_FOUND`. A later
  `GetProcAddress(0, ...)` or on any non-module handle returns 0 +
  `ERROR_MOD_NOT_FOUND`, and a missing symbol in a present module returns 0 +
  `ERROR_PROC_NOT_FOUND`. These error codes are this model's consistent
  choice, not a recorded Windows trace.
* **`GetProcAddress` results.** For a present DLL the answer is the IAT thunk
  address (`0xFFF00000+`) of the same `DLL!name` or `DLL!#ordinal` in an added
  image — the identical address the guest already holds in its IAT, so it
  dispatches through the same shim binding. Exports of the image loaded at
  `D2R_MODULE_HANDLE` return their guest VA (forwarders fail). Everything the
  image does not already import resolves to 0: there is no dynamic thunk
  minting in the dispatcher (see proposals). A name is matched exactly
  (case-sensitive); `lpProcName < 0x10000` is an ordinal.
* **Policy denials** (BOOT.md §4): KERNEL32 `FlsAlloc/FlsFree/FlsGetValue/
  FlsSetValue`, `EncodePointer/DecodePointer`,
  `InitializeCriticalSectionAndSpinCount` always return 0 so the CRT takes its
  TLS / identity / lock fallbacks identically for any image, even one that
  imports them.
* **Deviation from BOOT.md §4:** the CRT error-box probe
  (`GetProcAddress(USER32, "MessageBoxA")`) is documented as NULL. Here it
  returns the USER32 thunk when the image imports it, so an error path calls
  whatever user32 `MessageBoxA` shim is registered (or traps loudly if none).
  It is diagnostic-only; revisit if a headless run must not reach it.
* A returned thunk without a registered shim is callable only to the extent
  the dispatcher can bind it; calling it traps loudly with the import name.

## SHGetFolderPathA

`pszPath` must be a fully mapped 260-byte buffer, `hToken` 0, `dwFlags` 0 or 1
(`SHGFP_TYPE_CURRENT/DEFAULT`); `CSIDL_FLAG_*` bits are ignored (a
`CSIDL_FLAG_CREATE` request does **not** create anything; the game's own
`CreateDirectoryA` goes through winshim's sandbox). Anything else, including
an unknown CSIDL, returns `E_INVALIDARG` and an empty string when the buffer
is valid. Paths are synthesised in the guest namespace under the user root
(default `C:\Users\Player`, change with `d2r_misc_set_user_root()`); winshim
maps them under its sandbox root.

| CSIDL | path |
|---|---|
| `0x00`, `0x10` | `<root>\Desktop` |
| `0x05` `PERSONAL` | `<root>\My Documents` |
| `0x1A` `APPDATA` | `<root>\Application Data` |
| `0x1C` `LOCAL_APPDATA` | `<root>\Local Settings\Application Data` |
| `0x23` `COMMON_APPDATA` | `<root>\All Users\Application Data` |
| `0x28` `PROFILE` | `<root>` |

Static call-site evidence in 1.14b (private P-code + PE bytes, facts only):
three direct `SHGetFolderPathA` callers — `0x4025a0` and `0x40AAF0` pass
`CSIDL_PERSONAL` (0x05), `0x516F90` passes `CSIDL_COMMON_APPDATA` (0x23);
all use hToken 0 and dwFlags 0, no `CSIDL_FLAG_CREATE`. `0x402140`
additionally probes `GetProcAddress(GetModuleHandleA("Shell32.dll"),
"SHGetKnownFolderPath")`; that name is not in the IAT, so it resolves to 0
(the XP-era answer). The exact subfolder layout under the root is a design
choice, not game evidence, and no lifted code has run these callers yet.

## 1.14b dynamic-load call sites (static inventory, not execution)

`LoadLibraryA` / `GetProcAddress` / `GetModuleHandleA` strings reachable from
direct call sites, and the answer this module gives:

| request | caller(s) | answer |
|---|---|---|
| `GetModuleHandleA("KERNEL32.DLL")` + `EncodePointer`, `DecodePointer`, `FlsAlloc` family (`__mtinit`) | `0x68B0BA`–`0x68B5B7` | handle; procs denied → 0 |
| `kernel32.dll` + `InitializeCriticalSectionAndSpinCount`, `KERNEL32` + `IsProcessorFeaturePresent`, `kernel32.dll` + `GetSystemDefaultUILanguage` | `0x68C98E`, `0x690531`, `0x51F5EA` | handle; proc not imported → 0 + 127 (callers must tolerate NULL: **unverified**) |
| `mscoree.dll` + `CorExitProcess` | `0x684A7D` | module absent → 0 |
| `NTDLL.DLL` | `0x403300` | baseline handle; any proc → 0 |
| `Shell32.dll` + `SHGetKnownFolderPath` | `0x402140` | handle; proc → 0 |
| `advapi32.dll` + 4 procs | `0x401B80`, `0x412B70` | handle (imported); procs not imported → 0 (**unverified** that the caller guards every pointer; BOOT.md plans to replace this stage) |
| `Keyhook.dll`, `psapi.dll`, `imagehlp.dll`, `glide3x.dll` | `0x401630`, `0x4072B0`/`0x4074E0`, `0x409120`, `0x506310` | module absent → 0 |
| `USER32.DLL` + `MessageBoxA` | `0x69B045` | handle; thunk if the image imports `MessageBoxA` |
| `LoadLibraryExA(<language dll>)` | `0x44C940` | absent → 0 + 126 |
| `LoadLibraryA` of an extracted `ExtraWork` DLL / a `CheckRevision` DLL | `0x51D4B0`, `0x51C1A0` | absent → 0 (Battle.net/extras paths, not boot) |

## Verification

Build and run (from the repository root; binaries stay under ignored `build/`):

```sh
mkdir -p build/claude-wave4/misc_adapters
gcc -std=c11 -Wall -Wextra -Iruntime/include \
  -o build/claude-wave4/misc_adapters/misc_adapter_test \
  tests/claude_wave4/misc_adapter_test.c runtime/src/misc_adapters.c \
  runtime/src/winshim.c runtime/src/user32shim.c runtime/src/dispatch.c \
  runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c \
  -lpthread -lm
build/claude-wave4/misc_adapters/misc_adapter_test
```

AddressSanitizer/UBSan: the same command with
`-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer`.

Optional check against the real, privately supplied import table (reads the
file, copies nothing; prints `skipped` when the path is absent):

```sh
build/claude-wave4/misc_adapters/misc_adapter_test \
  --real-image priv/game/1.14b/PC/Game.exe
```

It loads the 1.14b image, adds it with `d2r_misc_add_image()` and checks that
all 334 real imports (names and ordinals) round-trip through
`GetModuleHandleA` + `GetProcAddress` to their own thunk address, that the
absent diagnostic DLLs fail, that the unimported dynamic names return 0, and
that a returned thunk is callable with `d2r_call_guest`. It does not install
the contract catalogue and does not run any lifted game code.

Catalogue cross-check (the inventory comes from the compiled adapters):

```sh
python3 - <<'PY'
import json, subprocess
exe = "build/claude-wave4/misc_adapters/misc_adapter_test"
cat = {(c["dll"], c.get("symbol")): c
       for c in json.load(open("metadata/win32-import-contracts.json"))["contracts"]}
bad = 0
for line in subprocess.check_output([exe, "--inventory"], text=True).splitlines():
    dll, name, nbytes = line.split("\t")
    c = cat.get((dll.lower(), name))
    ok = (c and c["status"] == "verified" and c["calling_convention"] == "stdcall"
          and c["stack_bytes"] == int(nbytes))
    if not ok:
        bad += 1
        print("BAD", dll, name, nbytes, c and (c["status"], c["stack_bytes"]))
print("bad:", bad)
PY
```

The test drives every adapter through the real dispatcher (`d2r_dispatch` →
thunk → contract-checked binding → pop width) using a synthetic in-memory PE,
then checks results, ESP/EIP, guest memory, `GetLastError`, bad guest
pointers (NULL, unmapped, unterminated, buffer running off the mapped end)
without any trap, dynamic `GetProcAddress` thunks called through
`call [thunk]` and `d2r_call_guest`, policy denials, ordinal lookups, main-image
exports, and the absent-DLL failure set. Deliberate faults in the adapter
(wrong stack width, wrong convention, dropped registration, ignored ordinal,
dropped denial list, host-pointer return, dropped pointer validation) are
each rejected by the test.

## Limits and open items

* The default test uses a synthetic PE; `--real-image` exercises the real
  1.14b import table but still calls the adapters from native test code, not
  from lifted game code. Behaviour of the game's own callers (NULL handling
  after a failed `GetProcAddress`, `0x51F5EA`, `0x401B80`, ...) is unverified.
* `d2r_misc_add_image()` must be called for each image the shell passes to
  `d2r_dispatch_add_image()`; without it only the KERNEL32 baseline exists and
  every `GetProcAddress` fails.
* Writability of guest output buffers is not probed (the arena API has no
  non-trapping write check): a mapped read-only destination would trap in the
  store, like a real access violation.
* No locale/ANSI conversion: all strings are treated as bytes.

## Adapter-integrator review (2026-10-07)

Guest strings now use d2r_load8 after readable-range validation and reject
address wraparound; adapters never dereference the validation host pointer.
GetModuleFileNameA serializes the complete scratch-buffer transaction and
retains configured paths longer than MAX_PATH before applying nSize. A
399-character configured path returns 399 in a 400-byte destination, or
260 with truncation in a 260-byte destination. This follows the modern
[GetModuleFileNameA contract](https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-getmodulefilenamea);
the XP non-terminated truncation behavior is not modeled despite the XP
version answer. The raw configured path remains limited to 511 characters.

Guest stores enforce page permissions. Mapping checks alone do not prove an
output is writable: a read-only output can trap, including VerQueryValueA's
synthetic failure-output stores. This is not a promise that every invalid
buffer returns an error without trapping. Module unloading, LoadLibraryExA
flags, version resources and a COM allocator remain the deviations described
above. IMM32 failure paths that access no buffers leave them untouched.

All three compiler variants pass the synthetic test and the real-image
import-table check: 334 imports, 334 handles, 334 GetProcAddress round trips.
The real-image check executes authored host test code; no game instructions
are executed by that check. Tests now release their image, arena, dispatcher
and TEB references before returning.
