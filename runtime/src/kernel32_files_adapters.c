/* d2r/kernel32_files_adapters.c — guest-ABI import bodies for the KERNEL32
 * file / enumeration / current-directory surface. See
 * include/d2r/kernel32_files_adapters.h and
 * docs/reversing/adapters/KERNEL32_FILES.md.
 *
 * Every adapter is a d2r_shim_fn: `a[i]` is the i-th guest stack dword.
 * Guest output ranges are preflighted for write access before host I/O
 * (failures are ERROR_NOACCESS); guarded stores remain the final check.
 * Mapping/protection changes must be serialized through the actual access.
 * Socket OVERLAPPED buffer/status lifetime remains owned by winshim.
 *
 * GetModuleFileNameA is NOT registered here: the misc lane owns that import
 * and implements the documented truncation contract (see MISC.md).
 *
 * Link note: CloseHandle cooperates with the sync lane through
 * d2r_kernel32_sync_close_handle(), a strong undefined reference. Combined
 * builds link kernel32_sync_adapters.c; a standalone build of this lane must
 * supply the symbol itself (tests/claude_wave4/kernel32_files_test.c defines
 * a not-owned stub returning -1 so only the fallback path runs there). */
#include "d2r/kernel32_files_adapters.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_sync_adapters.h" /* d2r_kernel32_sync_close_handle */
#include "d2r/winshim.h"

#define K32F_DLL "KERNEL32.dll"
#define PAGE     0x1000u

static pthread_mutex_t g_cwd_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_cwd[D2R_K32F_MAX_PATH] = "C:\\";

static _Atomic uint32_t g_overlapped_rejected;
static _Atomic uint32_t g_bad_pointer;
static atomic_flag g_ov_logged_read = ATOMIC_FLAG_INIT;
static atomic_flag g_ov_logged_write = ATOMIC_FLAG_INIT;
static _Atomic(d2r_close_handle_hook_fn) g_close_fallback;

/* ---- guest memory helpers ------------------------------------------------ */

/* Return address of the import call: diagnostics PC for guarded stores. */
static uint32_t caller_pc(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    const uint8_t *p = d2r_mem_host_ptr(c->mem, esp, 4);
    return p ? (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
                   (uint32_t)p[3] << 24
             : 0xFFFFFFFCu;
}

static int guest_ok(d2r_memory *mem, uint32_t addr, uint32_t len, int prot) {
    if (addr == 0 || !d2r_mem_can_access(mem, addr, len, prot)) {
        atomic_fetch_add(&g_bad_pointer, 1);
        return 0;
    }
    return 1;
}

/* Copy a guest LPCSTR into out[D2R_K32F_MAX_PATH]. Returns 0, or the Win32
 * error: NULL -> INVALID_PARAMETER, unreadable byte -> NOACCESS, no NUL
 * within MAX_PATH -> FILENAME_EXCED_RANGE. Pages are checked once each. */
static uint32_t copy_guest_str(d2r_memory *mem, uint32_t addr, char *out) {
    if (addr == 0) return D2R_ERROR_INVALID_PARAMETER;
    const char *p = NULL;
    for (uint32_t i = 0; i < D2R_K32F_MAX_PATH; i++) {
        uint32_t a = addr + i;
        if (a < addr) break; /* wrapped past 4 GiB */
        if (!p || (a & (PAGE - 1u)) == 0) {
            p = d2r_mem_host_ptr(mem, a, 1); /* revalidate per page */
            if (!p) {
                atomic_fetch_add(&g_bad_pointer, 1);
                return D2R_ERROR_NOACCESS;
            }
        } else {
            p++;
        }
        out[i] = *p;
        if (out[i] == '\0') return 0;
    }
    out[0] = '\0';
    return D2R_ERROR_FILENAME_EXCED_RANGE;
}

static void put32(d2r_cpu *c, uint32_t addr, uint32_t v) {
    d2r_store32(c->mem, addr, v, caller_pc(c));
}

/* ---- current directory + path canonicalization ---------------------------- */

static int is_sep(char ch) { return ch == '\\' || ch == '/'; }
static int is_drive(const char *s) {
    return ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) &&
           s[1] == ':';
}

/* Join `rel` (component list) onto `base` ("X:\..." already canonical) and
 * canonicalize. */
