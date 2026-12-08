# BOOT_IMPORTS — kernel32_boot lane (boot-critical KERNEL32 imports)

Status: **implemented and focused-tested on Linux, 2026-10-07 (round 2 after
review: FormatMessageA real call shape, DIAG/collision corrections, NULL
written-count, RaiseException caller, Interlocked ownership).** This is the
separate production boot-import lane for the KERNEL32 console / debugger /
handle-count / exception-filter imports the CRT needs before `WinMain` and
that no other lane owns. It is not a CRT-to-menu run and not an Apple/SDK
result. Synthetic dispatcher tests establish the behavior described below.
The earlier entry run stopped before this lane at the
`0x68c9c9 → 0x68c9fa` shared tail. A later bounded diagnostic using the
historical private gen3 library and runtime commit `7a175cb` records seven
calls across five lane APIs: `GetStdHandle`, `SetHandleCount`,
`SetUnhandledExceptionFilter`, `FormatMessageA` and `OutputDebugStringA`.
That diagnostic enters 924 import calls overall and exits with code 1;
it does not establish all 14 APIs, current-lifter equivalence, menu/gameplay
or Apple execution. Exact frozen identities and trace are in
`build/astra-fleet-wave5-20261007/native_boot_diagnostic_round1/report.txt`.

Owned files: `runtime/include/d2r/kernel32_boot_adapters.h`,
`runtime/src/kernel32_boot_adapters.c`,
`tests/glm_wave1/boot_import_test.c`, and this document.

`d2r_register_kernel32_boot()` registers **14 imports** with
`d2r_register_shim()`, all `KERNEL32.dll`, all stdcall, each with the stack
width recorded in `metadata/win32-import-contracts.json` (all 14 contracts
are `status: verified`; the test's `--dump` output is machine-checked
against the catalogue). Run it in frozen process setup (after
`d2r_dispatch_init`, before any guest thread). A declaration in `winshim.h`
or a body in `winshim.c` is not coverage; only a registration bound by the
dispatcher against its contract is.

Why a separate lane: the boot-runner's first plan (`run_boot.py`) reported
`crt_entry` as the first stage with unbound core imports —
GetStdHandle, IsDebuggerPresent, SetHandleCount,
SetUnhandledExceptionFilter, UnhandledExceptionFilter (all owned by nobody)
plus the two Interlocked imports (owned by the sync lane, see Gaps). This lane
takes everything on that list it can bind truthfully, plus the console
family the later `d2_main` stage needs (`GetConsoleCP`,
`GetConsoleOutputCP`, `GetConsoleMode`, `WriteConsoleA`, `WriteConsoleW`,
`SetStdHandle`, all previously unbound) and `FormatMessageA` (listed in the
`crt_static_init` slice; its two Game.exe callers are game code, not the
CRT — see the FormatMessageA section). It registers **nothing** any sibling
lane registers — registration in `d2r_register_shim` is last-wins, so a
duplicate would silently shadow the owning lane; the test asserts the
sibling-owned names are absent from this lane's inventory.

## Headless / offline process policy

The target product (macOS/iOS port) has no console, no debugger and no SEH
subsystem. The lane answers the way documented Win32 behavior answers for a
GUI-subsystem process started without inherited handles:

* **Standard handles are absent.** `GetStdHandle(-10/-11/-12)` returns NULL
  unless `SetStdHandle` installed a value; unknown ids return
  `INVALID_HANDLE_VALUE` (the documented failure value). The LastError code
  for an unknown id is not specified by the Microsoft reference;
  `ERROR_INVALID_PARAMETER` is this runtime's policy, not a verified Windows
  answer (no real caller passes an unknown id). This fixes the raw
  winshim body, which returned the request pseudo-constant (`-11`) as if it
  were a handle — the CRT would then pass a meaningless value to
  `GetFileType`/`WriteFile`.
* **`SetStdHandle`/`GetStdHandle` round-trip** exactly: the stored guest
  value (any handle, including file handles) is returned verbatim; storing 0
  clears the slot back to "absent". An installed handle is never treated as
  a console handle.
