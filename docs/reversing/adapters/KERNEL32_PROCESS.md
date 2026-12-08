# KERNEL32 process / version / time adapters

Status: **implemented and focused-tested on Linux, 2026-10-07; single-ownership
revision the same day (GLM wave 1).** This is the guest import adapter layer
for the process, version and time imports of Game.exe 1.14b. It is not a
CRT-to-menu run and not an Apple/SDK result. The focused tests use hand-written dispatcher-level stand-ins (see Scope).
The adapter-integrator boot probe below establishes linkage and partial CRT
execution, with an unresolved shared-tail blocker.

Revision 2026-10-07 (GLM wave 1): the duplicate registrations are gone.
`GetCurrentThread`, `GetCurrentThreadId` and `Sleep` are registered only by
`kernel32_sync_adapters.c`, `GetSystemInfo` only by
`kernel32_memory_adapters.c`; this module registers none of them
(`d2r_register_shim()` is last-wins, so a second body would silently shadow
the owner and registration order would decide behavior). Two SYSTEMTIME
adapters were also fixed to write exactly 16 bytes (see the table). The
combined-lane proof lives in `tests/glm_wave1/process_adapter_test.c`.

Revision 2026-10-07 (Opus wave 5, same working set as the winshim
`write_systemtime` 8-WORD fix): `GetSystemTime`/`GetLocalTime` forward to
winshim's raw `d2r_GetSystemTime`/`d2r_GetLocalTime` again; the duplicate
adapter-side serialization is gone. `GetThreadPriority` is no longer listed
as unavailable: `kernel32_sync_adapters.c` registers it. This forwarding must
not be committed without the winshim fix — the 16-byte extent checks in
`tests/claude_wave4/kernel32_process_test.c` fail against the old 32-byte
winshim body.

Owned files: `runtime/include/d2r/kernel32_process_adapters.h`,
`runtime/src/kernel32_process_adapters.c`,
`tests/claude_wave4/kernel32_process_test.c`, this document, and
`tests/glm_wave1/process_adapter_test.c`.

`d2r_register_kernel32_process()` registers 20 imports with
`d2r_register_shim()`, all stdcall, each with the stack width recorded in
`metadata/win32-import-contracts.json`. Run it in frozen process setup (after
`d2r_dispatch_init`, before any guest thread). A declaration in `winshim.h` or
a body in `winshim.c` is not coverage; only a registration bound by the
dispatcher against its contract is.

## Registered imports (stack bytes = contract `stack_bytes`)

| Import | Bytes | Behavior |
|---|---|---|
| `GetCurrentProcess` | 0 | `0xFFFFFFFF` pseudo handle (winshim) |
| `GetCurrentProcessId` | 0 | host `getpid()` (winshim) |
| `GetVersion` | 0 | `0x0A280105`: 5.1, build 2600, NT (XP SP3 claim) |
| `GetVersionExA` | 4 | size 148 (OSVERSIONINFOA) or 156 (OSVERSIONINFOEXA: SP 3.0, suite 0x0100, workstation); any other `dwOSVersionInfoSize` returns 0 / `ERROR_INVALID_PARAMETER` and writes nothing |
| `GetStartupInfoA` | 4 | 68 bytes, `cb = 68`, rest zero (winshim) |
| `GetTickCount` | 0 | winshim monotonic ms |
| `timeGetTime` (WINMM) | 0 | same clock |
| `QueryPerformanceCounter` | 4 | winshim monotonic ns, preserving the native counter time basis across registration; written as two LE dwords (low first). Returns 1 |
| `QueryPerformanceFrequency` | 4 | 1 000 000 000 (winshim); two LE dwords. Returns 1 |
| `GetSystemTimeAsFileTime` | 4 | winshim realtime, 100 ns since 1601 |
| `GetSystemTime` / `GetLocalTime` | 4 | winshim's `d2r_GetSystemTime`/`d2r_GetLocalTime`: 16-byte SYSTEMTIME (exactly 8 WORDs, minwinbase.h), realtime clock, UTC / host local, ms truncated. Nothing past the structure is written |
| `GetTimeZoneInformation` | 4 | 172-byte TIME_ZONE_INFORMATION from the host offset in effect now; returns `TIME_ZONE_ID_UNKNOWN` (0), no transition dates, `Bias` in minutes west of UTC |
| `SystemTimeToFileTime` | 8 | validated: year 1601..30827, real calendar day, h<24, m<60, s<60, ms<1000; `wDayOfWeek` ignored; failure = 0 / `ERROR_INVALID_PARAMETER`, output untouched |
| `FileTimeToSystemTime` | 8 | negative (bit 63) fails; fills `wDayOfWeek` |
| `FileTimeToLocalFileTime` | 8 | adds the host UTC offset in effect now (Win32 also uses the current bias, not the bias at that date); fails if the result would be negative or overflow |
| `CompareFileTime` | 8 | unsigned 64-bit order, high dword first; returns -1 / 0 / 1 as a LONG |
| `ExitProcess` | 4 | does not return (see below) |
| `TerminateProcess` | 8 | self (`0xFFFFFFFF`) = ExitProcess; any other handle = 0 / `ERROR_INVALID_HANDLE` |
| `GetExitCodeProcess` | 8 | self writes `STILL_ACTIVE` (259) and returns 1; any other handle = 0 / `ERROR_INVALID_HANDLE`, output untouched |