static uint32_t canon(const char *base, const char *rel, char *out,
                      uint32_t cap) {
    char buf[2 * D2R_K32F_MAX_PATH + 4];
    size_t o = 0;
    buf[o++] = base[0];
    buf[o++] = ':';
    size_t root_len = o; /* "X:" */
    for (int pass = 0; pass < 2; pass++) {
        const char *p = pass == 0 ? base + 2 : rel;
        while (*p) {
            while (is_sep(*p)) p++;
            if (!*p) break;
            const char *start = p;
            while (*p && !is_sep(*p)) p++;
            size_t len = (size_t)(p - start);
            if (len == 1 && start[0] == '.') continue;
            if (len == 2 && start[0] == '.' && start[1] == '.') {
                while (o > root_len && buf[o - 1] != '\\') o--;
                if (o > root_len) o--; /* drop the separator too */
                continue;
            }
            if (o + 1 + len >= sizeof buf) return D2R_ERROR_FILENAME_EXCED_RANGE;
            buf[o++] = '\\';
            memcpy(buf + o, start, len);
            o += len;
        }
    }
    if (o == root_len) buf[o++] = '\\'; /* drive root keeps its separator */
    if (o + 1 > cap || o + 1 > D2R_K32F_MAX_PATH)
        return D2R_ERROR_FILENAME_EXCED_RANGE;
    memcpy(out, buf, o);
    out[o] = '\0';
    return 0;
}

uint32_t d2r_kernel32_files_full_path(const char *in, char *out,
                                      uint32_t cap) {
    if (!in || !out || cap == 0) return D2R_ERROR_INVALID_PARAMETER;
    if (!in[0]) return D2R_ERROR_PATH_NOT_FOUND;
    if (is_sep(in[0]) && is_sep(in[1])) /* UNC / device namespace */
        return D2R_ERROR_INVALID_PARAMETER;
    char cwd[D2R_K32F_MAX_PATH];
    pthread_mutex_lock(&g_cwd_mu);
    memcpy(cwd, g_cwd, sizeof cwd);
    pthread_mutex_unlock(&g_cwd_mu);
    if (is_drive(in)) {
        if (is_sep(in[2])) { /* "X:\abs" */
            char root[4] = {in[0], ':', '\\', '\0'};
            return canon(root, in + 2, out, cap);
        }
        return canon(cwd, in + 2, out, cap); /* "X:rel": current directory */
    }
    if (is_sep(in[0])) { /* "\abs" on the current drive */
        char root[4] = {cwd[0], ':', '\\', '\0'};
        return canon(root, in, out, cap);
    }
    return canon(cwd, in, out, cap);
}

int d2r_kernel32_files_set_current_directory(const char *win32_path) {
    if (!win32_path || !is_drive(win32_path) || !is_sep(win32_path[2]))
        return -1;
    char full[D2R_K32F_MAX_PATH];
    char root[4] = {win32_path[0], ':', '\\', '\0'};
    if (canon(root, win32_path + 2, full, sizeof full) != 0) return -1;
    pthread_mutex_lock(&g_cwd_mu);
    memcpy(g_cwd, full, sizeof g_cwd);
    pthread_mutex_unlock(&g_cwd_mu);
    return 0;
}

void d2r_kernel32_files_get_current_directory(char *out, uint32_t cap) {
    if (!out || cap == 0) return;
    pthread_mutex_lock(&g_cwd_mu);
    snprintf(out, cap, "%s", g_cwd);
    pthread_mutex_unlock(&g_cwd_mu);
}

/* Guest LPCSTR -> canonical full guest path. 0 or Win32 error. */
static uint32_t guest_path(d2r_cpu *c, uint32_t addr, char *full) {
    char raw[D2R_K32F_MAX_PATH];
    uint32_t err = copy_guest_str(c->mem, addr, raw);
    if (err) return err;
    return d2r_kernel32_files_full_path(raw, full, D2R_K32F_MAX_PATH);
}

/* ---- adapters ------------------------------------------------------------- */

/* CreateFileA(lpFileName, dwDesiredAccess, dwShareMode,
 *             lpSecurityAttributes, dwCreationDisposition,
 *             dwFlagsAndAttributes, hTemplateFile) */
