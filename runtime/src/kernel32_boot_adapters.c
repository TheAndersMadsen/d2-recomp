/* d2r/kernel32_boot_adapters.c — guest import adapters for the KERNEL32
 * boot-critical console / debugger / handle-count / exception-filter
 * imports. See include/d2r/kernel32_boot_adapters.h for the lane contract
 * and docs/reversing/glm/BOOT_IMPORTS.md for the full behavior table.
 *
 * Every adapter reads its stack dwords from `args` (already fetched by the
 * dispatcher, one per contract stack dword), reaches guest memory only
 * through c->mem's guarded accessors, and returns the EAX value. Where
 * winshim.c has a usable native body it is called as is (SetHandleCount,
 * IsDebuggerPresent, SetUnhandledExceptionFilter, GetConsoleCP/OutputCP in
 * DIAG mode, the WriteConsole stderr echoes); where the raw body is too
 * lenient for the documented headless policy (the GetStdHandle/SetStdHandle
 * round-trip, GetConsoleMode write-on-failure, WriteConsole handle checks)
 * the x86-visible behavior is implemented here. RaiseException traps
 * loudly: this runtime has no SEH delivery, and BOOT.md B6 fixes its
 * semantics as a trap. UnhandledExceptionFilter keeps the raw body's
 * EXCEPTION_CONTINUE_SEARCH answer as an explicit, documented deviation
 * (see its comment). */
#define _POSIX_C_SOURCE 200809L

#include "d2r/kernel32_boot_adapters.h"

#include <stdio.h>
#include <string.h>

#include "d2r/winshim.h"

#define K32B_PC 0xFFFFFFFCu /* marker pc: same as the sibling lanes       */

/* ---- guest memory helpers ------------------------------------------------ */

static uint32_t ld32(d2r_memory *mem, uint32_t addr) {
    return d2r_load32(mem, addr, K32B_PC);
}
static void st32(d2r_memory *mem, uint32_t addr, uint32_t v) {
    d2r_store32(mem, addr, v, K32B_PC);
}

/* ---- console / standard-handle policy ------------------------------------- */

/* Standard handle slots, SetStdHandle-writable in both policies:
 *   slot 0 = STD_INPUT (-10), 1 = STD_OUTPUT (-11), 2 = STD_ERROR (-12).
 * 0 = absent (the default; nothing was ever installed). Values are guest
 * handle dwords and are returned to the guest verbatim. */
static uint32_t g_std[3];
static d2r_k32boot_console_mode g_console = D2R_K32BOOT_CONSOLE_HEADLESS;

int d2r_kernel32_boot_set_console(d2r_k32boot_console_mode mode) {
    if (mode != D2R_K32BOOT_CONSOLE_HEADLESS &&
        mode != D2R_K32BOOT_CONSOLE_DIAG)
        return -1;
    g_console = mode;
    return 0;
}

d2r_k32boot_console_mode d2r_kernel32_boot_console(void) {
    return g_console;
}

void d2r_kernel32_boot_reset(void) {
    g_std[0] = g_std[1] = g_std[2] = 0;
    g_console = D2R_K32BOOT_CONSOLE_HEADLESS;
}

/* nStdHandle (a sign-extended -10/-11/-12 dword) → slot, or -1. */
static int std_slot(uint32_t which) {
    if (which == D2R_K32BOOT_STD_INPUT) return 0;
    if (which == D2R_K32BOOT_STD_OUTPUT) return 1;
    if (which == D2R_K32BOOT_STD_ERROR) return 2;
    return -1;
}

/* Is `handle` one of this lane's synthetic DIAG console handles? */
static int is_console_tag(uint32_t handle) {
    return handle == D2R_K32BOOT_STDIN_TAG ||
           handle == D2R_K32BOOT_STDOUT_TAG ||
           handle == D2R_K32BOOT_STDERR_TAG;
}
static int is_writable_console_tag(uint32_t handle) {
    return handle == D2R_K32BOOT_STDOUT_TAG ||
           handle == D2R_K32BOOT_STDERR_TAG;
}

