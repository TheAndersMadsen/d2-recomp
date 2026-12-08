/* d2r/kernel32_boot_adapters.h — guest import adapters for the KERNEL32
 * boot-critical console / debugger / handle-count / exception-filter APIs
 * that no other lane owns: GetStdHandle, SetStdHandle, GetConsoleCP,
 * GetConsoleOutputCP, GetConsoleMode, WriteConsoleA/W, IsDebuggerPresent,
 * SetHandleCount, SetUnhandledExceptionFilter, UnhandledExceptionFilter,
 * OutputDebugStringA, RaiseException and FormatMessageA.
 *
 * These are the imports the CRT entry stage (BOOT.md stage crt_entry) needs
 * before WinMain, plus the console family the later d2_main stage uses. The
 * kernel32_process / _memory / _files / _sync / _text / misc lanes own
 * everything else; this lane registers nothing they register (registration
 * is last-wins in d2r_register_shim, so a duplicate would silently shadow
 * the owning lane).
 *
 * Being declared in winshim.h, or having a d2r_ body in winshim.c, is NOT
 * coverage: an import is covered only when it is registered here AND the
 * dispatcher binds it against its metadata/win32-import-contracts.json
 * contract. d2r_kernel32_boot_entries() lists exactly what this module
 * registers; d2r_kernel32_boot_unavailable() lists the boot imports it
 * deliberately does not (they stay unbound, so the dispatcher traps loudly
 * with the import name and the caller).
 *
 * Headless / offline process policy: the target product has no console, no
 * debugger and no SEH subsystem. The adapters therefore answer the way the
 * documented Win32 behavior answers for a GUI-subsystem process started
 * without inherited handles: absent standard handles, failing console
 * queries, "not debugged", and a loud trap for RaiseException (no SEH
 * delivery is claimed or emulated). UnhandledExceptionFilter answers
 * EXCEPTION_CONTINUE_SEARCH — an explicit deviation, see below. A diagnostic console mode
 * (d2r_kernel32_boot_set_console) can be enabled during frozen process
 * setup to route WriteConsole output to the host stderr while debugging.
 *
 * Threading: like every d2r_register_shim() user, call
 * d2r_register_kernel32_boot() during frozen process setup — after
 * d2r_dispatch_init and before any guest thread runs. Idempotent: a second
 * call re-registers the same bodies. The console policy and the standard
 * handle table are process-wide and must also only be changed while guest
 * threads are quiescent. Nothing here is a Win32 header type; every guest
 * pointer is a 32-bit linear address in the d2r_memory arena, accessed
 * through the guarded load/store API, so a bad pointer is an arena trap
 * (the guest access violation), never silent success.
 */
#ifndef D2R_KERNEL32_BOOT_ADAPTERS_H
#define D2R_KERNEL32_BOOT_ADAPTERS_H

#include <stdint.h>

#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Register every adapter in d2r_kernel32_boot_entries() through
 * d2r_register_shim(). Returns 0, or -1 when a registration is refused
 * (bad arguments / full registry); entries before the failing one stay
 * registered. */
int d2r_register_kernel32_boot(void);

/* What this module registers. `nargs` is the number of stack DWORDS the
 * adapter reads (== stack_bytes / 4 in the catalogue, not the C parameter
 * count); every entry is D2R_CONV_STDCALL. */
typedef struct d2r_kernel32_boot_entry {
    const char *dll;   /* always "KERNEL32.dll"                              */
    const char *name;  /* import name, exact case                            */
    uint32_t    nargs;
    d2r_conv    conv;
} d2r_kernel32_boot_entry;

const d2r_kernel32_boot_entry *d2r_kernel32_boot_entries(uint32_t *count);

/* Boot-path KERNEL32 imports of Game.exe 1.14b that are NOT registered, and
 * why. Calling one traps in the dispatcher ("has no registered shim"). */
typedef struct d2r_kernel32_boot_gap {
    const char *dll;
    const char *name;
    const char *reason;
} d2r_kernel32_boot_gap;

const d2r_kernel32_boot_gap *d2r_kernel32_boot_unavailable(uint32_t *count);

/* ---- console / standard-handle policy -------------------------------------- */

/* D2R_K32BOOT_CONSOLE_HEADLESS (default): no console exists, exactly like a
 * GUI-subsystem process started without inherited handles. GetStdHandle
 * returns NULL for the three standard ids unless SetStdHandle stored one,
 * the console queries (GetConsoleCP/OutputCP/Mode, WriteConsoleA/W) fail
 * with ERROR_INVALID_HANDLE, and OutputDebugStringA still echoes to the
 * host stderr (it is a diagnostic, not a console call).
 *
 * D2R_K32BOOT_CONSOLE_DIAG: debugging aid for bring-up. The three standard
 * ids return the synthetic tag handles below, GetConsoleMode succeeds for
 * them with the mode bits below, and WriteConsoleA/W echo the guest text to
 * the host stderr. This only helps guest code that calls GetConsoleMode /
 * WriteConsole on those handles directly: the CRT classifies standard
 * handles with GetFileType, which (files lane) answers FILE_TYPE_UNKNOWN
 * for the tags, so CRT stdio never routes to them. Non-console handles
 * still fail everywhere in both modes (a file handle installed with
 * SetStdHandle never becomes a console). */
