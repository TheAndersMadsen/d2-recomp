/* tests/w93/win32_114d_adapters_test.c — unit and real-dispatcher contract
 * tests for all 21 Win32 imports registered by runtime/src/win32_114d_adapters.c.
 *
 * Builds a minimal authored PE32 image containing IAT imports for every
 * win32_114d entry plus the cooperating sync/files/advapi imports, installs
 * exact x86 stdcall import contracts matching metadata/win32-import-contracts.json,
 * and exercises every shim through d2r_call_guest() so argument marshaling,
 * callee stack cleanup (ESP balance), guarded guest memory validation, wide-char
 * interop, and refusal semantics are all verified end-to-end.
 *
 * Usage: win32_114d_adapters_test [sandbox_dir]
 */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/address_space.h"
#include "d2r/advapi_adapters.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/kernel32_files_adapters.h"
#include "d2r/kernel32_sync_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/win32_114d_adapters.h"
#include "d2r/winshim.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures;
static int g_traps;

#define CHECK(cond) do {                                                    \
    if (!(cond)) {                                                          \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
        g_failures++;                                                       \
    }                                                                       \
} while (0)

static void test_cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    g_traps++;
    fprintf(stderr, "UNEXPECTED CPU TRAP pc=0x%08x: %s\n", pc, what);
}

static void test_mem_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    g_traps++;
    fprintf(stderr, "UNEXPECTED MEM TRAP addr=0x%08x pc=0x%08x: %s\n",
            info->addr, info->pc, info->what);
}

/* ---- synthetic PE32 image with all test imports --------------------------- */

#define IMG_BASE        0x00400000u
#define IMG_SIZE        0x00004000u
#define IMG_ENTRY_RVA   0x00001000u
#define RDATA_RVA       0x00002000u
#define RDATA_RAW       0x00000400u
#define RDATA_SIZE      0x00001800u
#define PE_FILE_SIZE    (RDATA_RAW + RDATA_SIZE)

typedef struct dll_spec {
    const char        *dll;
    const char *const *names;
    uint32_t           count;
} dll_spec;

static const char *const k_k32_names[] = {
    "CreateEventW",
    "CreateFileW",
    "CreateProcessW",
    "GetProcessId",
    "OpenProcess",
    "OpenThread",
    "RtlCaptureContext",
    "IsBadStringPtrA",
    /* cooperating imports from kernel32_sync / kernel32_files */
    "CreateEventA",
    "OpenEventA",
    "SetEvent",
    "ResetEvent",
    "WaitForSingleObject",
    "WriteFile",
    "ReadFile",
    "CloseHandle",
};

static const char *const k_advapi_names[] = {
    "AllocateAndInitializeSid",
    "CheckTokenMembership",
    "FreeSid",
};

static const char *const k_wintrust_names[] = {
    "WinVerifyTrust",
};

static const char *const k_crypt32_names[] = {
    "CertFreeCertificateContext",
    "CertFindCertificateInStore",
    "CryptMsgGetParam",
    "CryptQueryObject",
    "CertCloseStore",
    "CryptMsgClose",
    "CertGetNameStringW",
};

static const char *const k_psapi_names[] = {
    "GetModuleInformation",
    "GetModuleFileNameExA",
};

static const char *const k_shell32_names[] = {
    "ShellExecuteA",
};

static const dll_spec k_dlls[] = {
    {"KERNEL32.dll", k_k32_names,      (uint32_t)(sizeof k_k32_names / sizeof k_k32_names[0])},
    {"ADVAPI32.dll", k_advapi_names,   (uint32_t)(sizeof k_advapi_names / sizeof k_advapi_names[0])},
    {"WINTRUST.dll", k_wintrust_names, (uint32_t)(sizeof k_wintrust_names / sizeof k_wintrust_names[0])},
    {"CRYPT32.dll",  k_crypt32_names,  (uint32_t)(sizeof k_crypt32_names / sizeof k_crypt32_names[0])},
    {"PSAPI.dll",    k_psapi_names,    (uint32_t)(sizeof k_psapi_names / sizeof k_psapi_names[0])},
    {"SHELL32.dll",  k_shell32_names,  (uint32_t)(sizeof k_shell32_names / sizeof k_shell32_names[0])},
};
#define NUM_DLLS ((uint32_t)(sizeof k_dlls / sizeof k_dlls[0]))