static uint32_t k32_CreateFileA(d2r_cpu *c, const uint32_t *a) {
    char full[D2R_K32F_MAX_PATH];
    uint32_t err = guest_path(c, a[0], full);
    if (err) {
        d2r_SetLastError(err);
        return D2R_INVALID_HANDLE;
    }
    /* lpSecurityAttributes (a[3]) and hTemplateFile (a[6]) carry nothing
     * the host file layer can honor; see KERNEL32_FILES.md. */
    return d2r_CreateFileA(full, a[1], a[2], a[4], a[5]);
}

static void overlapped_reject(atomic_flag *logged, const char *api,
                              uint32_t ov) {
    atomic_fetch_add(&g_overlapped_rejected, 1);
    if (!atomic_flag_test_and_set(logged))
        fprintf(stderr, "d2r kernel32: %s with lpOverlapped=0x%08x is not "
                "supported (ERROR_NOT_SUPPORTED)\n", api, ov);
    d2r_SetLastError(D2R_ERROR_NOT_SUPPORTED);
}

/* lpOverlapped != NULL. Socket handles (the TCP/IP game server's client
 * connections) go to winshim's completion engine: FALSE + ERROR_IO_PENDING,
 * completion through OVERLAPPED/hEvent/port. Anything else keeps the
 * explicit ERROR_NOT_SUPPORTED rejection. */
static uint32_t overlapped_io(d2r_cpu *c, uint32_t h, int write, uint32_t buf,
                              uint32_t n, uint32_t ov) {
    uint32_t err = d2r_overlapped_start(c->mem, h, write, buf, n, ov);
    if (err == D2R_ERROR_NOT_SUPPORTED_IO) {
        overlapped_reject(write ? &g_ov_logged_write : &g_ov_logged_read,
                          write ? "WriteFile" : "ReadFile", ov);
        return 0;
    }
    if (err == D2R_ERROR_INVALID_PARAMETER) {
        atomic_fetch_add(&g_bad_pointer, 1);
        err = D2R_ERROR_NOACCESS;
    }
    d2r_SetLastError(err);
    return 0;
}

/* ReadFile(hFile, lpBuffer, nNumberOfBytesToRead, lpNumberOfBytesRead,
 *          lpOverlapped) */