* **Console queries fail.** `GetConsoleCP`, `GetConsoleOutputCP`,
  `GetConsoleMode` and `WriteConsoleA/W` return FALSE +
  `ERROR_INVALID_HANDLE` (there is no console). `GetConsoleMode` failure
  leaves the output dword untouched — the raw winshim body wrote a 0 even on
  failure; that deviation is fixed at the adapter layer.
* **No debugger:** `IsDebuggerPresent` returns FALSE (raw winshim body).
* **Diagnostics still exist:** `OutputDebugStringA` copies the guest string
  to a bounded host buffer (NUL within 4096 bytes or truncated there) and
  echoes it to the host stderr via the raw winshim body. A bad guest pointer
  is an arena trap, never a silent drop.

`D2R_K32BOOT_CONSOLE_DIAG` (`d2r_kernel32_boot_set_console`, frozen setup
only) is a debugging aid, not the production policy: the three standard ids
return the synthetic tag handles `0x00C0DE01..03`, `GetConsoleMode`
succeeds for them with real default-console mode bits, and `WriteConsoleA/W`
echo the guest bytes (A) / UTF-16 code units (W, Latin-1 fold like the raw
body) to the host stderr and store the char count when the count pointer is
non-NULL (`lpNumberOfCharsWritten` is `_Out_opt_` in the SDK's
`consoleapi.h`). Non-console handles fail everywhere in both modes. Both
policies and the stored standard handles can be reset with
`d2r_kernel32_boot_reset()` (tests/tools).

DIAG only helps guest code that calls `GetConsoleMode`/`WriteConsole` on
those handles **directly**. It does not make the CRT see a console: the
Game.exe CRT `__ioinit` (`0x68e45c`) classifies each standard handle with
`GetFileType`, and the files lane (`kernel32_files_adapters.c`
`k32_GetFileType` → raw `d2r_GetFileType`) answers `FILE_TYPE_UNKNOWN` +
`ERROR_INVALID_HANDLE` for the tags, so CRT stdio never routes to them.

## Exception policy — truthful, no SEH emulation

* `SetUnhandledExceptionFilter(filter)` — raw winshim body: records the
  guest filter **address** (a linear address; never dereferenced or invoked)
  and returns the previous one (0 in a fresh process).
  **Limitation (winshim-owned, not changed here):** the stored filter is a
  function-static in `winshim.c` `d2r_SetUnhandledExceptionFilter`; no reset
  (`d2r_kernel32_boot_reset`, `d2r_registry_reset`, `d2r_shim_reset`)
  clears it and it is not synchronized. The test therefore checks the chain
  relative to the previously installed value and restores it.
* `UnhandledExceptionFilter(ExceptionPointers)` — reads
  `ExceptionRecord->ExceptionCode` (both guest pointers may be NULL;
  garbage still arena-traps, the truthful behavior for a fault while
  reporting a fault) for a one-line stderr diagnostic, then returns
  `EXCEPTION_CONTINUE_SEARCH` (0). The installed top-level filter is **not**
  invoked: there is no exception dispatch to hand it back to, and running
  guest code re-entrantly from the crash path is not attempted.
  **Explicit deviation:** Microsoft's reference
  (learn.microsoft.com, `errhandlingapi/nf-errhandlingapi-unhandledexceptionfilter`)
  documents 0 as "the process is being debugged" and
  `EXCEPTION_EXECUTE_HANDLER` (1) as the non-debugged answer, while this
  runtime's `IsDebuggerPresent` reports FALSE. Answering 1 would claim the
  top-level filter step happened, which this runtime cannot perform, so the
  raw body's 0 is kept. The observed Game.exe callers (GS cookie failure
  `0x68b08f`, invalid-parameter path `0x68bbc1`, abort `0x698cc1`) all
  terminate afterwards; on the `0x68bbc1` path a 0 additionally runs the
  CRT's debugger hook first.