Host32/64 layout rules: every guest pointer is a `uint32_t` linear address;
no host pointer or `size_t` ever enters guest memory. 64-bit outputs
(`LARGE_INTEGER`, `FILETIME`) are written as two guarded 32-bit stores, low
dword first, never through a host `int64_t *`, so they are identical on
x86_64 and arm64. Bad guest pointers (unmapped, read-only, or NULL) are arena
traps through the guarded loads/stores. The adapters do not turn them into
`FALSE`, which the original process would not do either (it would fault).

## Process exit

`ExitProcess` and `TerminateProcess(self, code)` record the code
(`d2r_kernel32_process_exit_requested()`), then call the exit hook
(`d2r_kernel32_process_set_exit_hook()`).

* The hook must not return. Platform shells install one that stops the guest
  (longjmp/unwind to the shell, or exit). The test uses `longjmp` and checks
  that the guest call frame is never resumed.
* If the hook returns, the adapter raises `d2r_trap("ExitProcess: the exit hook
  returned; guest code cannot continue")`. A guest must never continue after
  ExitProcess, and the adapter does not pretend it may.
* With no hook the default is `fflush(NULL); exit(code & 0xFF)`: the host
  process ends. POSIX keeps 8 bits, so `0x105` exits with 5. This also kills
  any other guest worker threads, as ExitProcess would. A shell that needs
  window teardown or worker joins must install a hook.
* There are no DLL-detach notifications, atexit handling beyond the host's
  `exit`, or exit-code visibility to other processes. There is no second
  process.

The only valid process handle is the `GetCurrentProcess()` pseudo handle;
there is no `OpenProcess`/`CreateProcess`, so `GetExitCodeProcess` can only
answer for the running process (always `STILL_ACTIVE`).

## Not registered by any lane (dispatcher traps loudly)

`d2r_kernel32_process_unavailable()` returns these 4 with reasons:

| Import | Why unavailable |
|---|---|
| `CreateProcessA` | no child-process model; one guest process |
| `ReadProcessMemory` | only the own address space exists |
| `GetThreadContext` | guest registers are not exposed through thread handles |
| `DuplicateHandle` | needs a process-wide handle table with reference counts; winshim thread/event/file handles have no duplicate operation |

The boot slice (`build/boot/slice.txt`, private) imports `DuplicateHandle`,
`GetThreadContext` and `GetThreadPriority` in the `fog_init` stage. No lane
binds the first two, so reaching `fog_init` traps there; `GetThreadPriority`
is bound by `kernel32_sync_adapters.c`.

Imports in the same families that this module does **not** own and does not
register: `GetCurrentThread`, `GetCurrentThreadId`, `Sleep`
(`kernel32_sync_adapters.c` — thread identity and waiting are that lane's
policy), `GetThreadPriority` (`kernel32_sync_adapters.c`), `GetSystemInfo`
(`kernel32_memory_adapters.c`), `GlobalMemoryStatus`
(kernel32_memory adapter), `GetProcessHeap`,
`GetModuleHandleA`/`GetModuleFileNameA`/`GetCommandLineA`, locale and
date/time *formatting* (`GetDateFormatA`, `GetTimeFormatA`), file times
(`GetFileTime`/`SetFileTime`), `IsDebuggerPresent`, exception filters,
`RaiseException`. No CPUID adapter exists because CPUID is an instruction, not
an import.

## Single ownership (no overlaps)

`d2r_register_shim()` lets the last registration silently win, so a duplicate
binding is a defect even when both bodies behave the same: order decides, and
a defective body can hide behind the winning one. This module therefore
registers no import that a sibling lane registers:

| Import | Sole owner | Consequence |
|---|---|---|
| `GetCurrentThread` | `kernel32_sync_adapters.c` | `0xFFFFFFFE` pseudo handle (winshim) |
| `GetCurrentThreadId` | `kernel32_sync_adapters.c` | winshim policy: a CreateThread worker's id equals the id `CreateThread` returned; any other thread (the main one) reports the low 32 bits of `pthread_self()` |
| `Sleep` | `kernel32_sync_adapters.c` | `d2r_Sleep`; `Sleep(0)` yields |
| `GetSystemInfo` | `kernel32_memory_adapters.c` | winshim's raw 36-byte SYSTEM_INFO: `wProcessorLevel = 5`, `wProcessorRevision = 0`, `dwProcessorType = 586` |

The one behavioral change of the move: this module used to patch
`wProcessorLevel`/`wProcessorRevision` to `6` / `0x0303` so SYSTEM_INFO agreed
with `cpu.c`'s CPUID leaf 1 (EAX `0x633`: family 6, model 3, stepping 3, no
SSE/SSE2). With memory the sole owner, the guest now sees winshim's raw
`5` / `0` there, which does **not** match the CPUID profile. This is a
documented, deferred gap: the fix belongs in winshim (`d2r_GetSystemInfo`,
offsets 32/34) only — a memory-lane patch would break the
`process_adapter_test.c` comparison against raw `d2r_GetSystemInfo` — and no
values are changed until the SYSTEM_INFO processor-field encoding is cited
from primary documentation (see `docs/reversing/glm/WINSHIM_FIXES.md`).
`tests/glm_wave1/process_adapter_test.c` pins the ownership (inventories are
disjoint, each moved name answers with its owner's semantics in both
registration orders), not the level/revision values.

## Verification

All commands from the repository root. Private artifacts are under
`build/claude-wave4/kernel32_process/` (lane test) and
`build/glm-wave1/process/` (combined-ownership test, auditor).

```sh
SRC="tests/claude_wave4/kernel32_process_test.c runtime/src/kernel32_process_adapters.c \
 runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
 runtime/src/pe_image.c runtime/src/address_space.c"
D=build/claude-wave4/kernel32_process; mkdir -p $D

# normal (repository CFLAGS)
gcc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include -o $D/test $SRC -pthread -lm && $D/test

# sanitizers
gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -Wall -Wextra -Iruntime/include -o $D/test_san $SRC -pthread -lm && $D/test_san

# every registration against the catalogue (name, stack bytes, convention)
$D/test --dump > $D/dump.txt
python3 -I - <<'EOF'
import json
c = json.load(open('metadata/win32-import-contracts.json'))
cat = {(x['dll'], x['symbol']): x for x in c['contracts'] if 'symbol' in x}
bad = n = 0
for line in open('build/claude-wave4/kernel32_process/dump.txt'):
    dll, name, sb, conv = line.split(); n += 1
    x = cat.get((dll.lower(), name))
    if not (x and x['status'] == 'verified' and x['calling_convention'] == conv
            and x['stack_bytes'] == int(sb)):
        bad += 1; print('MISMATCH', line.strip())
print('catalogue cross-check: %d registrations, %d mismatches' % (n, bad))
EOF

# combined-lane single ownership from the production dispatcher (GLM wave 1):
# links the real kernel32_sync and kernel32_memory adapters, registers all
# three lanes in both orders and checks the moved imports answer with their
# owner's semantics (see tests/glm_wave1/process_adapter_test.c).
G="tests/glm_wave1/process_adapter_test.c runtime/src/kernel32_process_adapters.c \
 runtime/src/kernel32_sync_adapters.c runtime/src/kernel32_memory_adapters.c \
 runtime/src/winshim.c runtime/src/dispatch.c runtime/src/cpu.c \
 runtime/src/pe_image.c runtime/src/address_space.c"
gcc -std=c11 -O0 -g -Wall -Wextra -Iruntime/include \
 -o build/glm-wave1/process/test $G -pthread -lm && build/glm-wave1/process/test
gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
 -Wall -Wextra -Iruntime/include -o build/glm-wave1/process/test_san $G \
 -pthread -lm && build/glm-wave1/process/test_san

# independent auditor, private outdir: proves no duplicate bindings remain and
# this lane is clean (no DUP_BINDING_*, no OUT_LAYOUT on kernel32_process).
python3 tools/recomp/test_adapter_contracts.py audit --outdir build/glm-wave1/process/audit
```

What the test proves, all against the production `winshim.c`, `dispatch.c`,
`cpu.c`, `pe_image.c` and `address_space.c`:

* A synthetic PE imports every adapter (and three unadapted ones). A contract
  table written independently in the test is installed, so the dispatcher
  rejects any adapter whose `nargs` or convention disagrees (a mutation that
  changed `QueryPerformanceCounter` to 2 dwords is caught).
* Each call is made with real stdcall stack discipline; ESP must return to its
  pre-push value and EIP to the pushed return address (proves the pop width).