static uint32_t k32_ReadFile(d2r_cpu *c, const uint32_t *a) {
    uint32_t h = a[0], buf = a[1], n = a[2], pread = a[3], ov = a[4];
    if (pread) {
        if (!guest_ok(c->mem, pread, 4, D2R_PROT_WRITE)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return 0;
        }
        put32(c, pread, 0); /* Win32 zeroes the count first */
    }
    if (ov) return overlapped_io(c, h, 0, buf, n, ov);
    if (d2r_GetFileType(h) != D2R_FILE_TYPE_DISK) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    if (n && !guest_ok(c->mem, buf, n, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    uint8_t *bounce = malloc(n ? n : 1u);
    if (!bounce) {
        d2r_SetLastError(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    uint32_t got = 0;
    int ok = d2r_ReadFile(h, bounce, n, &got);
    if (got) d2r_mem_write_proto_seed(c->mem, buf, bounce, got, caller_pc(c));
    free(bounce);
    if (pread) put32(c, pread, got);
    return ok ? 1u : 0u;
}

/* WriteFile(hFile, lpBuffer, nNumberOfBytesToWrite, lpNumberOfBytesWritten,
 *           lpOverlapped) */
static uint32_t k32_WriteFile(d2r_cpu *c, const uint32_t *a) {
    uint32_t h = a[0], buf = a[1], n = a[2], pwritten = a[3], ov = a[4];
    if (pwritten) {
        if (!guest_ok(c->mem, pwritten, 4, D2R_PROT_WRITE)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return 0;
        }
        put32(c, pwritten, 0);
    }
    if (ov) return overlapped_io(c, h, 1, buf, n, ov);
    if (d2r_GetFileType(h) != D2R_FILE_TYPE_DISK) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0;
    }
    const void *src = NULL;
    if (n) {
        if (!guest_ok(c->mem, buf, n, D2R_PROT_READ)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return 0;
        }
        src = d2r_mem_host_ptr(c->mem, buf, n);
    }
    uint32_t put = 0;
    int ok = d2r_WriteFile(h, src, n, &put);
    if (pwritten) put32(c, pwritten, put);
    return ok ? 1u : 0u;
}

/* SetFilePointer(hFile, lDistanceToMove, lpDistanceToMoveHigh,
 *                dwMoveMethod). With lpDistanceToMoveHigh the distance is
 * the signed 64-bit value high:low (low is the UNSIGNED low half); without
 * it, lDistanceToMove is a signed 32-bit distance. */
static uint32_t k32_SetFilePointer(d2r_cpu *c, const uint32_t *a) {
    uint32_t h = a[0], lo = a[1], phi = a[2], method = a[3];
    if (d2r_GetFileType(h) != D2R_FILE_TYPE_DISK) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return D2R_INVALID_SET_FILE_POINTER;
    }
    if (method > D2R_FILE_END) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_SET_FILE_POINTER;
    }
    int64_t dist;
    if (phi) {
        if (!guest_ok(c->mem, phi, 4, D2R_PROT_READ | D2R_PROT_WRITE)) {
            d2r_SetLastError(D2R_ERROR_NOACCESS);
            return D2R_INVALID_SET_FILE_POINTER;
        }
        uint32_t hi = d2r_load32(c->mem, phi, caller_pc(c));
        dist = (int64_t)(int32_t)hi * INT64_C(4294967296) + lo;
    } else {
        dist = (int64_t)(int32_t)lo;
    }
    int64_t base = 0;
    uint32_t saved_error = d2r_GetLastError();
    if (method == D2R_FILE_CURRENT) {
        d2r_SetLastError(D2R_ERROR_SUCCESS);
        uint32_t pos = d2r_SetFilePointer(h, 0, NULL, D2R_FILE_CURRENT);
        if (pos == D2R_INVALID_SET_FILE_POINTER && d2r_GetLastError())
            return D2R_INVALID_SET_FILE_POINTER;
        /* The raw API currently exposes only the low position DWORD. */
        base = pos;
    } else if (method == D2R_FILE_END) {
        uint32_t size_hi = 0;
        d2r_SetLastError(D2R_ERROR_SUCCESS);
        uint32_t size_lo = d2r_GetFileSize(h, &size_hi);
        if (size_lo == UINT32_MAX && d2r_GetLastError())
            return D2R_INVALID_SET_FILE_POINTER;
        if (size_hi > INT32_MAX) {
            d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
            return D2R_INVALID_SET_FILE_POINTER;
        }
        base = (int64_t)size_hi * INT64_C(4294967296) + size_lo;
    }
    /* base is nonnegative: only the positive sum can overflow. Do not
     * negate dist (which may be INT64_MIN), or add before checking. */
    if (dist > INT64_MAX - base) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_SET_FILE_POINTER;
    }
    int64_t target = base + dist;
    if (target < 0) {
        d2r_SetLastError(D2R_ERROR_NEGATIVE_SEEK);
        return D2R_INVALID_SET_FILE_POINTER;
    }
    if (target > (int64_t)0xFFFFFFFFu) { /* >= 4 GiB: unsupported */
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_SET_FILE_POINTER;
    }
    /* winshim adds the low half SIGNED: pick hi so (int32)lo + hi<<32 is
     * exactly target */
    int32_t seek_lo = (int32_t)(uint32_t)target;
    int32_t seek_hi = (int32_t)((target - (int64_t)seek_lo) >> 32);
    d2r_SetLastError(D2R_ERROR_SUCCESS);
    uint32_t pos = d2r_SetFilePointer(h, seek_lo, &seek_hi, D2R_FILE_BEGIN);
    if (pos == D2R_INVALID_SET_FILE_POINTER && d2r_GetLastError())
        return D2R_INVALID_SET_FILE_POINTER;
    if (pos != (uint32_t)target) {
        d2r_SetLastError(D2R_ERROR_INVALID_PARAMETER);
        return D2R_INVALID_SET_FILE_POINTER;
    }
    if (phi) put32(c, phi, 0); /* high dword of a < 4 GiB position */
    d2r_SetLastError(pos == D2R_INVALID_SET_FILE_POINTER
                        ? D2R_ERROR_SUCCESS : saved_error);
    return pos;
}