* `RaiseException(code, flags, nargs, args)` — **traps loudly** with the
  exception parameters and the guest return address read from `[ESP]`
  ("… returning to XXXXXXXX: this runtime has no SEH delivery"; the trap pc
  is that return address). There is no frame walker, no handler search and
  no unwind; returning or ignoring the call would be a fake success.
  BOOT.md work item B6 fixes exactly this semantic ("RaiseException =
  trap").

## Registered imports (stack bytes = contract `stack_bytes`)

| Import | Bytes | Behavior |
|---|---|---|
| `GetStdHandle` | 4 | policy above; unknown id → `INVALID_HANDLE_VALUE` + `ERROR_INVALID_PARAMETER` (runtime policy) |
| `SetStdHandle` | 2×4 | stores the value for `GetStdHandle`; unknown id → FALSE + `ERROR_INVALID_PARAMETER` (runtime policy); returns TRUE |
| `GetConsoleCP` / `GetConsoleOutputCP` | 0 | HEADLESS: 0 + `ERROR_INVALID_HANDLE`; DIAG: 437 (raw winshim) |
| `GetConsoleMode` | 8 | TRUE only for the DIAG tag handles (input `0x17`, output `0x3` mode bits); else FALSE + `ERROR_INVALID_HANDLE`, output untouched |
| `WriteConsoleA` / `WriteConsoleW` | 20 | DIAG writable tags only: guest buffer marshaled to host (1024-char cap, then truncated), echoed to host stderr by the raw bodies, char count stored if the pointer is non-NULL; else FALSE + `ERROR_INVALID_HANDLE`, count untouched |
| `IsDebuggerPresent` | 0 | FALSE (raw winshim body) |
| `SetHandleCount` | 4 | raw winshim body: returns the count (no handle-table limit exists) |
| `OutputDebugStringA` | 4 | bounded guest→host copy, raw-body stderr echo; NULL guest pointer prints `(null)` |
| `SetUnhandledExceptionFilter` | 4 | raw winshim body: store, return previous |
| `UnhandledExceptionFilter` | 4 | diagnostic line with `ExceptionCode`, returns `EXCEPTION_CONTINUE_SEARCH` (documented deviation, above) |
| `RaiseException` | 16 | loud `d2r_trap` naming the guest return address — no SEH delivery exists |
| `FormatMessageA` | 28 | bounded `FROM_SYSTEM`, see below |

### FormatMessageA — bounded and truthful

Source: Microsoft's FormatMessageA reference
(learn.microsoft.com, `winbase/nf-winbase-formatmessagea`) and the
System Error Codes pages (`debug/system-error-codes--0-499-`,
`--1700-3999-`); language constants from the SDK `winnt.h` at the
catalogue's pinned SDK commit (`MAKELANGID`, `LANG_USER_DEFAULT`,
`LANG_SYSTEM_DEFAULT`, `LANG_ENGLISH`/`SUBLANG_ENGLISH_US`).

Game.exe has two callers (addresses only; no code reproduced):

| Caller | Shape | Lane answer |
|---|---|---|
| `0x417d16` | `FROM_SYSTEM`, no `IGNORE_INSERTS`, `dwLanguageId = 0x0400` (`LANG_USER_DEFAULT`), `Arguments` NULL | **served** for every carried id |
| `0x403453` | `FROM_HMODULE \| IGNORE_INSERTS`, module from `GetModuleHandleA("NTDLL.DLL")` | **fails** `ERROR_INVALID_PARAMETER` — module message tables are not supported |

Neither caller is CRT code. Both shapes are pinned by the test.

Supported shape: `FORMAT_MESSAGE_FROM_SYSTEM` (optionally
`IGNORE_INSERTS`) into a caller buffer of `nSize` chars. `lpSource` is
ignored in that shape — the reference: "If neither of these flags is set in
dwFlags, then lpSource is ignored."