/* HANDLE GetStdHandle(DWORD nStdHandle) — 4 bytes.
 * Documented Win32 behavior for a process without associated standard
 * handles (GUI subsystem, no inheritance): NULL. An installed SetStdHandle
 * value wins in both policies; DIAG mode additionally substitutes the
 * synthetic tag handles for absent slots. The tags only help guest code
 * that calls GetConsoleMode/WriteConsole on them directly: the CRT's
 * __ioinit classifies standard handles with GetFileType, and the files
 * lane answers FILE_TYPE_UNKNOWN for the tags, so the CRT never treats
 * them as a console. Unknown ids fail with INVALID_HANDLE_VALUE (the
 * documented failure value); the LastError code for that case is not
 * specified by the Microsoft reference, so ERROR_INVALID_PARAMETER is this
 * runtime's policy, not a verified Windows answer. */
static uint32_t sh_GetStdHandle(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    int slot = std_slot(a[0]);
    if (slot < 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_HANDLE; /* 0xFFFFFFFF */
    }
    if (g_std[slot]) return g_std[slot];
    if (g_console == D2R_K32BOOT_CONSOLE_DIAG) {
        static const uint32_t tag[3] = {
            D2R_K32BOOT_STDIN_TAG, D2R_K32BOOT_STDOUT_TAG,
            D2R_K32BOOT_STDERR_TAG};
        return tag[slot];
    }
    return 0; /* NULL: no associated standard handle */
}

/* BOOL SetStdHandle(DWORD nStdHandle, HANDLE hHandle) — 8 bytes.
 * Stores the value; GetStdHandle returns it from then on (real Win32
 * round-trip, which the raw winshim bodies do not provide). Storing 0
 * clears the slot back to "absent". Unknown ids fail (FALSE; the LastError
 * code is runtime policy, as for GetStdHandle). */