/* GetFileSize(hFile, lpFileSizeHigh) */
static uint32_t k32_GetFileSize(d2r_cpu *c, const uint32_t *a) {
    uint32_t h = a[0], phigh = a[1];
    if (phigh && !guest_ok(c->mem, phigh, 4, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0xFFFFFFFFu;
    }
    if (d2r_GetFileType(h) != D2R_FILE_TYPE_DISK) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0xFFFFFFFFu;
    }
    uint32_t hi = 0;
    uint32_t saved_error = d2r_GetLastError();
    d2r_SetLastError(D2R_ERROR_SUCCESS);
    uint32_t size = d2r_GetFileSize(h, &hi);
    if (size == UINT32_MAX && d2r_GetLastError()) return UINT32_MAX;
    if (phigh) put32(c, phigh, hi);
    d2r_SetLastError(size == UINT32_MAX ? D2R_ERROR_SUCCESS : saved_error);
    return size;
}

/* GetFileType(hFile) */
static uint32_t k32_GetFileType(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t t = d2r_GetFileType(a[0]);
    if (t == D2R_FILE_TYPE_UNKNOWN) d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
    return t;
}

/* FlushFileBuffers(hFile) */
static uint32_t k32_FlushFileBuffers(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_FlushFileBuffers(a[0]) ? 1u : 0u;
}

/* CloseHandle(hObject): sync-lane event handles are closed there first
 * (d2r_kernel32_sync_close_handle: 1 = closed, -1 = not a sync handle, 0 =
 * reserved for a failing close). Thread, search and file handles fall back
 * to winshim's universal d2r_CloseHandle, which fails unknown handles with
 * ERROR_INVALID_HANDLE instead of pretending success. Neither path touches
 * LastError on success, matching Win32 (undefined, i.e. preserved). The only
 * registration of this import. */
static uint32_t k32_CloseHandle(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    int rc = d2r_kernel32_sync_close_handle(a[0]);
    if (rc == 1) return 1u;
    if (rc == 0) {
        d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
        return 0u;
    }
    d2r_close_handle_hook_fn fb =
        atomic_load_explicit(&g_close_fallback, memory_order_acquire);
    if (fb) {
        rc = fb(a[0]);
        if (rc == 1) return 1u;
        if (rc == 0) {
            d2r_SetLastError(D2R_ERROR_INVALID_HANDLE);
            return 0u;
        }
    }
    return d2r_CloseHandle(a[0]) ? 1u : 0u;
}

/* FindFirstFileA(lpFileName, lpFindFileData) */
static uint32_t k32_FindFirstFileA(d2r_cpu *c, const uint32_t *a) {
    char full[D2R_K32F_MAX_PATH];
    uint32_t err = guest_path(c, a[0], full);
    if (!err && !guest_ok(c->mem, a[1], D2R_FIND_DATA_SIZE, D2R_PROT_WRITE))
        err = D2R_ERROR_NOACCESS;
    if (err) {
        d2r_SetLastError(err);
        return D2R_INVALID_HANDLE;
    }
    return d2r_FindFirstFileA(c->mem, full, a[1]);
}