Languages: one English table. It answers `dwLanguageId` 0 (the documented
search order ends in user/system default and US English),
`LANG_USER_DEFAULT` 0x0400, `LANG_SYSTEM_DEFAULT` 0x0800 and en-US 0x0409 —
consistent with the kernel32_text lane, whose `GetUserDefaultLangID` and
`GetSystemDefaultLangID` both report 0x0409. Any other specific LANGID
(including `0x0809` en-GB and the sublanguage-neutral `0x0009`) fails with
`ERROR_RESOURCE_LANG_NOT_FOUND` (1815), the reference's answer when no
message exists for that LANGID.

The 17 carried message texts are the texts in Microsoft's System Error
Codes reference for 0, 2, 3, 5, 6, 8, 14, 18, 32, 80, 87, 110, 111, 112,
122, 126 and 234 (id 8 was corrected in round 2 to the reference's "Not
enough memory resources are available to process this command."). Each is
written with a trailing CRLF and a NUL; the return is the char count
without the NUL. The trailing CRLF is long-standing system-table behavior
but is **not** stated in the reference pages above. None of the texts
contains `%`-inserts, so the `Arguments` pointer and the vararg tail are
never read; callers get the same string with or without `IGNORE_INSERTS`.

Truthful failures (0 return, buffer untouched, the named `LastError`):

* a served language but an id the table does not carry →
  `ERROR_MR_MID_NOT_FOUND` (317). This includes real system ids outside the
  table (e.g. 1784): a table limitation, not a claim that Windows has no
  such message;
* a buffer that cannot hold text + CRLF + NUL (including `nSize` 0) →
  `ERROR_INSUFFICIENT_BUFFER`;
* unsupported shapes → `ERROR_INVALID_PARAMETER` (runtime policy, not a
  Windows-verified code): `FROM_HMODULE`, `FROM_STRING`, `ALLOCATE_BUFFER`,
  `ARGUMENT_ARRAY`, a non-zero line-width low byte (including
  `MAX_WIDTH_MASK`), any other flag bit, no `FROM_SYSTEM`, or a NULL
  buffer.

## Gaps — deliberately unregistered (`d2r_kernel32_boot_unavailable()`)

| Import | Why not registered here |
|---|---|
| `InterlockedIncrement` | owned by the `kernel32_sync` lane (`d2r_k32sync_InterlockedIncrement` body in `kernel32_sync_adapters.c`). The catalogue contract is now verified stdcall / 4 bytes (root commit `743631c`), but registration belongs to that lane; a second registration here would shadow it (`d2r_register_shim` is last-wins). |
| `InterlockedDecrement` | same: `d2r_k32sync_InterlockedDecrement`, verified stdcall / 4 bytes, awaiting registration by the sync lane. |

Both stay unbound until the sync lane registers them, so a call traps
loudly with the import name and caller — `crt_entry` keeps exactly these
two unbound core imports until then.

The test proves both halves: the two Interlocked imports (bound against
their verified stdcall/4 contracts) trap "no registered shim", and the
generic unknown-contract rule is proven on an **authored fixture import**
(`D2rFixtureUnknownConv`, not a real KERNEL32 export): a shim forced against
its unknown-convention contract traps "unverified calling convention" at
bind time.

Also still unbound on the boot path (other lanes' / root's scope, listed
for the integrator — this lane deliberately does not take them):
`CreateDirectoryA`, `DeleteFileA`, `SetEndOfFile`, `GetFullPathNameA`,
`GetLogicalDriveStringsA`, `GetVolumeInformationA` (files-lane family),
`GetComputerNameA`, `GetDiskFreeSpaceA`, `GetDriveTypeA`,
`GetPrivateProfileIntA`, `GetPrivateProfileStringA` (system/config family;
raw winshim bodies exist for all five).

## Lane discovery / integration

* The lane is picked up automatically: `tools/recomp/run_boot.py` discovers
  `runtime/src/kernel32_boot_adapters.c` exposing
  `int d2r_register_kernel32_boot(void)` (declared in
  `runtime/include/d2r/kernel32_boot_adapters.h`) and links it as an extra
  lane, exactly like `audio_stub` / `socket_stub`. Measured:
  `preflight: 260/334 IAT imports bound` (was 246) and the first plan now
  reports `first stage with unbound required imports: crt_entry (2 core:
  KERNEL32!InterlockedDecrement, KERNEL32!InterlockedIncrement)` — was 7
  core unbound at `crt_entry` before this lane.
* No Makefile change is required for the lane itself (the runner compiles
  the lane source directly). The remaining root integrations are the
  sync lane's registration of the Interlocked pair (above) and the boot shell
  (`platform/` / future `boot.mk`) calling `d2r_register_kernel32_boot()`
  alongside the other lanes, optionally selecting
  `D2R_K32BOOT_CONSOLE_DIAG` for bring-up runs.

## Scope, layout and error rules

* Guest pointers are 32-bit linear addresses in the `d2r_memory` arena;
  host pointers never enter guest memory. Guest buffers are read/written
  through the guarded accessors, so bad pointers are arena traps (the guest
  access violation), never silent success.
* Console/diagnostic host output goes to stderr only; no files, no user
  preferences, no processes are touched.
* The synthetic DIAG tag handles (`0x00C0DE01..03`) **do** lie inside the
  4 MiB process-heap reserve starting at `0x00C00000` (`winshim.c`
  `D2R_HEAP_DEFAULT_BASE`/`_RESERVE`), where heap-backed handles live (e.g.
  sync-lane event handles are `HeapAlloc` payload addresses). They cannot
  equal such a handle only because heap payloads are 16-byte aligned and
  the tags are odd. They are far above the file table's integers (1..64)
  and away from winshim's thread handles (`0x5448xxxx`). A future handle
  space that hands out odd values in that range would need re-checking.
* Nothing here is a Win32 header type or a claimed Win32 surface: no
  console exists and no SEH emulator exists. Unsupported requests fail;
  the API sections distinguish runtime error policy from Windows guarantees.

## Verification (2026-10-07 round 2, Linux, gcc 16.1.1 / clang 22.1.8)

```
cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
   -o build/opus-wave5/boot_import_fixes/bin/boot_import_test \
   tests/glm_wave1/boot_import_test.c \
   runtime/src/kernel32_boot_adapters.c runtime/src/dispatch.c \
   runtime/src/winshim.c runtime/src/cpu.c runtime/src/pe_image.c \
   runtime/src/address_space.c -pthread -lm
build/opus-wave5/boot_import_fixes/bin/boot_import_test   # → boot_import: PASS

# same sources, -O1 -fsanitize=address,undefined -fno-sanitize-recover=all,
# ASAN_OPTIONS=detect_leaks=1                              # → boot_import: PASS,
#                                                            0 sanitizer reports

build/opus-wave5/boot_import_fixes/bin/boot_import_test --dump
# 14 rows; machine-checked against metadata/win32-import-contracts.json
# (14 verified stdcall matches, 0 mismatches, 0 sibling registrations)
```

Sensitivity: the round-2 test compiled against the pre-round-2 lane source
fails 24 assertions (FormatMessageA language/lpSource/id-8/error-order
cases, NULL written-count fault, RaiseException caller, stale gap reasons)
and passes against the current source.

The focused test drives every adapter through the **real dispatcher** with
a synthetic PE's IAT (push dwords, synthetic thunk, `d2r_dispatch`), checks
EAX/EIP/ESP — the stdcall pop width is proven for all 14 on every call —
and asserts stderr output through a pipe for the diagnostic adapters. Its
contract table is hand-written (the `--dump` check against the real
catalogue is separate). It contains no game bytes; artifacts stay under
ignored `build/`.

Round 1 also measured, via `python3 tools/recomp/run_boot.py --plan cookie`:
`lane kernel32_boot linked via d2r_register_kernel32_boot() [extra lane]`,
`preflight: 260/334 IAT imports bound` (was 246), and `crt_entry` reduced
to the two Interlocked imports. That is binding evidence only.