* The lane registers exactly 20 stdcall imports with no internal duplicates
  and none of the four sibling-owned names (wave4 test); the three lanes'
  inventories are disjoint and each moved name appears in exactly one owner
  (GLM test).
* With all three lanes registered — process first and process last — the
  moved imports answer with their owner's semantics (byte-comparable
  SYSTEM_INFO policy fields), and `GetCurrentThreadId` inside a real
  `d2r_CreateThread` guest worker (a lifted stand-in run via
  `d2r_thread_entry_hook`) equals the id `CreateThread` reported, differs
  from the main thread's, and the exit code comes back through
  `GetExitCodeThread` (GLM test, through the sync lane's binding).
* Version/startup/timezone layouts, byte for byte, including that nothing
  past each structure is written — `GetStartupInfoA` (68),
  `GetTimeZoneInformation` (172), and `GetSystemTime`/`GetLocalTime` at
  exactly 16 bytes through winshim's raw bodies, which catches a return of
  the old 32-byte winshim overrun.
* Tick/QPC/QPF monotonicity and elapsed time against host-side waits; 8-byte
  out values with the neighbouring dword untouched.
* Calendar math against Python `datetime` oracle values (1601 epoch, 1970,
  leap days, 2038, 9999, a pre-Gregorian date) plus year 30827, the 12
  invalid-date cases, 3000 pseudo-random FILETIME -> SYSTEMTIME -> FILETIME
  round trips, `CompareFileTime` ordering including the unsigned high-bit case.
* Time zone: `TZ=IST-5:30`, `EST5`, `UTC0`: `GetTimeZoneInformation` Bias,
  `FileTimeToLocalFileTime` offsets, negative-result failure, `GetLocalTime`
  vs `GetSystemTime`.
* Exit: a longjmp hook is called once and the guest is never resumed; a
  returning hook raises the trap; handle validation; and a forked child with no
  hook exits with `code & 0xFF`.
* Unadapted imports trap with `KERNEL32.dll!<name> ... no registered shim`
  (wave4: `CreateProcessA`/`DuplicateHandle` with only this lane
  registered; GLM: `CreateProcessA` with all three lanes registered). The
  wave4 test also checks the gap list has exactly 4 entries and neither
  lists nor registers `GetThreadPriority`.

## Scope and limits

* The callers are dispatcher-level hand-written lifted functions, not lifted
  Game.exe code. Whether CRT startup accepts these answers is untested until
  the real CRT-to-menu run.
* `GetVersion*` answers XP SP3. The process id is the host PID. Thread ids
  come from the sync lane's `GetCurrentThreadId` (winshim policy): a
  CreateThread worker's id is the id CreateThread returned; any other thread
  reports truncated `pthread_t` values (not small integers, not stable across
  runs).
* `QueryPerformanceFrequency` is 1 GHz (winshim's nanosecond clock), not a
  realistic hardware value. Guest code that computes `counter * 1000 / freq`
  in signed 64-bit math would overflow after about 106 days of process life
  (the counter starts near 0 at registration, not at boot).
* Time zone: only the zone in effect now is described; no DST transition
  dates and no historical offsets.
* Windows-only behavior not modeled: DLL detach on exit, `GetStartupInfoA`
  populated `lpDesktop`/`lpTitle`/`wShowWindow` (all zero, so no
  `STARTF_USESHOWWINDOW`), session or terminal-server differences.
* Not run: Apple SDK, Metal, signing; macOS libc (`tzset` is POSIX and used
  under `_POSIX_C_SOURCE`, but only Linux was run).

## Adapter-integrator review (2026-10-07)

The public registration inventory is now immutable. QueryPerformanceCounter
uses the same continuous host monotonic time basis as winshim; registration
no longer resets a counter already observed by guest code. Tests bracket
guest values with the native counter and repeat registration. Microsoft's
[QPC guidance](https://learn.microsoft.com/en-us/windows/win32/sysinfo/acquiring-high-resolution-time-stamps)
describes a time basis shared across threads and processes.

Every adapter-owned multi-field structure is checked for a 2^32 crossing
before calculating field addresses. A returning diagnostic trap hook cannot
redirect the remaining fields into low guest addresses. New tests map both
ends of the address space and verify untouched canaries. Other permissions
and invalid-address faults still use guarded loads/stores.

The five focused C tests pass with Clang in plain, O2 and ASan+UBSan builds;
see [ADAPTER_ACCEPTANCE.md](../ADAPTER_ACCEPTANCE.md) for repeatable commands.
The process, memory and sync inventories have no duplicated import identities
in the live 12-lane audit. Four process imports remain deliberately unbound
as listed above; this review does not implement child processes or foreign
process-memory access.