static void put16(uint8_t *b, uint32_t off, uint16_t v) {
    b[off] = (uint8_t)v;
    b[off + 1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *b, uint32_t off, uint32_t v) {
    b[off]     = (uint8_t)v;
    b[off + 1] = (uint8_t)(v >> 8);
    b[off + 2] = (uint8_t)(v >> 16);
    b[off + 3] = (uint8_t)(v >> 24);
}

/* Build an authored PE32 binary containing one .text and one .rdata section
 * with import descriptors for every DLL/symbol in k_dlls[]. */
static void build_synthetic_pe(uint8_t out[PE_FILE_SIZE]) {
    memset(out, 0, PE_FILE_SIZE);
    out[0] = 'M';
    out[1] = 'Z';
    put32(out, 0x3Cu, 0x80u); /* e_lfanew */
    out[0x80] = 'P';
    out[0x81] = 'E';
    put16(out, 0x84u, 0x014Cu); /* IMAGE_FILE_MACHINE_I386 */
    put16(out, 0x86u, 2u);      /* NumberOfSections */
    put16(out, 0x94u, 224u);    /* SizeOfOptionalHeader */
    put16(out, 0x96u, 0x0102u); /* Characteristics */

    uint32_t opt = 0x98u;
    put16(out, opt + 0u,  0x010Bu);      /* PE32 magic */
    put32(out, opt + 16u, IMG_ENTRY_RVA);/* AddressOfEntryPoint */
    put32(out, opt + 28u, IMG_BASE);     /* ImageBase */
    put32(out, opt + 32u, 0x1000u);      /* SectionAlignment */
    put32(out, opt + 36u, 0x0200u);      /* FileAlignment */
    put32(out, opt + 56u, IMG_SIZE);     /* SizeOfImage */
    put32(out, opt + 60u, 0x0200u);      /* SizeOfHeaders */
    put32(out, opt + 92u, 16u);          /* NumberOfRvaAndSizes */

    /* Import directory at start of .rdata */
    uint32_t desc_bytes = (NUM_DLLS + 1u) * 20u;
    put32(out, opt + 96u + 8u,  RDATA_RVA);
    put32(out, opt + 96u + 12u, desc_bytes);

    /* Section 0: .text (RVA 0x1000, raw 0x200, size 0x200) */
    uint32_t sec0 = opt + 224u;
    memcpy(out + sec0, ".text", 5);
    put32(out, sec0 + 8u,  0x0200u);
    put32(out, sec0 + 12u, 0x1000u);
    put32(out, sec0 + 16u, 0x0200u);
    put32(out, sec0 + 20u, 0x0200u);
    put32(out, sec0 + 36u, 0x60000020u);

    /* Section 1: .rdata (RVA 0x2000, raw 0x400, size RDATA_SIZE) */
    uint32_t sec1 = sec0 + 40u;
    memcpy(out + sec1, ".rdata", 6);
    put32(out, sec1 + 8u,  RDATA_SIZE);
    put32(out, sec1 + 12u, RDATA_RVA);
    put32(out, sec1 + 16u, RDATA_SIZE);
    put32(out, sec1 + 20u, RDATA_RAW);
    put32(out, sec1 + 36u, 0xC0000040u); /* readable + writable for IAT */

    uint32_t cursor = desc_bytes; /* offset within .rdata */
    for (uint32_t d = 0; d < NUM_DLLS; d++) {
        uint32_t desc_off = RDATA_RAW + d * 20u;
        uint32_t name_off = cursor;
        size_t dlen = strlen(k_dlls[d].dll) + 1u;
        memcpy(out + RDATA_RAW + name_off, k_dlls[d].dll, dlen);
        cursor = (cursor + (uint32_t)dlen + 3u) & ~3u;

        uint32_t ilt_off = cursor;
        cursor += (k_dlls[d].count + 1u) * 4u;
        uint32_t iat_off = cursor;
        cursor += (k_dlls[d].count + 1u) * 4u;

        put32(out, desc_off + 0u,  RDATA_RVA + ilt_off); /* OriginalFirstThunk */
        put32(out, desc_off + 12u, RDATA_RVA + name_off);/* Name */
        put32(out, desc_off + 16u, RDATA_RVA + iat_off); /* FirstThunk */

        for (uint32_t j = 0; j < k_dlls[d].count; j++) {
            uint32_t ibn_off = cursor;
            size_t nlen = strlen(k_dlls[d].names[j]) + 1u;
            put16(out, RDATA_RAW + ibn_off, 0u);
            memcpy(out + RDATA_RAW + ibn_off + 2u, k_dlls[d].names[j], nlen);
            cursor = (cursor + 2u + (uint32_t)nlen + 3u) & ~3u;
            put32(out, RDATA_RAW + ilt_off + 4u * j, RDATA_RVA + ibn_off);
            put32(out, RDATA_RAW + iat_off + 4u * j, RDATA_RVA + ibn_off);
        }
    }
    CHECK(cursor < RDATA_SIZE);
}

/* Look up the synthetic IAT thunk address assigned by d2r_pe_load(). */
static uint32_t thunk_of(const d2r_pe_image *img, const char *dll,
                         const char *name) {
    uint32_t n = d2r_pe_thunk_count(img);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
        if (t && !t->by_ordinal && strcmp(t->dll, dll) == 0 &&
            strcmp(t->name, name) == 0)
            return t->thunk_addr;
    }
    fprintf(stderr, "MISSING THUNK %s!%s\n", dll, name);
    g_failures++;
    return 0;
}

/* Matching contracts (mirroring metadata/win32-import-contracts.json). */
static const d2r_import_contract k_contracts[] = {
    {"kernel32.dll", "CreateEventW",               0, D2R_CONTRACT_STDCALL, 16},
    {"kernel32.dll", "CreateFileW",                0, D2R_CONTRACT_STDCALL, 28},
    {"kernel32.dll", "CreateProcessW",             0, D2R_CONTRACT_STDCALL, 40},
    {"kernel32.dll", "GetProcessId",               0, D2R_CONTRACT_STDCALL,  4},
    {"kernel32.dll", "OpenProcess",                0, D2R_CONTRACT_STDCALL, 12},
    {"kernel32.dll", "OpenThread",                 0, D2R_CONTRACT_STDCALL, 12},
    {"kernel32.dll", "RtlCaptureContext",          0, D2R_CONTRACT_STDCALL,  4},
    {"kernel32.dll", "IsBadStringPtrA",            0, D2R_CONTRACT_STDCALL,  8},
    {"kernel32.dll", "CreateEventA",               0, D2R_CONTRACT_STDCALL, 16},
    {"kernel32.dll", "OpenEventA",                 0, D2R_CONTRACT_STDCALL, 12},
    {"kernel32.dll", "SetEvent",                   0, D2R_CONTRACT_STDCALL,  4},
    {"kernel32.dll", "ResetEvent",                 0, D2R_CONTRACT_STDCALL,  4},
    {"kernel32.dll", "WaitForSingleObject",        0, D2R_CONTRACT_STDCALL,  8},
    {"kernel32.dll", "WriteFile",                  0, D2R_CONTRACT_STDCALL, 20},
    {"kernel32.dll", "ReadFile",                   0, D2R_CONTRACT_STDCALL, 20},
    {"kernel32.dll", "CloseHandle",                0, D2R_CONTRACT_STDCALL,  4},
    {"advapi32.dll", "AllocateAndInitializeSid",   0, D2R_CONTRACT_STDCALL, 44},
    {"advapi32.dll", "CheckTokenMembership",       0, D2R_CONTRACT_STDCALL, 12},
    {"advapi32.dll", "FreeSid",                    0, D2R_CONTRACT_STDCALL,  4},
    {"wintrust.dll", "WinVerifyTrust",             0, D2R_CONTRACT_STDCALL, 12},
    {"crypt32.dll",  "CertFreeCertificateContext", 0, D2R_CONTRACT_STDCALL,  4},
    {"crypt32.dll",  "CertFindCertificateInStore", 0, D2R_CONTRACT_STDCALL, 24},
    {"crypt32.dll",  "CryptMsgGetParam",           0, D2R_CONTRACT_STDCALL, 20},
    {"crypt32.dll",  "CryptQueryObject",           0, D2R_CONTRACT_STDCALL, 44},
    {"crypt32.dll",  "CertCloseStore",             0, D2R_CONTRACT_STDCALL,  8},
    {"crypt32.dll",  "CryptMsgClose",              0, D2R_CONTRACT_STDCALL,  4},
    {"crypt32.dll",  "CertGetNameStringW",         0, D2R_CONTRACT_STDCALL, 24},
    {"psapi.dll",    "GetModuleInformation",       0, D2R_CONTRACT_STDCALL, 16},
    {"psapi.dll",    "GetModuleFileNameExA",       0, D2R_CONTRACT_STDCALL, 16},
    {"shell32.dll",  "ShellExecuteA",              0, D2R_CONTRACT_STDCALL, 24},
};

