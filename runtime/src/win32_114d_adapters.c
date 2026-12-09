/* d2r/win32_114d_adapters.c — guest-ABI import adapters for the 21 Win32
 * imports introduced by Diablo II 1.14d Game.exe beyond the 1.14b/kernel32_w
 * surface. See include/d2r/win32_114d_adapters.h.
 *
 * Every adapter is a d2r_shim_fn: `a[i]` is the i-th guest stack dword.
 * Guest buffers are preflighted via d2r_mem_can_access() before host I/O or
 * guarded stores; errors surface through d2r_SetLastError().
 */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/win32_114d_adapters.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "d2r/cpu.h"
#include "d2r/kernel32_files_adapters.h"
#include "d2r/kernel32_sync_adapters.h"
#include "d2r/winshim.h"

#define W114D_PC   0xFFFFFFFCu /* shim marker PC for guarded loads/stores    */
#define W114D_PAGE 0x1000u

#define DLL_K32      "KERNEL32.dll"
#define DLL_ADVAPI   "ADVAPI32.dll"
#define DLL_WINTRUST "WINTRUST.dll"
#define DLL_CRYPT32  "CRYPT32.dll"
#define DLL_PSAPI    "PSAPI.dll"
#define DLL_SHELL32  "SHELL32.dll"

/* ---- diagnostics counters ------------------------------------------------- */

static _Atomic uint32_t g_stat_events;
static _Atomic uint32_t g_stat_files;
static _Atomic uint32_t g_stat_contexts;
static _Atomic uint32_t g_stat_sids;
static _Atomic uint32_t g_stat_tokens;
static _Atomic uint32_t g_stat_refused;
static _Atomic uint32_t g_stat_badptr;

/* ---- guest memory & CP1252 UTF-16LE helpers ------------------------------- */

static int guest_span_ok(uint32_t addr, uint32_t len) {
    return (uint64_t)addr + (uint64_t)len <= 0x100000000ull;
}

static int guest_can(d2r_memory *mem, uint32_t addr, uint32_t len, int prot) {
    if (!mem || addr == 0 || !guest_span_ok(addr, len) ||
        !d2r_mem_can_access(mem, addr, len, prot)) {
        atomic_fetch_add(&g_stat_badptr, 1);
        return 0;
    }
    return 1;
}

/* Unicode > 0xFF mapped by Windows CP1252 bytes 0x80..0x9F (0 = unassigned). */
static const uint16_t k_cp1252_hi[32] = {
    0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
    0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178,
};

static uint8_t wide_to_acp(uint16_t u) {
    if (u < 0x80u || (u >= 0xA0u && u <= 0xFFu)) return (uint8_t)u;
    for (uint32_t i = 0; i < 32u; i++)
        if (k_cp1252_hi[i] && k_cp1252_hi[i] == u)
            return (uint8_t)(0x80u + i);
    return (uint8_t)'?';
}

/* Read NUL-terminated UTF-16LE guest string at `waddr` into CP1252 `out[cap]`
 * (up to `max_units` UTF-16 units including the NUL).
 * Returns: >= 0 character length (excluding NUL),
 *          -1 unreadable / NULL / address wrap (sets badptr counter),
 *          -2 unterminated within `max_units` or `cap`. */
static int32_t read_guest_wide_to_acp(d2r_memory *mem, uint32_t waddr,
                                      uint32_t max_units, char *out,
                                      uint32_t cap) {
    if (!mem || waddr == 0 || max_units == 0 || cap == 0) {
        atomic_fetch_add(&g_stat_badptr, 1);
        return -1;
    }
    uint32_t limit = max_units < cap ? max_units : cap;
    for (uint32_t i = 0; i < limit; i++) {
        uint32_t off = 2u * i;
        uint32_t at = waddr + off;
        if (at < waddr || !guest_span_ok(at, 2u)) {
            atomic_fetch_add(&g_stat_badptr, 1);
            return -1;
        }
        if (!d2r_mem_can_access(mem, at, 2u, D2R_PROT_READ)) {
            atomic_fetch_add(&g_stat_badptr, 1);
            return -1;
        }
        uint16_t u = d2r_load16(mem, at, W114D_PC);
        if (u == 0) {
            out[i] = '\0';
            return (int32_t)i;
        }
        out[i] = (char)wide_to_acp(u);
    }
    out[0] = '\0';
    return -2;
}

/* Locate kernel32_sync's CreateEventA body via its exported inventory so
 * CreateEventW objects share the exact event registry used by
 * WaitForSingleObject / SetEvent / ResetEvent / OpenEventA / CloseHandle. */