/* FindNextFileA(hFindFile, lpFindFileData) */
static uint32_t k32_FindNextFileA(d2r_cpu *c, const uint32_t *a) {
    if (!guest_ok(c->mem, a[1], D2R_FIND_DATA_SIZE, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    return d2r_FindNextFileA(c->mem, a[0], a[1]) ? 1u : 0u;
}

/* FindClose(hFindFile) */
static uint32_t k32_FindClose(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_FindClose(a[0]) ? 1u : 0u;
}

/* GetFileAttributesA(lpFileName) */
static uint32_t k32_GetFileAttributesA(d2r_cpu *c, const uint32_t *a) {
    char full[D2R_K32F_MAX_PATH];
    uint32_t err = guest_path(c, a[0], full);
    if (err) {
        d2r_SetLastError(err);
        return D2R_INVALID_FILE_ATTRIBUTES;
    }
    return d2r_GetFileAttributesA(full);
}

/* GetCurrentDirectoryA(nBufferLength, lpBuffer): chars written (no NUL)
 * when it fits, else the required size INCLUDING the NUL, buffer
 * untouched. */
static uint32_t k32_GetCurrentDirectoryA(d2r_cpu *c, const uint32_t *a) {
    char cwd[D2R_K32F_MAX_PATH];
    d2r_kernel32_files_get_current_directory(cwd, sizeof cwd);
    uint32_t len = (uint32_t)strlen(cwd);
    if (a[0] <= len) return len + 1u;
    if (!guest_ok(c->mem, a[1], len + 1u, D2R_PROT_WRITE)) {
        d2r_SetLastError(D2R_ERROR_NOACCESS);
        return 0;
    }
    d2r_mem_write_proto_seed(c->mem, a[1], cwd, len + 1u, caller_pc(c));
    return len;
}

/* SetCurrentDirectoryA(lpPathName) */
static uint32_t k32_SetCurrentDirectoryA(d2r_cpu *c, const uint32_t *a) {
    char full[D2R_K32F_MAX_PATH];
    uint32_t err = guest_path(c, a[0], full);
    if (err) {
        d2r_SetLastError(err);
        return 0;
    }
    uint32_t attr = d2r_GetFileAttributesA(full); /* sets FILE_NOT_FOUND */
    if (attr == D2R_INVALID_FILE_ATTRIBUTES) return 0;
    if (!(attr & D2R_FILE_ATTRIBUTE_DIRECTORY)) {
        d2r_SetLastError(D2R_ERROR_DIRECTORY);
        return 0;
    }
    pthread_mutex_lock(&g_cwd_mu);
    memcpy(g_cwd, full, sizeof g_cwd);
    pthread_mutex_unlock(&g_cwd_mu);
    return 1;
}

/* ---- registration ---------------------------------------------------------- */

typedef struct k32f_entry {
    d2r_k32f_binding b;
    d2r_shim_fn      fn;
} k32f_entry;

static const k32f_entry k_entries[] = {
    {{"CreateFileA", 7}, k32_CreateFileA},
    {{"ReadFile", 5}, k32_ReadFile},
    {{"WriteFile", 5}, k32_WriteFile},
    {{"SetFilePointer", 4}, k32_SetFilePointer},
    {{"GetFileSize", 2}, k32_GetFileSize},
    {{"GetFileType", 1}, k32_GetFileType},
    {{"FlushFileBuffers", 1}, k32_FlushFileBuffers},
    {{"CloseHandle", 1}, k32_CloseHandle},
    {{"FindFirstFileA", 2}, k32_FindFirstFileA},
    {{"FindNextFileA", 2}, k32_FindNextFileA},
    {{"FindClose", 1}, k32_FindClose},
    {{"GetFileAttributesA", 1}, k32_GetFileAttributesA},
    {{"GetCurrentDirectoryA", 2}, k32_GetCurrentDirectoryA},
    {{"SetCurrentDirectoryA", 1}, k32_SetCurrentDirectoryA},
};
#define K32F_COUNT ((uint32_t)(sizeof k_entries / sizeof k_entries[0]))

static d2r_k32f_binding g_bindings[K32F_COUNT];

const d2r_k32f_binding *d2r_kernel32_files_bindings(uint32_t *count) {
    for (uint32_t i = 0; i < K32F_COUNT; i++) g_bindings[i] = k_entries[i].b;
    if (count) *count = K32F_COUNT;
    return g_bindings;
}

int d2r_register_kernel32_files(void) {
    int rc = 0;
    for (uint32_t i = 0; i < K32F_COUNT; i++)
        if (d2r_register_shim_ex(K32F_DLL, k_entries[i].b.name,
                                 k_entries[i].fn, k_entries[i].b.nargs,
                                 D2R_CONV_STDCALL, "kernel32_files",
                                 "guest file/enumeration I/O on the sandbox "
                                 "root: bounded guest-string copies, guarded "
                                 "arena stores, the winshim file table",
                                 D2R_SHIM_FULL) != 0)
            rc = -1;
    return rc;
}

d2r_k32f_stats d2r_kernel32_files_stats(void) {
    d2r_k32f_stats s = {atomic_load(&g_overlapped_rejected),
                        atomic_load(&g_bad_pointer)};
    return s;
}

void d2r_kernel32_files_set_close_fallback(d2r_close_handle_hook_fn fn) {
    atomic_store_explicit(&g_close_fallback, fn, memory_order_release);
}

void d2r_kernel32_files_reset(void) {
    pthread_mutex_lock(&g_cwd_mu);
    snprintf(g_cwd, sizeof g_cwd, "C:\\");
    pthread_mutex_unlock(&g_cwd_mu);
    atomic_store_explicit(&g_close_fallback, NULL, memory_order_release);
    atomic_store(&g_overlapped_rejected, 0);
    atomic_store(&g_bad_pointer, 0);
    atomic_flag_clear(&g_ov_logged_read);
    atomic_flag_clear(&g_ov_logged_write);
}