typedef enum d2r_k32boot_console_mode {
    D2R_K32BOOT_CONSOLE_HEADLESS = 0,
    D2R_K32BOOT_CONSOLE_DIAG     = 1
} d2r_k32boot_console_mode;

/* Select the policy (frozen process setup only). Returns 0, or -1 for an
 * unknown mode (policy unchanged). */
int d2r_kernel32_boot_set_console(d2r_k32boot_console_mode mode);
/* The current policy. */
d2r_k32boot_console_mode d2r_kernel32_boot_console(void);

/* Synthetic console handles handed out by GetStdHandle in DIAG mode. They
 * DO lie inside the process-heap reserve [0x00C00000, 0x01000000), where
 * heap-backed handles (sync-lane events) live; they cannot equal one
 * because heap payloads are 16-byte aligned and the tags are odd. They are
 * also far above the file table's small integers (1..64, winshim.c) and
 * away from winshim's thread handles (0x5448'xxxx). */
#define D2R_K32BOOT_STDIN_TAG   0x00C0DE01u
#define D2R_K32BOOT_STDOUT_TAG  0x00C0DE02u
#define D2R_K32BOOT_STDERR_TAG  0x00C0DE03u

/* CONSOLE mode bits written by GetConsoleMode in DIAG mode (real Win32
 * values for a default console). */
#define D2R_K32BOOT_ENABLE_PROCESSED_INPUT        0x0001u
#define D2R_K32BOOT_ENABLE_LINE_INPUT             0x0002u
#define D2R_K32BOOT_ENABLE_ECHO_INPUT             0x0004u
#define D2R_K32BOOT_ENABLE_MOUSE_INPUT            0x0010u
#define D2R_K32BOOT_ENABLE_PROCESSED_OUTPUT       0x0001u
#define D2R_K32BOOT_ENABLE_WRAP_AT_EOL_OUTPUT     0x0002u

/* Standard handle ids (the Get/SetStdHandle nStdHandle argument, a
 * pseudo-handle constant, sign-extended by the caller to 0xFFFFFFF4..F6). */
#define D2R_K32BOOT_STD_INPUT   0xFFFFFFF6u /* (DWORD)STD_INPUT_HANDLE  -10 */
#define D2R_K32BOOT_STD_OUTPUT  0xFFFFFFF5u /* (DWORD)STD_OUTPUT_HANDLE -11 */
#define D2R_K32BOOT_STD_ERROR   0xFFFFFFF4u /* (DWORD)STD_ERROR_HANDLE  -12 */

/* Tests / tools: drop any SetStdHandle values and restore the default
 * headless policy. Does not touch the dispatcher registry (that is
 * d2r_shim_reset()). */
void d2r_kernel32_boot_reset(void);

/* ---- fixed answers (kept here so tests and docs cannot drift) -------------- */

/* UnhandledExceptionFilter's return: EXCEPTION_CONTINUE_SEARCH — no filter
 * emulation, no handler execution, nothing claims the exception. This is a
 * documented DEVIATION: Microsoft's reference gives 0 for a debugged
 * process and EXCEPTION_EXECUTE_HANDLER (1) otherwise, after the installed
 * top-level filter ran. The runtime cannot run that guest filter, so it
 * does not claim the non-debugged handler path. */
#define D2R_K32BOOT_EXCEPTION_CONTINUE_SEARCH 0u

/* Console code page reported in DIAG mode (raw winshim answer, US OEM). */
#define D2R_K32BOOT_CONSOLE_CP 437u

/* ERROR_MR_MID_NOT_FOUND — FormatMessageA's real failure for an unknown
 * system message id (the catalogue does not carry it). */
#define D2R_K32BOOT_ERROR_MR_MID_NOT_FOUND 317u

/* ERROR_RESOURCE_LANG_NOT_FOUND (1815, 0x717) — FormatMessageA's documented
 * failure for a specific LANGID with no message. */
#define D2R_K32BOOT_ERROR_RESOURCE_LANG_NOT_FOUND 1815u

/* Language ids FormatMessageA serves from its single English table
 * (winnt.h: MAKELANGID(p, s) = (s << 10) | p). */
#define D2R_K32BOOT_LANG_USER_DEFAULT   0x0400u /* LANG_NEUTRAL, SUBLANG_DEFAULT     */
#define D2R_K32BOOT_LANG_SYSTEM_DEFAULT 0x0800u /* LANG_NEUTRAL, SUBLANG_SYS_DEFAULT */
#define D2R_K32BOOT_LANG_EN_US          0x0409u /* LANG_ENGLISH, SUBLANG_ENGLISH_US  */

/* FormatMessageA flags understood by this lane (real Win32 values). */
#define D2R_K32BOOT_FM_ALLOCATE_BUFFER 0x00000100u
#define D2R_K32BOOT_FM_IGNORE_INSERTS  0x00000200u
#define D2R_K32BOOT_FM_FROM_STRING     0x00000400u
#define D2R_K32BOOT_FM_FROM_HMODULE    0x00000800u
#define D2R_K32BOOT_FM_FROM_SYSTEM     0x00001000u
#define D2R_K32BOOT_FM_ARGUMENT_ARRAY  0x00002000u
#define D2R_K32BOOT_FM_MAX_WIDTH_MASK  0x000000FFu

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_BOOT_ADAPTERS_H */