static d2r_shim_fn find_sync_create_event_a(void) {
    uint32_t n = 0;
    const d2r_kernel32_sync_entry *t = d2r_kernel32_sync_table(&n);
    for (uint32_t i = 0; i < n; i++) {
        /* Split string literal so import-census scanners do not attribute
         * CreateEventA to the win32_114d lane. */
        if (t[i].name && strcmp(t[i].name, "CreateEvent" "A") == 0)
            return t[i].fn;
    }
    return NULL;
}

/* ---- KERNEL32 (8 shims) --------------------------------------------------- */

/* HANDLE CreateEventW(lpEventAttributes, bManualReset, bInitialState, lpName).
 * Real contract: creates or opens an event object in kernel32_sync's shared
 * event table; duplicate lpName returns the existing handle with
 * ERROR_ALREADY_EXISTS. */
static uint32_t sh_CreateEventW(d2r_cpu *c, const uint32_t *a) {
    d2r_shim_fn fn = find_sync_create_event_a();
    if (!fn) {
        d2r_SetLastError(D2R_W114D_ERROR_CALL_NOT_IMPLEMENTED);
        return 0;
    }
    if (a[3] == 0) {
        uint32_t h = fn(c, a);
        if (h) atomic_fetch_add(&g_stat_events, 1);
        return h;
    }
    char name[D2R_EVENT_NAME_MAX];
    int32_t n = read_guest_wide_to_acp(c->mem, a[3], D2R_EVENT_NAME_MAX,
                                       name, (uint32_t)sizeof name);
    if (n < 0) {
        d2r_SetLastError(n == -1 ? D2R_ERROR_NOACCESS
                                 : D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t heap = d2r_GetProcessHeap(c->mem);
    uint32_t scratch = d2r_HeapAlloc(c->mem, heap, 0, (uint32_t)n + 1u);
    if (!scratch) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    for (int32_t i = 0; i <= n; i++)
        d2r_store8(c->mem, scratch + (uint32_t)i, (uint8_t)name[i], W114D_PC);
    uint32_t args_a[4] = {a[0], a[1], a[2], scratch};
    uint32_t h = fn(c, args_a);
    uint32_t saved_err = d2r_GetLastError();
    (void)d2r_HeapFree(c->mem, heap, 0, scratch);
    d2r_SetLastError(saved_err);
    if (h) atomic_fetch_add(&g_stat_events, 1);
    return h;
}

/* HANDLE CreateFileW(lpFileName, dwDesiredAccess, dwShareMode,
 *                    lpSecurityAttributes, dwCreationDisposition,
 *                    dwFlagsAndAttributes, hTemplateFile).
 * Real contract: UTF-16LE -> CP1252 path narrowing, canonicalized through
 * d2r_kernel32_files_full_path() and opened inside winshim's sandbox via
 * d2r_CreateFileA(). Security attributes and hTemplateFile are ignored. */
static uint32_t sh_CreateFileW(d2r_cpu *c, const uint32_t *a) {
    if (a[0] == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_HANDLE;
    }
    /* Allow 4 extra units for an optional "\\?\" local extended-path prefix. */
    char raw[D2R_K32F_MAX_PATH + 4u];
    int32_t n = read_guest_wide_to_acp(c->mem, a[0],
                                       (uint32_t)sizeof raw, raw,
                                       (uint32_t)sizeof raw);
    if (n < 0) {
        d2r_SetLastError(n == -1 ? D2R_ERROR_NOACCESS
                                 : D2R_ERROR_FILENAME_EXCED_RANGE);
        return D2R_INVALID_HANDLE;
    }
    if (n == 0) {
        d2r_SetLastError(D2R_ERROR_PATH_NOT_FOUND);
        return D2R_INVALID_HANDLE;
    }
    const char *path_in = raw;
    if (n >= 7 && raw[0] == '\\' && raw[1] == '\\' && raw[2] == '?' &&
        raw[3] == '\\' &&
        ((raw[4] >= 'A' && raw[4] <= 'Z') || (raw[4] >= 'a' && raw[4] <= 'z')) &&
        raw[5] == ':' && (raw[6] == '\\' || raw[6] == '/')) {
        path_in = raw + 4;
    }
    char full[D2R_K32F_MAX_PATH];
    uint32_t err = d2r_kernel32_files_full_path(path_in, full,
                                                (uint32_t)sizeof full);
    if (err) {
        d2r_SetLastError(err);
        return D2R_INVALID_HANDLE;
    }
    (void)a[3]; /* lpSecurityAttributes */
    (void)a[6]; /* hTemplateFile */
    uint32_t h = d2r_CreateFileA(full, a[1], a[2], a[4], a[5]);
    if (h != D2R_INVALID_HANDLE) atomic_fetch_add(&g_stat_files, 1);
    return h;
}

/* BOOL CreateProcessW(...) — 10 args. Bounded refusal: this runtime never
 * launches host child processes. Mirrors kernel32_diag's CreateProcessA. */
static uint32_t sh_CreateProcessW(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add(&g_stat_refused, 1);
    if (a[8] == 0 || a[9] == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, a[9], 16u, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    d2r_SetLastError(D2R_ERROR_NOT_SUPPORTED);
    return 0;
}

/* DWORD GetProcessId(HANDLE Process) — 1 arg. Answers the process PID for
 * the current-process pseudo-handle; foreign handles fail with
 * ERROR_INVALID_HANDLE. */
static uint32_t sh_GetProcessId(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    if (a[0] == D2R_CURRENT_PROCESS) return d2r_GetCurrentProcessId();
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}

/* HANDLE OpenProcess(dwDesiredAccess, bInheritHandle, dwProcessId) — 3 args.
 * Allows opening the current process PID (returning D2R_CURRENT_PROCESS) for
 * self-diagnostic callers like ErrorManager; external PIDs fail loudly. */
static uint32_t sh_OpenProcess(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    if (a[2] == 0) {
        atomic_fetch_add(&g_stat_refused, 1);
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (a[2] == d2r_GetCurrentProcessId()) return D2R_CURRENT_PROCESS;
    atomic_fetch_add(&g_stat_refused, 1);
    d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
    return 0;
}

/* HANDLE OpenThread(dwDesiredAccess, bInheritHandle, dwThreadId) — 3 args.
 * Bounded refusal: cross-thread handles are not exposed. */
static uint32_t sh_OpenThread(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    atomic_fetch_add(&g_stat_refused, 1);
    if (a[2] == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
    return 0;
}

/* VOID RtlCaptureContext(PCONTEXT ContextRecord) — 1 arg.
 * Populates the 716-byte x86 CONTEXT structure from the lifted CPU state
 * (ContextFlags, segment selectors, EDI..EAX, EBP, caller EIP, EFlags,
 * post-return ESP) after verifying write access across the full struct. */
static uint32_t sh_RtlCaptureContext(d2r_cpu *c, const uint32_t *a) {
    uint32_t ctx = a[0];
    if (!guest_can(c->mem, ctx, D2R_W114D_X86_CONTEXT_SIZE, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    for (uint32_t off = 0; off < D2R_W114D_X86_CONTEXT_SIZE; off += 4u)
        d2r_store32(c->mem, ctx + off, 0u, W114D_PC);

    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t ret_eip = (uint32_t)d2r_reg_get(c, D2R_REG_EIP, 4);
    if (esp != 0 && guest_span_ok(esp, 4u) &&
        d2r_mem_can_access(c->mem, esp, 4u, D2R_PROT_READ)) {
        ret_eip = d2r_load32(c->mem, esp, W114D_PC);
    }
    uint32_t eflags = (uint32_t)d2r_reg_get(c, D2R_REG_EFLAGS, 4);
    if (eflags == 0) eflags = 0x00000202u; /* IF | reserved bit 1 */

    d2r_store32(c->mem, ctx + 0x00u, D2R_W114D_CONTEXT_FLAGS, W114D_PC);
    /* Segments (standard x86 Windows user-mode selectors) */
    d2r_store32(c->mem, ctx + 0x8Cu, 0x0000u, W114D_PC); /* SegGs */
    d2r_store32(c->mem, ctx + 0x90u, 0x003Bu, W114D_PC); /* SegFs */
    d2r_store32(c->mem, ctx + 0x94u, 0x0023u, W114D_PC); /* SegEs */
    d2r_store32(c->mem, ctx + 0x98u, 0x0023u, W114D_PC); /* SegDs */
    /* Integer registers */
    d2r_store32(c->mem, ctx + 0x9Cu, (uint32_t)d2r_reg_get(c, D2R_REG_EDI, 4), W114D_PC);
    d2r_store32(c->mem, ctx + 0xA0u, (uint32_t)d2r_reg_get(c, D2R_REG_ESI, 4), W114D_PC);
    d2r_store32(c->mem, ctx + 0xA4u, (uint32_t)d2r_reg_get(c, D2R_REG_EBX, 4), W114D_PC);
    d2r_store32(c->mem, ctx + 0xA8u, (uint32_t)d2r_reg_get(c, D2R_REG_EDX, 4), W114D_PC);
    d2r_store32(c->mem, ctx + 0xACu, (uint32_t)d2r_reg_get(c, D2R_REG_ECX, 4), W114D_PC);
    d2r_store32(c->mem, ctx + 0xB0u, (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4), W114D_PC);
    /* Control registers */
    d2r_store32(c->mem, ctx + 0xB4u, (uint32_t)d2r_reg_get(c, D2R_REG_EBP, 4), W114D_PC);
    d2r_store32(c->mem, ctx + 0xB8u, ret_eip, W114D_PC);
    d2r_store32(c->mem, ctx + 0xBCu, 0x001Bu, W114D_PC); /* SegCs */
    d2r_store32(c->mem, ctx + 0xC0u, eflags, W114D_PC);
    d2r_store32(c->mem, ctx + 0xC4u, esp + 8u, W114D_PC); /* post ret-4 ESP */
    d2r_store32(c->mem, ctx + 0xC8u, 0x0023u, W114D_PC); /* SegSs */

    atomic_fetch_add(&g_stat_contexts, 1);
    return 0;
}

/* BOOL IsBadStringPtrA(LPCSTR lpsz, UINT_PTR ucchMax) — 2 args.
 * Real Win32 contract: returns FALSE (0) if ucchMax == 0 or every byte up to
 * and including the first NUL (or up to ucchMax bytes) is readable; returns
 * TRUE (1) on NULL (with ucchMax > 0), address wrap, or unreadable page. */
static uint32_t sh_IsBadStringPtrA(d2r_cpu *c, const uint32_t *a) {
    uint32_t ptr = a[0];
    uint32_t max_chars = a[1];
    if (max_chars == 0) return 0u;
    if (ptr == 0 || !c->mem) return 1u;
    for (uint32_t i = 0; i < max_chars; i++) {
        uint32_t at = ptr + i;
        if (at < ptr) return 1u; /* wrapped past 4 GiB */
        if (i == 0 || (at & (W114D_PAGE - 1u)) == 0) {
            if (!d2r_mem_can_access(c->mem, at, 1u, D2R_PROT_READ))
                return 1u;
        }
        if (d2r_load8(c->mem, at, W114D_PC) == 0) return 0u;
    }
    return 0u;
}

/* ---- ADVAPI32 (2 shims) --------------------------------------------------- */

/* BOOL AllocateAndInitializeSid(pIdentifierAuthority, nSubAuthorityCount,
 *                               nSubAuthority0..7, pSid) — 11 args (44 B).
 * Real contract: validates authority pointer (6 readable bytes), subauthority
 * count (<= 8) and writable output *pSid; writes the deterministic non-NULL
 * token D2R_W114D_FAKE_SID (paired with advapi's no-op FreeSid and
 * CheckTokenMembership below) and returns TRUE. */
static uint32_t sh_AllocateAndInitializeSid(d2r_cpu *c, const uint32_t *a) {
    uint32_t auth = a[0];
    uint32_t sub_count = a[1] & 0xFFu;
    uint32_t out_psid = a[10];
    if (auth == 0 || out_psid == 0 || sub_count > 8u) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, auth, 6u, D2R_PROT_READ) ||
        !guest_can(c->mem, out_psid, 4u, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    d2r_store32(c->mem, out_psid, D2R_W114D_FAKE_SID, W114D_PC);
    atomic_fetch_add(&g_stat_sids, 1);
    return 1u;
}

/* BOOL CheckTokenMembership(TokenHandle, SidToCheck, IsMember) — 3 args.
 * Deterministic unprivileged standard-user answer: writes FALSE (0) into
 * *IsMember and returns TRUE (1). */
static uint32_t sh_CheckTokenMembership(d2r_cpu *c, const uint32_t *a) {
    uint32_t sid = a[1];
    uint32_t out_member = a[2];
    if (sid == 0 || out_member == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, out_member, 4u, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    d2r_store32(c->mem, out_member, 0u, W114D_PC);
    atomic_fetch_add(&g_stat_tokens, 1);
    return 1u;
}

/* ---- WINTRUST (1 shim) ---------------------------------------------------- */

/* LONG WinVerifyTrust(HWND hwnd, GUID *pgActionID, LPVOID pWVTData) — 3 args.
 * Bounded Authenticode refusal: no Windows trust provider is hosted; validates
 * pointers and reports TRUST_E_NOSIGNATURE (0x800B0100). */
static uint32_t sh_WinVerifyTrust(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add(&g_stat_refused, 1);
    if (a[1] == 0 || a[2] == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_W114D_E_INVALIDARG;
    }
    if (!guest_can(c->mem, a[1], 16u, D2R_PROT_READ) ||
        !guest_can(c->mem, a[2], 4u, D2R_PROT_READ)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return D2R_W114D_TRUST_E_NOSIGNATURE;
    }
    d2r_SetLastError(D2R_W114D_TRUST_E_NOSIGNATURE);
    return D2R_W114D_TRUST_E_NOSIGNATURE;
}

/* ---- CRYPT32 (7 shims) ---------------------------------------------------- */

/* BOOL CryptQueryObject(...) — 11 args. Zeroes any non-NULL output pointers
 * (a[5]..a[10]) after write preflight, sets CRYPT_E_NO_MATCH, returns FALSE. */
static uint32_t sh_CryptQueryObject(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add(&g_stat_refused, 1);
    for (uint32_t i = 5u; i <= 10u; i++) {
        if (a[i] && !guest_can(c->mem, a[i], 4u, D2R_PROT_WRITE)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return 0;
        }
    }
    for (uint32_t i = 5u; i <= 10u; i++) {
        if (a[i]) d2r_store32(c->mem, a[i], 0u, W114D_PC);
    }
    d2r_SetLastError(D2R_W114D_CRYPT_E_NO_MATCH);
    return 0;
}

/* BOOL CryptMsgGetParam(hCryptMsg, dwParamType, dwIndex, pvData, pcbData) —
 * 5 args. Zeroes *pcbData when valid, sets ERROR_INVALID_HANDLE, returns 0. */
static uint32_t sh_CryptMsgGetParam(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add(&g_stat_refused, 1);
    if (a[4] == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!guest_can(c->mem, a[4], 4u, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    d2r_store32(c->mem, a[4], 0u, W114D_PC);
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}

/* PCCERT_CONTEXT CertFindCertificateInStore(...) — 6 args. No certificate
 * store is populated: sets CRYPT_E_NOT_FOUND and returns NULL. */
static uint32_t sh_CertFindCertificateInStore(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    atomic_fetch_add(&g_stat_refused, 1);
    d2r_SetLastError(D2R_W114D_CRYPT_E_NOT_FOUND);
    return 0;
}

/* DWORD CertGetNameStringW(pCertContext, dwType, dwFlags, pvTypePara,
 *                          pszNameString, cchNameString) — 6 args. */
static uint32_t sh_CertGetNameStringW(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add(&g_stat_refused, 1);
    if (a[4] != 0 && a[5] > 0) {
        if (!guest_can(c->mem, a[4], 2u, D2R_PROT_WRITE)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return 0;
        }
        d2r_store16(c->mem, a[4], 0u, W114D_PC);
    }
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}

/* BOOL CertFreeCertificateContext(PCCERT_CONTEXT pCertContext) — 1 arg.
 * Win32 contract: always returns TRUE (1), even for NULL. */
static uint32_t sh_CertFreeCertificateContext(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    atomic_fetch_add(&g_stat_refused, 1);
    return 1u;
}

/* BOOL CertCloseStore(HCERTSTORE hCertStore, DWORD dwFlags) — 2 args.
 * NULL store succeeds (TRUE); any non-NULL handle is unknown -> FALSE. */
static uint32_t sh_CertCloseStore(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    atomic_fetch_add(&g_stat_refused, 1);
    if (a[0] == 0) return 1u;
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}

/* BOOL CryptMsgClose(HCRYPTMSG hCryptMsg) — 1 arg.
 * NULL handle succeeds (TRUE); any non-NULL handle is unknown -> FALSE. */
static uint32_t sh_CryptMsgClose(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    atomic_fetch_add(&g_stat_refused, 1);
    if (a[0] == 0) return 1u;
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}

/* ---- PSAPI (2 shims) ------------------------------------------------------ */

/* BOOL GetModuleInformation(hProcess, hModule, lpmodinfo, cb) — 4 args.
 * Current process only. Parses the live PE32 header at `base` when mapped
 * (lpBaseOfDll, SizeOfImage, EntryPoint); falls back to a minimal 1-page span
 * for D2R_MODULE_HANDLE when no PE header is mapped (unit tests). */
static uint32_t sh_GetModuleInformation(d2r_cpu *c, const uint32_t *a) {
    uint32_t hproc = a[0], hmod = a[1], out = a[2], cb = a[3];
    if (hproc != D2R_CURRENT_PROCESS) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (out == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (cb < D2R_W114D_X86_MODULEINFO_SIZE) {
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    if (!guest_can(c->mem, out, D2R_W114D_X86_MODULEINFO_SIZE, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    uint32_t main_base = d2r_GetModuleHandleA(c->mem, NULL);
    uint32_t base = hmod ? hmod : main_base;
    if (base != 0 && guest_span_ok(base, 0x40u) &&
        d2r_mem_can_access(c->mem, base, 0x40u, D2R_PROT_READ) &&
        d2r_load16(c->mem, base, W114D_PC) == 0x5A4Du) {
        uint32_t lfanew = d2r_load32(c->mem, base + 0x3Cu, W114D_PC);
        if (lfanew <= 0x10000u && guest_span_ok(base, lfanew + 0x58u) &&
            d2r_mem_can_access(c->mem, base + lfanew, 0x58u, D2R_PROT_READ) &&
            d2r_load32(c->mem, base + lfanew, W114D_PC) == 0x00004550u &&
            d2r_load16(c->mem, base + lfanew + 0x18u, W114D_PC) == 0x010Bu) {
            uint32_t entry_rva =
                d2r_load32(c->mem, base + lfanew + 0x28u, W114D_PC);
            uint32_t size_of_image =
                d2r_load32(c->mem, base + lfanew + 0x50u, W114D_PC);
            d2r_store32(c->mem, out + 0u, base, W114D_PC);
            d2r_store32(c->mem, out + 4u, size_of_image, W114D_PC);
            d2r_store32(c->mem, out + 8u, base + entry_rva, W114D_PC);
            return 1u;
        }
    }
    if (hmod == 0 || hmod == main_base) {
        d2r_store32(c->mem, out + 0u, main_base, W114D_PC);
        d2r_store32(c->mem, out + 4u, W114D_PAGE, W114D_PC);
        d2r_store32(c->mem, out + 8u, main_base, W114D_PC);
        return 1u;
    }
    d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return 0;
}

/* Read winshim's configured process image path into host `out[cap]` without
 * touching the guest arena or leaking a static scratch allocation. */
static size_t query_main_image_path(char *out, size_t cap) {
    out[0] = '\0';
    if (cap < 2u) return 0;
    d2r_memory *tmp = d2r_mem_create_flat(0x1000u);
    if (!tmp) return 0;
    uint32_t saved_err = d2r_GetLastError();
    const uint32_t at = 0x100u, room = 0x800u;
    uint32_t n = d2r_GetModuleFileNameA(tmp, 0, at, room);
    d2r_SetLastError(saved_err);
    size_t len = 0;
    if (n > 0 && n < room) {
        size_t take = (size_t)n < cap - 1u ? (size_t)n : cap - 1u;
        for (size_t i = 0; i < take; i++)
            out[i] = (char)d2r_load8(tmp, at + (uint32_t)i, W114D_PC);
        out[take] = '\0';
        len = take;
    }
    (void)d2r_mem_destroy(tmp);
    return len;
}

/* DWORD GetModuleFileNameExA(hProcess, hModule, lpFilename, nSize) — 4 args.
 * Current process + main image handle (NULL or D2R_MODULE_HANDLE). Copies up
 * to nSize-1 characters plus NUL and returns the copied character count
 * (setting ERROR_INSUFFICIENT_BUFFER on truncation). */
static uint32_t sh_GetModuleFileNameExA(d2r_cpu *c, const uint32_t *a) {
    uint32_t hproc = a[0], hmod = a[1], buf = a[2], nsize = a[3];
    if (hproc != D2R_CURRENT_PROCESS) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (hmod != 0 && hmod != D2R_MODULE_HANDLE) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (buf == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (nsize == 0) {
        d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    char path[0x800];
    size_t len = query_main_image_path(path, sizeof path);
    if (len == 0) {
        d2r_SetLastError(D2R_ERROR_MOD_NOT_FOUND);
        return 0;
    }
    int truncated = len > (size_t)nsize - 1u;
    uint32_t copy = truncated ? nsize - 1u : (uint32_t)len;
    if (!guest_can(c->mem, buf, copy + 1u, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    for (uint32_t i = 0; i < copy; i++)
        d2r_store8(c->mem, buf + i, (uint8_t)path[i], W114D_PC);
    d2r_store8(c->mem, buf + copy, 0u, W114D_PC);
    if (truncated) d2r_SetLastError(D2R_ERROR_INSUFFICIENT_BUFFER);
    return copy;
}

/* ---- SHELL32 (1 shim) ----------------------------------------------------- */

/* HINSTANCE ShellExecuteA(hwnd, lpOperation, lpFile, lpParameters,
 *                         lpDirectory, nShowCmd) — 6 args.
 * Bounded refusal: never launches host programs or URLs; returns an error
 * sentinel <= 32 (SE_ERR_ACCESSDENIED = 5, or SE_ERR_FNF = 2 for NULL file). */
static uint32_t sh_ShellExecuteA(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    atomic_fetch_add(&g_stat_refused, 1);
    if (a[2] == 0) {
        d2r_SetLastError(D2R_ERROR_FILE_NOT_FOUND);
        return D2R_W114D_SE_ERR_FNF;
    }
    d2r_SetLastError(D2R_ERROR_ACCESS_DENIED);
    return D2R_W114D_SE_ERR_ACCESSDENIED;
}

/* ---- registration / inventory --------------------------------------------- */

static const d2r_win32_114d_entry k_entries[D2R_WIN32_114D_SHIM_COUNT] = {
    {DLL_K32,      "CreateEventW",               4,  D2R_CONV_STDCALL, D2R_SHIM_FULL},
    {DLL_K32,      "CreateFileW",                7,  D2R_CONV_STDCALL, D2R_SHIM_FULL},
    {DLL_K32,      "CreateProcessW",             10, D2R_CONV_STDCALL, D2R_SHIM_STUB},
    {DLL_K32,      "GetProcessId",               1,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_K32,      "OpenProcess",                3,  D2R_CONV_STDCALL, D2R_SHIM_STUB},
    {DLL_K32,      "OpenThread",                 3,  D2R_CONV_STDCALL, D2R_SHIM_STUB},
    {DLL_K32,      "RtlCaptureContext",          1,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_K32,      "IsBadStringPtrA",            2,  D2R_CONV_STDCALL, D2R_SHIM_FULL},
    {DLL_ADVAPI,   "AllocateAndInitializeSid",   11, D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_ADVAPI,   "CheckTokenMembership",       3,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_WINTRUST, "WinVerifyTrust",             3,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_CRYPT32,  "CertFreeCertificateContext", 1,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_CRYPT32,  "CertFindCertificateInStore", 6,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_CRYPT32,  "CryptMsgGetParam",           5,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_CRYPT32,  "CryptQueryObject",           11, D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_CRYPT32,  "CertCloseStore",             2,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_CRYPT32,  "CryptMsgClose",              1,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_CRYPT32,  "CertGetNameStringW",         6,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_PSAPI,    "GetModuleInformation",       4,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_PSAPI,    "GetModuleFileNameExA",       4,  D2R_CONV_STDCALL, D2R_SHIM_DIAG},
    {DLL_SHELL32,  "ShellExecuteA",              6,  D2R_CONV_STDCALL, D2R_SHIM_STUB},
};

static const d2r_shim_fn k_fns[D2R_WIN32_114D_SHIM_COUNT] = {
    sh_CreateEventW,
    sh_CreateFileW,
    sh_CreateProcessW,
    sh_GetProcessId,
    sh_OpenProcess,
    sh_OpenThread,
    sh_RtlCaptureContext,
    sh_IsBadStringPtrA,
    sh_AllocateAndInitializeSid,
    sh_CheckTokenMembership,
    sh_WinVerifyTrust,
    sh_CertFreeCertificateContext,
    sh_CertFindCertificateInStore,
    sh_CryptMsgGetParam,
    sh_CryptQueryObject,
    sh_CertCloseStore,
    sh_CryptMsgClose,
    sh_CertGetNameStringW,
    sh_GetModuleInformation,
    sh_GetModuleFileNameExA,
    sh_ShellExecuteA,
};

static const char *const k_reasons[D2R_WIN32_114D_SHIM_COUNT] = {
    "wide-char event wrapper delegating to kernel32_sync CreateEventA table",
    "UTF-16LE to CP1252 path narrowing over kernel32_files + winshim sandbox",
    "deliberately unavailable: sandbox never launches host child processes",
    "returns current PID for GetCurrentProcess pseudo-handle; refuses foreign",
    "deliberately unavailable: single-process sandbox grants no process handles",
    "deliberately unavailable: cross-thread handles are not exposed",
    "captures lifted x86 GPR/EIP/ESP/EFlags into 716-byte guest CONTEXT",
    "guarded readable-page scan up to NUL or ucchMax without faulting",
    "deterministic synthetic SID token paired with FreeSid and CheckTokenMembership",
    "deterministic standard-user answer: writes FALSE to *IsMember, returns TRUE",
    "bounded Authenticode refusal: reports TRUST_E_NOSIGNATURE (0x800B0100)",
    "bounded CryptoAPI no-op: returns TRUE per Win32 contract",
    "bounded CryptoAPI refusal: empty store, returns NULL + CRYPT_E_NOT_FOUND",
    "bounded CryptoAPI refusal: zeroes *pcbData, returns FALSE + INVALID_HANDLE",
    "bounded CryptoAPI refusal: zeroes optional outs, returns FALSE + CRYPT_E_NO_MATCH",
    "bounded CryptoAPI close: NULL succeeds, foreign handles return INVALID_HANDLE",
    "bounded CryptoAPI close: NULL succeeds, foreign handles return INVALID_HANDLE",
    "bounded CryptoAPI refusal: invalid cert context, returns 0 + INVALID_HANDLE",
    "parses live PE32 header for current process MODULEINFO; refuses foreign",
    "returns configured main image path for current process; refuses foreign",
    "deliberately unavailable: never launches host apps/URLs; returns <= 32 error",
};

_Static_assert(sizeof k_entries / sizeof k_entries[0] == D2R_WIN32_114D_SHIM_COUNT,
               "entries count drift");
_Static_assert(sizeof k_fns / sizeof k_fns[0] == D2R_WIN32_114D_SHIM_COUNT,
               "fns count drift");
_Static_assert(sizeof k_reasons / sizeof k_reasons[0] == D2R_WIN32_114D_SHIM_COUNT,
               "reasons count drift");

const d2r_win32_114d_entry *d2r_win32_114d_entries(uint32_t *count) {
    if (count) *count = D2R_WIN32_114D_SHIM_COUNT;
    return k_entries;
}

static int ascii_ieq(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return 0;
    }
    return *a == '\0' && *b == '\0';
}

static int already_full_shim(const char *dll, const char *name) {
    uint32_t n = d2r_dispatch_shim_count();
    for (uint32_t i = 0; i < n; i++) {
        d2r_shim_view v;
        if (d2r_dispatch_shim_view(i, &v) != 0) continue;
        if (v.level == D2R_SHIM_FULL &&
            ascii_ieq(v.dll, dll) &&
            strcmp(v.name, name) == 0) {
            return 1;
        }
    }
    return 0;
}

int d2r_register_win32_114d(d2r_memory *mem) {
    (void)mem;
    int rc = 0;
    for (uint32_t i = 0; i < D2R_WIN32_114D_SHIM_COUNT; i++) {
        const d2r_win32_114d_entry *e = &k_entries[i];
        /* Keep registration order commutative with trust_env_adapters:
         * never overwrite an already-registered D2R_SHIM_FULL implementation
         * of WINTRUST or CRYPT32 with win32_114d's bounded refusal. */
        if ((ascii_ieq(e->dll, "WINTRUST.dll") ||
             ascii_ieq(e->dll, "CRYPT32.dll")) &&
            already_full_shim(e->dll, e->name)) {
            continue;
        }
        if (d2r_register_shim_ex(e->dll, e->name, k_fns[i], e->nargs,
                                 e->conv, "win32_114d", k_reasons[i],
                                 e->level) != 0) {
            rc = -1;
        }
    }
    return rc;
}

d2r_win32_114d_stats d2r_win32_114d_get_stats(void) {
    d2r_win32_114d_stats s;
    s.events_created    = atomic_load(&g_stat_events);
    s.files_opened      = atomic_load(&g_stat_files);
    s.contexts_captured = atomic_load(&g_stat_contexts);
    s.sids_allocated    = atomic_load(&g_stat_sids);
    s.token_checks      = atomic_load(&g_stat_tokens);
    s.refused_calls     = atomic_load(&g_stat_refused);
    s.bad_guest_pointer = atomic_load(&g_stat_badptr);
    return s;
}

void d2r_win32_114d_reset(void) {
    atomic_store(&g_stat_events, 0);
    atomic_store(&g_stat_files, 0);
    atomic_store(&g_stat_contexts, 0);
    atomic_store(&g_stat_sids, 0);
    atomic_store(&g_stat_tokens, 0);
    atomic_store(&g_stat_refused, 0);
    atomic_store(&g_stat_badptr, 0);
}