/* Helpers to write ASCII/UTF-16LE strings into guest memory. */
static void write_guest_cstr(d2r_memory *mem, uint32_t addr, const char *s) {
    size_t n = strlen(s);
    for (size_t i = 0; i <= n; i++)
        d2r_store8(mem, addr + (uint32_t)i, (uint8_t)s[i], 0);
}

static void write_guest_wstr_ascii(d2r_memory *mem, uint32_t addr,
                                   const char *s) {
    size_t n = strlen(s);
    for (size_t i = 0; i <= n; i++)
        d2r_store16(mem, addr + 2u * (uint32_t)i, (uint8_t)s[i], 0);
}

static void read_guest_cstr(d2r_memory *mem, uint32_t addr, char *out,
                            size_t cap) {
    size_t i = 0;
    for (; i + 1 < cap; i++) {
        out[i] = (char)d2r_load8(mem, addr + (uint32_t)i, 0);
        if (!out[i]) return;
    }
    out[cap - 1] = '\0';
}

/* ---- tests ---------------------------------------------------------------- */

static void test_inventory_and_views(void) {
    uint32_t count = 0;
    const d2r_win32_114d_entry *entries = d2r_win32_114d_entries(&count);
    CHECK(entries != NULL);
    CHECK(count == D2R_WIN32_114D_SHIM_COUNT);
    CHECK(count == 21u);

    uint32_t total = d2r_dispatch_shim_count();
    uint32_t seen = 0;
    for (uint32_t i = 0; i < total; i++) {
        d2r_shim_view v;
        CHECK(d2r_dispatch_shim_view(i, &v) == 0);
        if (strcmp(v.lane, "win32_114d") == 0) {
            CHECK(v.reason[0] != '\0');
            CHECK(v.conv == D2R_CONV_STDCALL);
            seen++;
        }
    }
    CHECK(seen == 21u);
}

