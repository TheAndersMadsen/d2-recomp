# PROCESS_MIN.md — minimal HONEST KERNEL32 process-family semantics

Owner: `glm2-process-family-min` (wave 44). Module: `runtime/src/kernel32_process_min.{c,h}` (NEW, self-contained; sibling style of kernel32_process_adapters.c). Test: `tests/glm_wave2/kernel32_process_min_test.c` (174 checks; gcc+clang clean at -Wall -Wextra -Werror, -O0/-O1, ASan/UBSan clean). Feeds ADAPTER_DEBT top-10 #8 CreateProcessA, #9 ReadProcessMemory, #10 FlushInstructionCache, plus FatalAppExitA.

## What "process" means in this runtime

There are none: the runtime hosts exactly ONE guest process — Game.exe itself. No child address space, no foreign-process handle table, no handle duplication. The only honestly valid process handle is the GetCurrentProcess() pseudo-handle (D2R_CURRENT_PROCESS = 0xFFFFFFFF, issued by the kernel32_process lane), so ReadProcessMemory is meaningful only as a copy inside the one guest arena. Every function below implements meaningfully or fails with the CORRECT Win32 error — never silently succeeds with wrong semantics. Policy failures are error codes, never traps, so stalled boots stay observable.

## Per-function contract table

| import (ABI catalogue) | kind | semantics |
|---|---|---|
| `CreateProcessA` (stdcall/40, verified) | hooked policy | default FALSE + `ERROR_ACCESS_DENIED` after real `SetLastError`; optional boot-lane callback adopts the BOOL |
| `FatalAppExitA` (stdcall/8, verified) | hooked | settable hook; default = stderr log + RETURN (guest continues); real Win32 shows a modal dialog then terminates |
| `FlushInstructionCache` (stdcall/12, verified) | implemented | genuine no-op returning TRUE; args rightly ignored |
| `ReadProcessMemory` (stdcall/20, verified) | implemented | self-pseudo-handle only: real bounded copy inside the arena; else `ERROR_INVALID_HANDLE` |

**CreateProcessA.** Policy point = `d2r_process_min_config` (frozen setup; NULL fields = defaults). `create_callback == NULL` (default): deny. With a callback the shim parses lpApplicationName/lpCommandLine into bounded host copies (cap 4096 = `D2R_PROCESS_MIN_STRING_MAX`; longer strings set `truncated` bits, never fail), the STARTUPINFOA summary (cb, dwFlags, wShowWindow) and the raw dwords (bInheritHandles, dwCreationFlags), and adopts the callback's BOOL. Adopt TRUE → guest sees success with a ZEROED 16-byte PROCESS_INFORMATION (zero is an invalid Win32 handle, so consumers fail loudly downstream; last error untouched); adopt FALSE → identical to the default deny. Guards, each FALSE + `ERROR_INVALID_PARAMETER` with the callback never consulted: NULL/unreadable STARTUPINFOA (68 B), NULL PROCESS_INFORMATION, neither module name nor command line, unreadable string byte (real Win32 would fault). lpEnvironment/lpCurrentDirectory/security descriptors are deliberately not parsed: no child process would ever consume them.

**FatalAppExitA.** uAction passed through (real Win32 ignores it); message arrives as a captured host copy (unreadable pointer → the documented `D2R_PROCESS_MIN_UNREADABLE_STRING` marker, not a guest fault). Default: one stderr line (existing trap/stderr convention) then RETURN, so stalled boots proceed; the `fatal_hook` may implement real-fatal semantics itself. VOID: never touches last error.

**FlushInstructionCache — why TRUE is CORRECT, not lazy.** The runtime never executes self-modified guest bytes: the PE loader maps executable sections READ|EXEC (runtime/src/pe_image.c: `PE_SCN_MEM_EXEC` adds only `D2R_PROT_EXEC` on top of `D2R_PROT_READ`, never WRITE) and every guest store goes through the address_space guards, which refuse non-writable pages. Nothing to synchronize.

**ReadProcessMemory.** Foreign handle → FALSE + `ERROR_INVALID_HANDLE`, *count untouched (like Win32). Self-read: `d2r_mem_can_access` gates an all-or-nothing `memmove` (src/dst may overlap); inaccessible range → FALSE + `ERROR_PARTIAL_COPY` (299 = `D2R_PROCESS_MIN_ERROR_PARTIAL_COPY`) with *count = 0 — the real API can transfer partially, the arena cannot half-fault: documented divergence. `lpNumberOfBytesRead` may be NULL (ignored, like Win32); non-NULL but unwritable → `ERROR_INVALID_PARAMETER` (real Win32 would fault); `nSize == 0` → TRUE with *count = 0 (documented choice).

## Deferred names (full table: `d2r_process_min_deferred_entries()`)

CreateProcessW + FatalAppExitW (no ABI contract row — would bind only in contract-less contexts; the A twins carry the policy); IsDebuggerPresent (owned by kernel32_boot_adapters.c, headless FALSE); GetCurrentProcess/Id, TerminateProcess, GetExitCodeProcess (owned by kernel32_process_adapters.c — single ownership, d2r_register_shim last-wins); OpenProcess/WriteProcessMemory (handle issuance would fake identity); GetProcessId (trivial follow-up); SetConsoleCtrlHandler (console lane); CreateToolhelp32Snapshot + Process32*/Thread32*/Module32* (snapshot model; no surviving boot report reaches any).

## Integration proposal — boot lane (NOT applied; files not owned)

```diff
--- a/platform/host/game_runtime.h
+++ b/platform/host/game_runtime.h
@@ typedef enum d2r_game_runtime_lane @@
     D2R_GAME_LANE_BOOT, D2R_GAME_LANE_SOCKET_STUB, D2R_GAME_LANE_WINSOCK,
+    D2R_GAME_LANE_PROCESS_MIN,
     D2R_GAME_LANE_COUNT
--- a/platform/host/game_runtime.c
+++ b/platform/host/game_runtime.c
@@ includes
+#include "d2r/kernel32_process_min.h"
@@ lanes[D2R_GAME_LANE_COUNT] @@
     {"socket_stub", d2r_register_socket_stubs},
-    {"winsock", d2r_register_winsock}
+    {"winsock", d2r_register_winsock},
+    {"process_min", d2r_register_kernel32_process_min}
 };
```

Link addition: `runtime/src/kernel32_process_min.c` to the runtime adapter lane set (Makefile `GAME_RUNTIME_ADAPTERS_SRC` or equivalent). Optional frozen-setup policy, before the lanes loop:

```c
static int boot_create_policy(const d2r_process_min_create_req *req, void *u) {
    fprintf(stderr, "boot: CreateProcessA denied: %s\n",
            req->command_line ? req->command_line : "");
    return 0; /* FALSE + ERROR_ACCESS_DENIED, like the default */
}
d2r_process_min_config cfg = {0};
cfg.create_callback = boot_create_policy;
d2r_process_min_set_config(&cfg); /* before the lanes loop */
```

Follow-up PROPOSAL (kernel32_process_adapters.c owner): once this lane registers, the `g_gaps` rows for CreateProcessA/ReadProcessMemory in `d2r_kernel32_process_unavailable()` are stale (those imports bind); reword to defer here.

## Honesty notes

Adopted TRUE does not mean a process exists — it means the injected host policy claims the launch happened OUTSIDE this runtime (PI is zeros). A default FatalAppExitA continue is NOT health; read the stderr line and counters. The 4096-char cap truncates with a flag (frozen boot corpus is far below it). Deterministic, clock-free, no real processes needed; no boot run was executed for this lane (fleet rule).