static uint32_t sh_SetStdHandle(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    int slot = std_slot(a[0]);
    if (slot < 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    g_std[slot] = a[1];
    return 1;
}

/* UINT GetConsoleCP(void) / GetConsoleOutputCP(void) — 0 bytes.
 * With no console (HEADLESS) both fail like the real API: 0 +
 * ERROR_INVALID_HANDLE. DIAG mode reports winshim's 437. */
static uint32_t sh_GetConsoleCP(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    if (g_console != D2R_K32BOOT_CONSOLE_DIAG) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    return d2r_GetConsoleCP();
}
static uint32_t sh_GetConsoleOutputCP(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    if (g_console != D2R_K32BOOT_CONSOLE_DIAG) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    return d2r_GetConsoleOutputCP();
}

/* BOOL GetConsoleMode(HANDLE, LPDWORD) — 8 bytes.
 * Succeeds only for this lane's synthetic DIAG handles; the output dword is
 * then the real default-console bit set. Everything else — including
 * HEADLESS mode entirely, and any handle another lane owns — fails with
 * ERROR_INVALID_HANDLE and leaves the output dword untouched (the raw
 * winshim body writes 0 even on failure; that deviation is fixed here). */
static uint32_t sh_GetConsoleMode(d2r_cpu *c, const uint32_t *a) {
    if (g_console == D2R_K32BOOT_CONSOLE_DIAG && is_console_tag(a[0])) {
        uint32_t mode =
            (a[0] == D2R_K32BOOT_STDIN_TAG)
                ? (D2R_K32BOOT_ENABLE_PROCESSED_INPUT |
                   D2R_K32BOOT_ENABLE_LINE_INPUT |
                   D2R_K32BOOT_ENABLE_ECHO_INPUT |
                   D2R_K32BOOT_ENABLE_MOUSE_INPUT)
                : (D2R_K32BOOT_ENABLE_PROCESSED_OUTPUT |
                   D2R_K32BOOT_ENABLE_WRAP_AT_EOL_OUTPUT);
        st32(c->mem, a[1], mode);
        return 1;
    }
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}

/* BOOL WriteConsoleA/W(HANDLE, const VOID *, DWORD chars, LPDWORD written,
 * LPVOID reserved) — 20 bytes each. Output goes to the host stderr through
 * the raw winshim bodies; the guest buffer is marshaled to a host copy
 * first (the raw bodies take host pointers). Only this lane's writable DIAG
 * handles succeed; the written-count dword is stored only on success and
 * only when the pointer is non-NULL (the SDK declares it _Out_opt_,
 * consoleapi.h WriteConsoleA/W). */
#define K32B_CONSOLE_CAP 1024u /* chars copied per call, then truncated   */

static uint32_t sh_WriteConsoleA(d2r_cpu *c, const uint32_t *a) {
    if (g_console != D2R_K32BOOT_CONSOLE_DIAG || !is_writable_console_tag(a[0])) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    char buf[K32B_CONSOLE_CAP];
    uint32_t chars = a[2] < K32B_CONSOLE_CAP ? a[2] : K32B_CONSOLE_CAP;
    for (uint32_t i = 0; i < chars; i++)
        buf[i] = (char)d2r_load8(c->mem, a[1] + i, K32B_PC);
    uint32_t written = 0;
    if (!d2r_WriteConsoleA(a[0], buf, chars, &written, NULL)) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (a[3]) st32(c->mem, a[3], written);
    return 1;
}

static uint32_t sh_WriteConsoleW(d2r_cpu *c, const uint32_t *a) {
    if (g_console != D2R_K32BOOT_CONSOLE_DIAG || !is_writable_console_tag(a[0])) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    uint16_t buf[K32B_CONSOLE_CAP];
    uint32_t chars = a[2] < K32B_CONSOLE_CAP ? a[2] : K32B_CONSOLE_CAP;
    for (uint32_t i = 0; i < chars; i++)
        buf[i] = d2r_load16(c->mem, a[1] + 2u * i, K32B_PC);
    uint32_t written = 0;
    if (!d2r_WriteConsoleW(a[0], buf, chars, &written, NULL)) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (a[3]) st32(c->mem, a[3], written);
    return 1;
}

/* ---- debugger / handle bookkeeping ---------------------------------------- */

/* BOOL IsDebuggerPresent(void) — 0 bytes. Headless policy: the guest is
 * never debugged (the raw winshim body; a truthfully reported "no"). */
static uint32_t sh_IsDebuggerPresent(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return (uint32_t)d2r_IsDebuggerPresent();
}

/* UINT SetHandleCount(UINT) — 4 bytes. Raw winshim body: returns the count
 * (CRT bookkeeping; there is no handle-table limit to raise). */
static uint32_t sh_SetHandleCount(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_SetHandleCount(a[0]);
}

/* VOID OutputDebugStringA(LPCSTR) — 4 bytes. The guest string is copied to
 * a bounded host buffer (NUL within the cap or truncated there) and handed
 * to the raw winshim body, which echoes it to the host stderr. A NULL
 * guest pointer is passed through as NULL (the body prints "(null)"). */
#define K32B_DEBUGSTR_CAP 4096u
static uint32_t sh_OutputDebugStringA(d2r_cpu *c, const uint32_t *a) {
    char buf[K32B_DEBUGSTR_CAP];
    if (!a[0]) {
        d2r_OutputDebugStringA(NULL);
        return 0;
    }
    uint32_t i = 0;
    while (i < K32B_DEBUGSTR_CAP - 1u) {
        uint8_t ch = d2r_load8(c->mem, a[0] + i, K32B_PC);
        buf[i] = (char)ch;
        i++;
        if (!ch) break;
    }
    if (i == K32B_DEBUGSTR_CAP - 1u) buf[i] = '\0';
    d2r_OutputDebugStringA(buf);
    return 0;
}

/* ---- exception policy: truthful, no SEH emulation -------------------------- */

/* LPTOP_LEVEL_EXCEPTION_FILTER SetUnhandledExceptionFilter(LPTOP_LEVEL_...)
 * — 4 bytes. Raw winshim body: records the guest filter address (a linear
 * address, never dereferenced here) and returns the previous one; the
 * filter is never invoked because no exception is ever dispatched. */
static uint32_t sh_SetUnhandledExceptionFilter(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_SetUnhandledExceptionFilter(a[0]);
}

/* LONG UnhandledExceptionFilter(PEXCEPTION_POINTERS) — 4 bytes. Called on
 * the crash path. Reads ExceptionRecord->ExceptionCode for the diagnostic
 * line only (both pointers may be NULL; garbage still arena-traps, which is
 * the truthful behavior for a fault while reporting a fault).
 *
 * DEVIATION (explicit, kept from the raw winshim body): returns
 * EXCEPTION_CONTINUE_SEARCH (0). Microsoft documents 0 as "the process is
 * being debugged" and EXCEPTION_EXECUTE_HANDLER (1) as the answer for a
 * non-debugged process, after the installed top-level filter has run —
 * while IsDebuggerPresent here reports FALSE. Answering 1 would claim the
 * top-level filter step happened; this runtime has no SEH delivery and
 * cannot run the guest filter from the crash path, so it claims nothing.
 * The guest's own crash path decides what happens next (the observed
 * Game.exe callers all terminate afterwards). */
static uint32_t sh_UnhandledExceptionFilter(d2r_cpu *c, const uint32_t *a) {
    if (a[0]) {
        uint32_t record = ld32(c->mem, a[0]);
        if (record)
            fprintf(stderr,
                    "d2r: UnhandledExceptionFilter: ExceptionCode=%08x"
                    " (no SEH emulation; EXCEPTION_CONTINUE_SEARCH)\n",
                    ld32(c->mem, record));
        else
            fprintf(stderr, "d2r: UnhandledExceptionFilter: NULL record"
                            " (no SEH emulation; EXCEPTION_CONTINUE_SEARCH)\n");
    } else {
        fprintf(stderr, "d2r: UnhandledExceptionFilter: NULL pointers"
                        " (no SEH emulation; EXCEPTION_CONTINUE_SEARCH)\n");
    }
    return D2R_K32BOOT_EXCEPTION_CONTINUE_SEARCH;
}

/* VOID RaiseException(DWORD, DWORD, DWORD, const DWORD *) — 16 bytes.
 * There is no SEH frame walker, no handler dispatch and no unwind: the
 * exception cannot be delivered, and claiming otherwise (by returning, or
 * by silently ignoring the call) would be a fake success. The adapter
 * traps loudly with the exception parameters; BOOT.md work item B6 fixes
 * exactly this semantic. */
static uint32_t sh_RaiseException(d2r_cpu *c, const uint32_t *a) {
    /* The dispatcher calls shims with the guest's return address still at
     * [ESP]; it is read for the diagnostic only (no unwind, no frame walk). */
    uint32_t ret = ld32(c->mem, (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4));
    char msg[160];
    snprintf(msg, sizeof msg,
             "RaiseException(code %08x, flags %08x, %u arguments) returning "
             "to %08x: this runtime has no SEH delivery",
             a[0], a[1], a[2], ret);
    d2r_trap(msg, ret);
    return 0; /* only reached when a test trap handler returned */
}

/* ---- FormatMessageA (bounded) ---------------------------------------------- */

/* DWORD FormatMessageA(dwFlags, lpSource, dwMessageId, dwLanguageId,
 *                      lpBuffer, nSize, Arguments) — 28 bytes.
 * Bounded, per the Microsoft FormatMessageA reference:
 *   - Supported: FORMAT_MESSAGE_FROM_SYSTEM (optionally IGNORE_INSERTS)
 *     into a caller buffer of nSize chars. lpSource is ignored in that
 *     shape (the reference: "If neither of these flags [FROM_HMODULE,
 *     FROM_STRING] is set in dwFlags, then lpSource is ignored").
 *   - One English message table, answering the language ids that resolve
 *     to it in this runtime: 0 (the documented search order ends in the
 *     user/system default and US English), LANG_USER_DEFAULT 0x0400,
 *     LANG_SYSTEM_DEFAULT 0x0800 and en-US 0x0409 — the kernel32_text lane
 *     reports 0x0409 from GetUserDefaultLangID and GetSystemDefaultLangID.
 *     Any other specific LANGID fails with ERROR_RESOURCE_LANG_NOT_FOUND,
 *     the documented answer when no message exists for that LANGID.
 *   - The carried texts contain no %inserts, so the Arguments pointer and
 *     the vararg tail are never read; callers get the same string with or
 *     without IGNORE_INSERTS.
 *   - An id the table does not carry fails with ERROR_MR_MID_NOT_FOUND.
 *     That includes real system ids outside this table: a table limitation,
 *     not a claim that Windows has no such message.
 *   - Unsupported shapes fail with ERROR_INVALID_PARAMETER (runtime
 *     policy, no output written): FROM_HMODULE, FROM_STRING,
 *     ALLOCATE_BUFFER, ARGUMENT_ARRAY, a non-zero line-width low byte, any
 *     other flag bit, a missing FROM_SYSTEM, or a NULL buffer.
 *   - A buffer that cannot hold text + CRLF + NUL fails with
 *     ERROR_INSUFFICIENT_BUFFER and is left untouched. */
typedef struct {
    uint32_t    id;
    const char *text;
} k32b_message;

/* Texts as published in Microsoft's System Error Codes reference
 * (learn.microsoft.com, debug/system-error-codes--0-499-). */
static const k32b_message g_messages[] = {
    {0,   "The operation completed successfully."},
    {2,   "The system cannot find the file specified."},
    {3,   "The system cannot find the path specified."},
    {5,   "Access is denied."},
    {6,   "The handle is invalid."},
    {8,   "Not enough memory resources are available to process this "
          "command."},
    {14,  "Not enough storage is available to complete this operation."},
    {18,  "There are no more files."},
    {32,  "The process cannot access the file because it is being used by "
          "another process."},
    {80,  "The file exists."},
    {87,  "The parameter is incorrect."},
    {110, "The system cannot open the device or file specified."},
    {111, "The file name is too long."},
    {112, "There is not enough space on the disk."},
    {122, "The data area passed to a system call is too small."},
    {126, "The specified module could not be found."},
    {234, "More data is available."},
};

/* Language ids served by the single English table (see above). */
static int fm_language_ok(uint32_t lang) {
    return lang == 0 || lang == D2R_K32BOOT_LANG_USER_DEFAULT ||
           lang == D2R_K32BOOT_LANG_SYSTEM_DEFAULT ||
           lang == D2R_K32BOOT_LANG_EN_US;
}

static uint32_t sh_FormatMessageA(d2r_cpu *c, const uint32_t *a) {
    uint32_t flags = a[0];
    static const uint32_t supported =
        D2R_K32BOOT_FM_FROM_SYSTEM | D2R_K32BOOT_FM_IGNORE_INSERTS;
    if (!(flags & D2R_K32BOOT_FM_FROM_SYSTEM) || (flags & ~supported) ||
        a[4] == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0; /* a[1] (lpSource) and a[6] (Arguments) are never read */
    }
    if (!fm_language_ok(a[3])) {
        d2r_SetLastError(D2R_K32BOOT_ERROR_RESOURCE_LANG_NOT_FOUND);
        return 0;
    }
    const k32b_message *m = NULL;
    for (size_t i = 0; i < sizeof g_messages / sizeof g_messages[0]; i++)
        if (g_messages[i].id == a[2]) {
            m = &g_messages[i];
            break;
        }
    if (!m) {
        d2r_SetLastError(D2R_K32BOOT_ERROR_MR_MID_NOT_FOUND);
        return 0;
    }
    uint32_t len = (uint32_t)strlen(m->text);
    if (len + 3u > a[5]) { /* text + "\r\n" + NUL */
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    for (uint32_t i = 0; i < len; i++) /* text, CRLF, NUL */
        d2r_store8(c->mem, a[4] + i, (uint8_t)m->text[i], K32B_PC);
    d2r_store8(c->mem, a[4] + len, '\r', K32B_PC);
    d2r_store8(c->mem, a[4] + len + 1u, '\n', K32B_PC);
    d2r_store8(c->mem, a[4] + len + 2u, '\0', K32B_PC);
    return len + 2u;
}

/* ---- registration ---------------------------------------------------------- */

typedef struct k32b_reg {
    d2r_kernel32_boot_entry pub;
    d2r_shim_fn             fn;
} k32b_reg;

#define E(name, nargs, fn) {{"KERNEL32.dll", name, nargs, D2R_CONV_STDCALL}, fn}

/* nargs = stack_bytes / 4 from metadata/win32-import-contracts.json (all
 * verified stdcall; see docs/reversing/glm/BOOT_IMPORTS.md). */
static const k32b_reg g_reg[] = {
    E("GetStdHandle",                1, sh_GetStdHandle),
    E("SetStdHandle",                2, sh_SetStdHandle),
    E("GetConsoleCP",                0, sh_GetConsoleCP),
    E("GetConsoleOutputCP",          0, sh_GetConsoleOutputCP),
    E("GetConsoleMode",              2, sh_GetConsoleMode),
    E("WriteConsoleA",               5, sh_WriteConsoleA),
    E("WriteConsoleW",               5, sh_WriteConsoleW),
    E("IsDebuggerPresent",           0, sh_IsDebuggerPresent),
    E("SetHandleCount",              1, sh_SetHandleCount),
    E("OutputDebugStringA",          1, sh_OutputDebugStringA),
    E("SetUnhandledExceptionFilter", 1, sh_SetUnhandledExceptionFilter),
    E("UnhandledExceptionFilter",    1, sh_UnhandledExceptionFilter),
    E("RaiseException",              4, sh_RaiseException),
    E("FormatMessageA",              7, sh_FormatMessageA),
};

#define K32B_NREG (sizeof g_reg / sizeof g_reg[0])

/* Only the public view of the table is exposed (no function pointers). */
static d2r_kernel32_boot_entry g_pub[K32B_NREG];

const d2r_kernel32_boot_entry *d2r_kernel32_boot_entries(uint32_t *count) {
    for (uint32_t i = 0; i < K32B_NREG; i++) g_pub[i] = g_reg[i].pub;
    if (count) *count = (uint32_t)K32B_NREG;
    return g_pub;
}

static const d2r_kernel32_boot_gap g_gaps[] = {
    {"KERNEL32.dll", "InterlockedIncrement",
     "owned by the kernel32_sync lane (d2r_k32sync_InterlockedIncrement); "
     "the catalogue contract is verified stdcall/4 bytes, but registration "
     "belongs to that lane — a second registration here would shadow it "
     "(d2r_register_shim is last-wins). Unbound until the sync lane "
     "registers it"},
    {"KERNEL32.dll", "InterlockedDecrement",
     "owned by the kernel32_sync lane (d2r_k32sync_InterlockedDecrement); "
     "same verified stdcall/4-byte contract and same ownership rule as "
     "InterlockedIncrement"},
};

const d2r_kernel32_boot_gap *d2r_kernel32_boot_unavailable(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof g_gaps / sizeof g_gaps[0]);
    return g_gaps;
}

int d2r_register_kernel32_boot(void) {
    for (uint32_t i = 0; i < K32B_NREG; i++) {
        const k32b_reg *r = &g_reg[i];
        if (d2r_register_shim_ex(r->pub.dll, r->pub.name, r->fn, r->pub.nargs,
                                 r->pub.conv, "kernel32_boot",
                                 "CRT-entry console/debugger/exception "
                                 "seams: the GetStdHandle family, "
                                 "OutputDebugStringA echoed to stderr, the "
                                 "unhandled-exception filter recorded",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    }
    return 0;
}