static void test_create_event_w(d2r_cpu *c, const d2r_pe_image *img,
                                uint32_t rw, uint32_t unmapped) {
    uint32_t fn_ev_w   = thunk_of(img, "KERNEL32.dll", "CreateEventW");
    uint32_t fn_open_a = thunk_of(img, "KERNEL32.dll", "OpenEventA");
    uint32_t fn_set    = thunk_of(img, "KERNEL32.dll", "SetEvent");
    uint32_t fn_reset  = thunk_of(img, "KERNEL32.dll", "ResetEvent");
    uint32_t fn_wait   = thunk_of(img, "KERNEL32.dll", "WaitForSingleObject");
    uint32_t fn_close  = thunk_of(img, "KERNEL32.dll", "CloseHandle");

    /* 1. Anonymous auto-reset event (exact 1.14d FUN_00402980 call pattern). */
    uint32_t a1[4] = {0, 0, 0, 0};
    uint32_t h1 = d2r_call_guest(c, fn_ev_w, a1, 4);
    CHECK(h1 != 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_SUCCESS);
    uint32_t w1[2] = {h1, 0};
    CHECK(d2r_call_guest(c, fn_wait, w1, 2) == D2R_WAIT_TIMEOUT);
    CHECK(d2r_call_guest(c, fn_set, &h1, 1) == 1u);
    CHECK(d2r_call_guest(c, fn_wait, w1, 2) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_call_guest(c, fn_wait, w1, 2) == D2R_WAIT_TIMEOUT);
    CHECK(d2r_call_guest(c, fn_close, &h1, 1) == 1u);

    /* 2. Named wide event + duplicate ERROR_ALREADY_EXISTS + OpenEventA interop. */
    uint32_t wname1 = rw + 0x000u;
    uint32_t wname2 = rw + 0x100u;
    uint32_t aname  = rw + 0x200u;
    write_guest_wstr_ascii(c->mem, wname1, "Global\\W93WideEvent");
    write_guest_wstr_ascii(c->mem, wname2, "Local\\W93WideEvent");
    write_guest_cstr(c->mem, aname, "W93WideEvent");

    uint32_t a2[4] = {0, 1, 1, wname1}; /* manual-reset, initially signaled */
    uint32_t h2 = d2r_call_guest(c, fn_ev_w, a2, 4);
    CHECK(h2 != 0);
    CHECK(d2r_GetLastError() == D2R_ERROR_SUCCESS);

    uint32_t a3[4] = {0, 0, 0, wname2};
    uint32_t h3 = d2r_call_guest(c, fn_ev_w, a3, 4);
    CHECK(h3 == h2);
    CHECK(d2r_GetLastError() == D2R_ERROR_ALREADY_EXISTS);

    uint32_t oa[3] = {0x001F0003u, 0, aname};
    uint32_t h4 = d2r_call_guest(c, fn_open_a, oa, 3);
    CHECK(h4 == h2);

    uint32_t w2[2] = {h4, 0};
    CHECK(d2r_call_guest(c, fn_wait, w2, 2) == D2R_WAIT_OBJECT_0);
    CHECK(d2r_call_guest(c, fn_reset, &h4, 1) == 1u);
    CHECK(d2r_call_guest(c, fn_wait, w2, 2) == D2R_WAIT_TIMEOUT);
    CHECK(d2r_call_guest(c, fn_close, &h4, 1) == 1u);
    CHECK(d2r_call_guest(c, fn_close, &h3, 1) == 1u);
    CHECK(d2r_call_guest(c, fn_close, &h2, 1) == 1u);

    /* 3. Unmapped wide name -> 0 + ERROR_NOACCESS, no trap. */
    uint32_t abad[4] = {0, 0, 0, unmapped};
    CHECK(d2r_call_guest(c, fn_ev_w, abad, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);

    /* 4. Unterminated over-long wide name -> 0 + ERROR_INVALID_PARAMETER. */
    uint32_t wlong = rw + 0x400u;
    for (uint32_t i = 0; i < 300u; i++)
        d2r_store16(c->mem, wlong + 2u * i, (uint16_t)'A', 0);
    uint32_t along[4] = {0, 0, 0, wlong};
    CHECK(d2r_call_guest(c, fn_ev_w, along, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);
}

static void test_create_file_w(d2r_cpu *c, const d2r_pe_image *img,
                               uint32_t rw, uint32_t unmapped) {
    uint32_t fn_cfw   = thunk_of(img, "KERNEL32.dll", "CreateFileW");
    uint32_t fn_write = thunk_of(img, "KERNEL32.dll", "WriteFile");
    uint32_t fn_read  = thunk_of(img, "KERNEL32.dll", "ReadFile");
    uint32_t fn_close = thunk_of(img, "KERNEL32.dll", "CloseHandle");

    uint32_t wpath  = rw + 0x000u;
    uint32_t wdata  = rw + 0x300u;
    uint32_t rdata  = rw + 0x340u;
    uint32_t nbytes = rw + 0x380u;
    static const char payload[] = "Diablo II 1.14d wide-file test!";
    uint32_t plen = (uint32_t)(sizeof payload - 1u);

    write_guest_wstr_ascii(c->mem, wpath, "C:\\wide_roundtrip.txt");
    for (uint32_t i = 0; i < plen; i++)
        d2r_store8(c->mem, wdata + i, (uint8_t)payload[i], 0);

    uint32_t cfa[7] = {wpath, D2R_GENERIC_WRITE, 0, 0, D2R_CREATE_ALWAYS, 0x80u, 0};
    uint32_t hf = d2r_call_guest(c, fn_cfw, cfa, 7);
    CHECK(hf != D2R_INVALID_HANDLE);

    uint32_t wa[5] = {hf, wdata, plen, nbytes, 0};
    CHECK(d2r_call_guest(c, fn_write, wa, 5) == 1u);
    CHECK(d2r_load32(c->mem, nbytes, 0) == plen);
    CHECK(d2r_call_guest(c, fn_close, &hf, 1) == 1u);

    /* Reopen via \\?\ extended local path prefix and read back. */
    write_guest_wstr_ascii(c->mem, wpath, "\\\\?\\C:\\wide_roundtrip.txt");
    uint32_t cfr[7] = {wpath, D2R_GENERIC_READ, 1, 0, D2R_OPEN_EXISTING, 0x80u, 0};
    uint32_t hr = d2r_call_guest(c, fn_cfw, cfr, 7);
    CHECK(hr != D2R_INVALID_HANDLE);

    uint32_t ra[5] = {hr, rdata, plen, nbytes, 0};
    CHECK(d2r_call_guest(c, fn_read, ra, 5) == 1u);
    CHECK(d2r_load32(c->mem, nbytes, 0) == plen);
    for (uint32_t i = 0; i < plen; i++)
        CHECK(d2r_load8(c->mem, rdata + i, 0) == (uint8_t)payload[i]);
    CHECK(d2r_call_guest(c, fn_close, &hr, 1) == 1u);

    /* Failure cases: NULL, empty, unmapped, overlong. */
    uint32_t cnull[7] = {0, D2R_GENERIC_READ, 0, 0, D2R_OPEN_EXISTING, 0, 0};
    CHECK(d2r_call_guest(c, fn_cfw, cnull, 7) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    d2r_store16(c->mem, wpath, 0, 0);
    uint32_t cempty[7] = {wpath, D2R_GENERIC_READ, 0, 0, D2R_OPEN_EXISTING, 0, 0};
    CHECK(d2r_call_guest(c, fn_cfw, cempty, 7) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_PATH_NOT_FOUND);

    uint32_t cbad[7] = {unmapped, D2R_GENERIC_READ, 0, 0, D2R_OPEN_EXISTING, 0, 0};
    CHECK(d2r_call_guest(c, fn_cfw, cbad, 7) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);

    for (uint32_t i = 0; i < 270u; i++)
        d2r_store16(c->mem, rw + 0x400u + 2u * i, (uint16_t)'x', 0);
    uint32_t clong[7] = {rw + 0x400u, D2R_GENERIC_READ, 0, 0, D2R_OPEN_EXISTING, 0, 0};
    CHECK(d2r_call_guest(c, fn_cfw, clong, 7) == D2R_INVALID_HANDLE);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILENAME_EXCED_RANGE);
}

static void test_is_bad_string_ptr_a(d2r_cpu *c, const d2r_pe_image *img,
                                     uint32_t rw, uint32_t rw_end,
                                     uint32_t unmapped) {
    uint32_t fn = thunk_of(img, "KERNEL32.dll", "IsBadStringPtrA");

    /* Valid string */
    write_guest_cstr(c->mem, rw, "hello");
    uint32_t a1[2] = {rw, 64u};
    CHECK(d2r_call_guest(c, fn, a1, 2) == 0u);

    /* Empty string */
    d2r_store8(c->mem, rw + 0x40u, 0, 0);
    uint32_t a2[2] = {rw + 0x40u, 1u};
    CHECK(d2r_call_guest(c, fn, a2, 2) == 0u);

    /* Non-NUL within ucchMax, all mapped -> 0 (valid per Win32) */
    for (uint32_t i = 0; i < 16u; i++)
        d2r_store8(c->mem, rw + 0x80u + i, (uint8_t)'Z', 0);
    uint32_t a3[2] = {rw + 0x80u, 16u};
    CHECK(d2r_call_guest(c, fn, a3, 2) == 0u);

    /* Runs off mapped page into unmapped guard before NUL -> 1 (bad) */
    uint32_t tail = rw_end - 4u;
    for (uint32_t i = 0; i < 4u; i++)
        d2r_store8(c->mem, tail + i, (uint8_t)'Q', 0);
    uint32_t a4[2] = {tail, 16u};
    CHECK(d2r_call_guest(c, fn, a4, 2) == 1u);

    /* Same tail with NUL at last mapped byte -> 0 (valid) */
    d2r_store8(c->mem, rw_end - 1u, 0, 0);
    CHECK(d2r_call_guest(c, fn, a4, 2) == 0u);

    /* Unmapped, NULL+nonzero, NULL+zero, address wrap */
    uint32_t a5[2] = {unmapped, 8u};
    CHECK(d2r_call_guest(c, fn, a5, 2) == 1u);
    uint32_t a6[2] = {0u, 8u};
    CHECK(d2r_call_guest(c, fn, a6, 2) == 1u);
    uint32_t a7[2] = {0u, 0u};
    CHECK(d2r_call_guest(c, fn, a7, 2) == 0u);
    uint32_t a8[2] = {0xFFFFFFFEu, 8u};
    CHECK(d2r_call_guest(c, fn, a8, 2) == 1u);
}

static void test_rtl_capture_context(d2r_cpu *c, const d2r_pe_image *img,
                                     uint32_t rw, uint32_t ro,
                                     uint32_t rw_end, uint32_t unmapped) {
    uint32_t fn = thunk_of(img, "KERNEL32.dll", "RtlCaptureContext");
    uint32_t ctx = rw + 0x100u;

    /* Pre-fill with poison bytes to confirm full 716-byte clear + fill. */
    for (uint32_t off = 0; off < D2R_W114D_X86_CONTEXT_SIZE; off += 4u)
        d2r_store32(c->mem, ctx + off, 0xDEADBEEFu, 0);

    d2r_reg_put(c, D2R_REG_EDI, 4, 0x11111111u);
    d2r_reg_put(c, D2R_REG_ESI, 4, 0x22222222u);
    d2r_reg_put(c, D2R_REG_EBX, 4, 0x33333333u);
    d2r_reg_put(c, D2R_REG_EDX, 4, 0x44444444u);
    d2r_reg_put(c, D2R_REG_ECX, 4, 0x55555555u);
    d2r_reg_put(c, D2R_REG_EAX, 4, 0x66666666u);
    d2r_reg_put(c, D2R_REG_EBP, 4, 0x77777777u);
    d2r_reg_put(c, D2R_REG_EFLAGS, 4, 0x00000246u);

    uint32_t esp_before = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    (void)d2r_call_guest(c, fn, &ctx, 1);

    CHECK(d2r_load32(c->mem, ctx + 0x00u, 0) == D2R_W114D_CONTEXT_FLAGS);
    CHECK(d2r_load32(c->mem, ctx + 0x04u, 0) == 0u);
    CHECK(d2r_load32(c->mem, ctx + 0x90u, 0) == 0x003Bu);
    CHECK(d2r_load32(c->mem, ctx + 0x9Cu, 0) == 0x11111111u);
    CHECK(d2r_load32(c->mem, ctx + 0xA0u, 0) == 0x22222222u);
    CHECK(d2r_load32(c->mem, ctx + 0xA4u, 0) == 0x33333333u);
    CHECK(d2r_load32(c->mem, ctx + 0xA8u, 0) == 0x44444444u);
    CHECK(d2r_load32(c->mem, ctx + 0xACu, 0) == 0x55555555u);
    CHECK(d2r_load32(c->mem, ctx + 0xB0u, 0) == 0x66666666u);
    CHECK(d2r_load32(c->mem, ctx + 0xB4u, 0) == 0x77777777u);
    CHECK(d2r_load32(c->mem, ctx + 0xB8u, 0) == D2R_GUEST_RET_SENTINEL);
    CHECK(d2r_load32(c->mem, ctx + 0xBCu, 0) == 0x001Bu);
    CHECK(d2r_load32(c->mem, ctx + 0xC0u, 0) == 0x00000246u);
    CHECK(d2r_load32(c->mem, ctx + 0xC4u, 0) == esp_before);
    CHECK(d2r_load32(c->mem, ctx + 0xC8u, 0) == 0x0023u);
    CHECK(d2r_load32(c->mem, ctx + 0x2C8u, 0) == 0u);

    /* Unmapped, read-only, and partially mapped (<716 bytes) must not trap. */
    uint32_t bads[3] = {unmapped, ro, rw_end - 256u};
    for (int i = 0; i < 3; i++) {
        d2r_SetLastError(0);
        (void)d2r_call_guest(c, fn, &bads[i], 1);
        CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
    }
}

static void test_advapi_sid_and_token(d2r_cpu *c, const d2r_pe_image *img,
                                      uint32_t rw, uint32_t ro,
                                      uint32_t unmapped) {
    uint32_t fn_alloc = thunk_of(img, "ADVAPI32.dll", "AllocateAndInitializeSid");
    uint32_t fn_check = thunk_of(img, "ADVAPI32.dll", "CheckTokenMembership");
    uint32_t fn_free  = thunk_of(img, "ADVAPI32.dll", "FreeSid");

    uint32_t auth = rw + 0x00u;
    uint32_t psid = rw + 0x10u;
    uint32_t memb = rw + 0x14u;
    /* SECURITY_NT_AUTHORITY = {0,0,0,0,0,5} */
    for (uint32_t i = 0; i < 5u; i++) d2r_store8(c->mem, auth + i, 0u, 0);
    d2r_store8(c->mem, auth + 5u, 5u, 0);
    d2r_store32(c->mem, psid, 0u, 0);
    d2r_store32(c->mem, memb, 1u, 0);

    /* Exact 11-arg stdcall call (44 stack bytes) matching 1.14d admin check. */
    uint32_t aa[11] = {auth, 2u, 0x20u, 0x220u, 0, 0, 0, 0, 0, 0, psid};
    CHECK(d2r_call_guest(c, fn_alloc, aa, 11) == 1u);
    uint32_t sid = d2r_load32(c->mem, psid, 0);
    CHECK(sid == D2R_W114D_FAKE_SID);

    uint32_t ca[3] = {0u, sid, memb};
    CHECK(d2r_call_guest(c, fn_check, ca, 3) == 1u);
    CHECK(d2r_load32(c->mem, memb, 0) == 0u);

    CHECK(d2r_call_guest(c, fn_free, &sid, 1) == 0u);

    /* Invalid count > 8, NULL args, read-only/unmapped outputs. */
    uint32_t bad_cnt[11] = {auth, 9u, 0, 0, 0, 0, 0, 0, 0, 0, psid};
    CHECK(d2r_call_guest(c, fn_alloc, bad_cnt, 11) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    uint32_t bad_out[11] = {auth, 1u, 0, 0, 0, 0, 0, 0, 0, 0, ro};
    CHECK(d2r_call_guest(c, fn_alloc, bad_out, 11) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);

    uint32_t bad_auth[11] = {unmapped, 1u, 0, 0, 0, 0, 0, 0, 0, 0, psid};
    CHECK(d2r_call_guest(c, fn_alloc, bad_auth, 11) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);

    uint32_t bad_chk1[3] = {0u, 0u, memb};
    CHECK(d2r_call_guest(c, fn_check, bad_chk1, 3) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    uint32_t bad_chk2[3] = {0u, sid, unmapped};
    CHECK(d2r_call_guest(c, fn_check, bad_chk2, 3) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
}

static void test_psapi_and_process(d2r_cpu *c, const d2r_pe_image *img,
                                   uint32_t rw, uint32_t ro,
                                   uint32_t unmapped) {
    uint32_t fn_pid = thunk_of(img, "KERNEL32.dll", "GetProcessId");
    uint32_t fn_mi  = thunk_of(img, "PSAPI.dll", "GetModuleInformation");
    uint32_t fn_mfn = thunk_of(img, "PSAPI.dll", "GetModuleFileNameExA");

    /* GetProcessId */
    uint32_t cur = D2R_CURRENT_PROCESS;
    uint32_t pid = d2r_call_guest(c, fn_pid, &cur, 1);
    CHECK(pid != 0 && pid == d2r_GetCurrentProcessId());
    uint32_t bad_h = 0x1234u;
    CHECK(d2r_call_guest(c, fn_pid, &bad_h, 1) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    /* GetModuleInformation on our loaded PE image */
    uint32_t mi = rw + 0x20u;
    uint32_t a1[4] = {D2R_CURRENT_PROCESS, IMG_BASE, mi, 12u};
    CHECK(d2r_call_guest(c, fn_mi, a1, 4) == 1u);
    CHECK(d2r_load32(c->mem, mi + 0u, 0) == IMG_BASE);
    CHECK(d2r_load32(c->mem, mi + 4u, 0) == IMG_SIZE);
    CHECK(d2r_load32(c->mem, mi + 8u, 0) == IMG_BASE + IMG_ENTRY_RVA);

    /* hModule == 0 resolves main module */
    uint32_t a2[4] = {D2R_CURRENT_PROCESS, 0u, mi, 12u};
    CHECK(d2r_call_guest(c, fn_mi, a2, 4) == 1u);
    CHECK(d2r_load32(c->mem, mi + 0u, 0) == IMG_BASE);

    /* Small cb, foreign process, foreign module, read-only/unmapped output */
    uint32_t a_sm[4] = {D2R_CURRENT_PROCESS, IMG_BASE, mi, 8u};
    CHECK(d2r_call_guest(c, fn_mi, a_sm, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);

    uint32_t a_fp[4] = {0x42u, IMG_BASE, mi, 12u};
    CHECK(d2r_call_guest(c, fn_mi, a_fp, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    uint32_t a_fm[4] = {D2R_CURRENT_PROCESS, 0x12340000u, mi, 12u};
    CHECK(d2r_call_guest(c, fn_mi, a_fm, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    uint32_t a_ro[4] = {D2R_CURRENT_PROCESS, IMG_BASE, ro, 12u};
    CHECK(d2r_call_guest(c, fn_mi, a_ro, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);

    /* GetModuleFileNameExA */
    d2r_shim_set_module_path("C:\\D2\\Game.exe");
    uint32_t buf = rw + 0x100u;
    uint32_t f1[4] = {D2R_CURRENT_PROCESS, 0u, buf, 260u};
    CHECK(d2r_call_guest(c, fn_mfn, f1, 4) == 14u);
    char got[64];
    read_guest_cstr(c->mem, buf, got, sizeof got);
    CHECK(strcmp(got, "C:\\D2\\Game.exe") == 0);

    /* Truncation */
    uint32_t f2[4] = {D2R_CURRENT_PROCESS, D2R_MODULE_HANDLE, buf, 6u};
    CHECK(d2r_call_guest(c, fn_mfn, f2, 4) == 5u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);
    read_guest_cstr(c->mem, buf, got, sizeof got);
    CHECK(strcmp(got, "C:\\D2") == 0);

    /* Zero size, foreign process, foreign module, unmapped buffer */
    uint32_t f3[4] = {D2R_CURRENT_PROCESS, 0u, buf, 0u};
    CHECK(d2r_call_guest(c, fn_mfn, f3, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INSUFFICIENT_BUFFER);

    uint32_t f4[4] = {0x99u, 0u, buf, 260u};
    CHECK(d2r_call_guest(c, fn_mfn, f4, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    uint32_t f5[4] = {D2R_CURRENT_PROCESS, 0x12340000u, buf, 260u};
    CHECK(d2r_call_guest(c, fn_mfn, f5, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    uint32_t f6[4] = {D2R_CURRENT_PROCESS, 0u, unmapped, 260u};
    CHECK(d2r_call_guest(c, fn_mfn, f6, 4) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);
}

static void test_refusal_paths(d2r_cpu *c, const d2r_pe_image *img,
                               uint32_t rw, uint32_t unmapped) {
    /* CreateProcessW */
    uint32_t fn_cpw = thunk_of(img, "KERNEL32.dll", "CreateProcessW");
    uint32_t si = rw + 0x00u, pi = rw + 0x80u;
    uint32_t cp1[10] = {0, 0, 0, 0, 0, 0, 0, 0, si, pi};
    CHECK(d2r_call_guest(c, fn_cpw, cp1, 10) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOT_SUPPORTED);
    uint32_t cp2[10] = {0, 0, 0, 0, 0, 0, 0, 0, si, unmapped};
    CHECK(d2r_call_guest(c, fn_cpw, cp2, 10) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);

    /* OpenProcess / OpenThread */
    uint32_t fn_op = thunk_of(img, "KERNEL32.dll", "OpenProcess");
    uint32_t fn_ot = thunk_of(img, "KERNEL32.dll", "OpenThread");
    uint32_t self_pid = d2r_GetCurrentProcessId();
    uint32_t op_self[3] = {0x410u, 0u, self_pid};
    CHECK(d2r_call_guest(c, fn_op, op_self, 3) == D2R_CURRENT_PROCESS);
    uint32_t other_pid = self_pid == 1234u ? 1235u : 1234u;
    uint32_t op1[3] = {0x410u, 0u, other_pid};
    CHECK(d2r_call_guest(c, fn_op, op1, 3) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    uint32_t op0[3] = {0x410u, 0u, 0u};
    CHECK(d2r_call_guest(c, fn_op, op0, 3) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    uint32_t ot1[3] = {0x4Au, 0u, 5678u};
    CHECK(d2r_call_guest(c, fn_ot, ot1, 3) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);
    uint32_t ot0[3] = {0x4Au, 0u, 0u};
    CHECK(d2r_call_guest(c, fn_ot, ot0, 3) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_PARAMETER);

    /* WinVerifyTrust */
    uint32_t fn_wvt = thunk_of(img, "WINTRUST.dll", "WinVerifyTrust");
    uint32_t guid = rw + 0x100u, wvt_data = rw + 0x120u;
    d2r_store32(c->mem, wvt_data, 0x30u, 0);
    uint32_t wvt1[3] = {0u, guid, wvt_data};
    CHECK(d2r_call_guest(c, fn_wvt, wvt1, 3) == D2R_W114D_TRUST_E_NOSIGNATURE);
    CHECK(d2r_GetLastError() == D2R_W114D_TRUST_E_NOSIGNATURE);
    uint32_t wvt_null[3] = {0u, 0u, wvt_data};
    CHECK(d2r_call_guest(c, fn_wvt, wvt_null, 3) == D2R_W114D_E_INVALIDARG);

    /* CRYPT32: CryptQueryObject, CryptMsgGetParam, CertFindCertificateInStore,
     * CertGetNameStringW, CertFreeCertificateContext, CertCloseStore, CryptMsgClose */
    uint32_t fn_cqo  = thunk_of(img, "CRYPT32.dll", "CryptQueryObject");
    uint32_t fn_cmp  = thunk_of(img, "CRYPT32.dll", "CryptMsgGetParam");
    uint32_t fn_cfcs = thunk_of(img, "CRYPT32.dll", "CertFindCertificateInStore");
    uint32_t fn_cgns = thunk_of(img, "CRYPT32.dll", "CertGetNameStringW");
    uint32_t fn_cfcc = thunk_of(img, "CRYPT32.dll", "CertFreeCertificateContext");
    uint32_t fn_ccs  = thunk_of(img, "CRYPT32.dll", "CertCloseStore");
    uint32_t fn_cmc  = thunk_of(img, "CRYPT32.dll", "CryptMsgClose");

    uint32_t out_store = rw + 0x200u, out_msg = rw + 0x204u;
    d2r_store32(c->mem, out_store, 0xCAFEu, 0);
    d2r_store32(c->mem, out_msg,   0xBEEFu, 0);
    uint32_t cqo1[11] = {1u, rw, 0x400u, 2u, 0u, 0u, 0u, 0u, out_store, out_msg, 0u};
    CHECK(d2r_call_guest(c, fn_cqo, cqo1, 11) == 0u);
    CHECK(d2r_GetLastError() == D2R_W114D_CRYPT_E_NO_MATCH);
    CHECK(d2r_load32(c->mem, out_store, 0) == 0u);
    CHECK(d2r_load32(c->mem, out_msg, 0) == 0u);

    uint32_t cqo_bad[11] = {1u, rw, 0x400u, 2u, 0u, 0u, 0u, 0u, unmapped, 0u, 0u};
    CHECK(d2r_call_guest(c, fn_cqo, cqo_bad, 11) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_NOACCESS);

    uint32_t cb_out = rw + 0x208u;
    d2r_store32(c->mem, cb_out, 123u, 0);
    uint32_t cmp1[5] = {0x10u, 6u, 0u, 0u, cb_out};
    CHECK(d2r_call_guest(c, fn_cmp, cmp1, 5) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(d2r_load32(c->mem, cb_out, 0) == 0u);

    uint32_t cfcs1[6] = {0x10u, 0x10001u, 0u, 0xB0000u, rw, 0u};
    CHECK(d2r_call_guest(c, fn_cfcs, cfcs1, 6) == 0u);
    CHECK(d2r_GetLastError() == D2R_W114D_CRYPT_E_NOT_FOUND);

    uint32_t wbuf = rw + 0x220u;
    d2r_store16(c->mem, wbuf, 0x0041u, 0);
    uint32_t cgns1[6] = {0x10u, 3u, 0u, 0u, wbuf, 32u};
    CHECK(d2r_call_guest(c, fn_cgns, cgns1, 6) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);
    CHECK(d2r_load16(c->mem, wbuf, 0) == 0u);

    uint32_t zero = 0u, fake = 0x9999u;
    CHECK(d2r_call_guest(c, fn_cfcc, &zero, 1) == 1u);
    CHECK(d2r_call_guest(c, fn_cfcc, &fake, 1) == 1u);

    uint32_t ccs0[2] = {0u, 0u};
    uint32_t ccs1[2] = {fake, 0u};
    CHECK(d2r_call_guest(c, fn_ccs, ccs0, 2) == 1u);
    CHECK(d2r_call_guest(c, fn_ccs, ccs1, 2) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    CHECK(d2r_call_guest(c, fn_cmc, &zero, 1) == 1u);
    CHECK(d2r_call_guest(c, fn_cmc, &fake, 1) == 0u);
    CHECK(d2r_GetLastError() == D2R_ERROR_INVALID_HANDLE);

    /* SHELL32!ShellExecuteA */
    uint32_t fn_se = thunk_of(img, "SHELL32.dll", "ShellExecuteA");
    uint32_t file_str = rw + 0x260u;
    write_guest_cstr(c->mem, file_str, "http://example.invalid");
    uint32_t se1[6] = {0u, 0u, file_str, 0u, 0u, 1u};
    uint32_t se_rc = d2r_call_guest(c, fn_se, se1, 6);
    CHECK(se_rc <= 32u && se_rc == D2R_W114D_SE_ERR_ACCESSDENIED);
    CHECK(d2r_GetLastError() == D2R_ERROR_ACCESS_DENIED);

    uint32_t se0[6] = {0u, 0u, 0u, 0u, 0u, 1u};
    CHECK(d2r_call_guest(c, fn_se, se0, 6) == D2R_W114D_SE_ERR_FNF);
    CHECK(d2r_GetLastError() == D2R_ERROR_FILE_NOT_FOUND);
}

int main(int argc, char **argv) {
    const char *sandbox = argc > 1 ? argv[1] : NULL;
    if (sandbox) d2r_file_set_root(sandbox);

    d2r_cpu_set_trap(test_cpu_trap, NULL);
    d2r_pe_reset_thunk_region();

    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    if (!mem) return 1;
    d2r_mem_set_trap(mem, test_mem_trap, NULL);

    uint8_t pe_bytes[PE_FILE_SIZE];
    build_synthetic_pe(pe_bytes);
    d2r_pe_image *img = NULL;
    CHECK(d2r_pe_load(mem, pe_bytes, PE_FILE_SIZE, 0, &img) == 0);
    if (!img) return 1;

    d2r_dispatch_init(mem, NULL, 0);
    CHECK(d2r_dispatch_add_image(img) == 0);
    d2r_dispatch_set_contracts(
        k_contracts, (uint32_t)(sizeof k_contracts / sizeof k_contracts[0]));

    CHECK(d2r_register_kernel32_sync() > 0);
    CHECK(d2r_register_kernel32_files() == 0);
    CHECK(d2r_register_advapi() == 0);
    CHECK(d2r_register_win32_114d(mem) == 0);

    d2r_cpu cpu;
    CHECK(d2r_thread_setup_main(&cpu, mem) == 0);

    /* Map scratch regions: 2 RW pages [rw, rw_end), 1 RO page, 1 unmapped guard. */
    const uint32_t rw       = 0x05000000u;
    const uint32_t rw_size  = 0x00002000u;
    const uint32_t rw_end   = rw + rw_size;
    const uint32_t unmapped = rw_end; /* untouched guard page */
    const uint32_t ro       = 0x05004000u;
    CHECK(d2r_mem_map(mem, rw, rw_size, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    CHECK(d2r_mem_map(mem, ro, 0x1000u, D2R_PROT_READ) == 0);

    d2r_win32_114d_reset();
    test_inventory_and_views();
    test_create_event_w(&cpu, img, rw, unmapped);
    if (sandbox) test_create_file_w(&cpu, img, rw, unmapped);
    test_is_bad_string_ptr_a(&cpu, img, rw, rw_end, unmapped);
    test_rtl_capture_context(&cpu, img, rw, ro, rw_end, unmapped);
    test_advapi_sid_and_token(&cpu, img, rw, ro, unmapped);
    test_psapi_and_process(&cpu, img, rw, ro, unmapped);
    test_refusal_paths(&cpu, img, rw, unmapped);

    d2r_win32_114d_stats st = d2r_win32_114d_get_stats();
    CHECK(st.events_created >= 3u);
    if (sandbox) CHECK(st.files_opened >= 2u);
    CHECK(st.contexts_captured == 1u);
    CHECK(st.sids_allocated == 1u);
    CHECK(st.token_checks == 1u);
    CHECK(st.refused_calls >= 15u);
    CHECK(st.bad_guest_pointer >= 5u);

    d2r_win32_114d_reset();
    st = d2r_win32_114d_get_stats();
    CHECK(st.events_created == 0u && st.files_opened == 0u &&
          st.contexts_captured == 0u && st.sids_allocated == 0u &&
          st.token_checks == 0u && st.refused_calls == 0u &&
          st.bad_guest_pointer == 0u);

    /* Clean teardown for LSan / ASan. */
    d2r_kernel32_sync_reset();
    d2r_kernel32_files_reset();
    d2r_advapi_reset();
    d2r_registry_reset();
    d2r_file_set_root(NULL);
    d2r_teb_install(NULL);
    d2r_dispatch_shutdown();
    CHECK(d2r_pe_destroy(img) == 0);
    CHECK(d2r_mem_destroy(mem) == 0);

    CHECK(g_traps == 0);
    if (g_failures || g_traps) {
        fprintf(stderr, "FAILED win32_114d_adapters_test: %d failures, %d traps\n",
                g_failures, g_traps);
        return 1;
    }
    printf("PASS win32_114d_adapters_test: all 21 shims verified\n");
    return 0;
}
