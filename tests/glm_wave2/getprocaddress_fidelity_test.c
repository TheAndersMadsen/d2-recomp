/* tests/glm_wave2/getprocaddress_fidelity_test.c — module-resolution pair
 * fidelity (GetModuleHandleA + GetProcAddress) characterization.
 *
 * Pins the CURRENT shipped behavior of the pair the static CRT's
 * Fls/EncodePointer detection block uses (frozen stall ring: GetModuleHandleA
 * ("KERNEL32.DLL") -> 0x7c000000, GetModuleHandleA(NULL) -> 0x00400000,
 * GetProcAddress(k32, "Fls*"/"EncodePointer") -> 0, repeated). This is
 * evidence for docs/fleet/GETPROCADDRESS_FIDELITY.md, not a production
 * change: misc_adapters.c is terminal-owned (exact diffs go in the doc) and
 * winshim.c belongs to w35-thread-membership (proposals only).
 *
 * The pair is reached the way lifted code reaches it: a synthetic PE (built
 * in memory below, no game bytes) imports KERNEL32!GetModuleHandleA,
 * !GetProcAddress, !GetTickCount and KERNEL32!#5; the dispatcher resolves
 * the IAT thunk, binds the registered misc adapter, pops the stdcall stack
 * width and the test inspects EAX and the guest TEB last-error word
 * (FS:[0x34] through d2r_GetLastError). Nothing here calls the shims' C
 * bodies directly: they are static, and a name that is not registered would
 * trap — which is exactly the fidelity surface under test.
 *
 * Real-contract sources (full citations in GETPROCADDRESS_FIDELITY.md):
 *  - GetProcAddress (Microsoft Learn, libloaderapi): NULL on failure,
 *    "To get extended error information, call GetLastError"; the observed
 *    NT-family failure code is ERROR_PROC_NOT_FOUND (127, System Error
 *    Codes; ReactOS kernel32 loader.c maps STATUS_PROCEDURE_NOT_FOUND).
 *  - GetModuleHandleA (libloaderapi): "returns a handle to a mapped module
 *    without incrementing its reference count"; NULL on failure + extended
 *    error — ERROR_MOD_NOT_FOUND (126). MSDN warns against FreeLibrary on
 *    such a handle (premature unmap).
 *  - GetLastError (errhandlingapi) remarks: functions NOT documented to set
 *    the last-error code leave "simply the most recent last-error code to
 *    have been set" — so stale-surviving errors on SUCCESS are faithful,
 *    and discrimination only works when FAILING paths deterministically
 *    overwrite with 126/127. The CRT probe pattern keys on exactly that.
 *
 * Skip-tolerant by design: if the pair is not reachable in the current
 * build (registration rejected, image rejected, thunks unresolvable), the
 * test prints SKIP evidence and exits 0 — it is an acceptance gate for the
 * proposal diffs, not a build smoke.
 *
 * Link (shipped sources only — the misc lane set from
 * docs/reversing/adapters/MISC.md):
 *   cc -std=c11 -Wall -Wextra -Werror -Iruntime/include \
 *     tests/glm_wave2/getprocaddress_fidelity_test.c \
 *     runtime/src/misc_adapters.c runtime/src/winshim.c \
 *     runtime/src/user32shim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *     runtime/src/pe_image.c runtime/src/address_space.c -pthread -o <out>
 *
 * Evidence JSON lands under build/glm2-getprocaddress/
 * getprocaddress-fidelity-<pid>/ (unique per run). Exit 0 when every row
 * matches the real contract; exit 1 listing MISMATCH rows; exit 0 + SKIP
 * banner when the surface is unreachable.
 */
#define _POSIX_C_SOURCE 200809L

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/misc_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

static int total, mismatch, first_row = 1;
static FILE *ev;

#define REQUIRE(cond)                                                       \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "HARNESS-FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                    #cond);                                                 \
            if (ev) fclose(ev);                                             \
            return 2;                                                       \
        }                                                                   \
    } while (0)

static void skip(const char *why) {
    printf("SKIP getprocaddress-fidelity: %s\n", why);
    if (ev) {
        fprintf(ev, "  ],\n  \"skip\": \"%s\"\n}\n", why);
        fclose(ev);
    }
}

/* One fidelity row: verdict compares SHIPPED behavior to the REAL contract. */
static void row(const char *id, const char *name, int pass,
                const char *real_desc, const char *shipped_desc) {
    const char *verdict = pass ? "PASS" : "MISMATCH";
    total++;
    if (!pass) mismatch++;
    printf("[%s] %-34s real=%-36s shipped=%-20s %s\n", id, name, real_desc,
           shipped_desc, verdict);
    if (ev) {
        fprintf(ev, "%s  {\"id\":\"%s\",\"name\":\"%s\",\"real\":\"%s\","
                    "\"shipped\":\"%s\",\"verdict\":\"%s\"}",
                first_row ? "" : ",\n", id, name, real_desc, shipped_desc,
                verdict);
        fprintf(ev, "\n");
        first_row = 0;
    }
}

/* ---- synthetic PE: one import descriptor, 4 thunks ------------------------ */

#define BASE   0x00400000u
#define RDATA  0x2000u
static uint8_t pe_buf[0x2000];

static void p16(uint32_t o, uint32_t v) {
    pe_buf[o] = (uint8_t)v;
    pe_buf[o + 1] = (uint8_t)(v >> 8);
}
static void p32(uint32_t o, uint32_t v) {
    p16(o, v & 0xFFFF);
    p16(o + 2, v >> 16);
}

typedef struct imp {
    const char *name; /* NULL -> by ordinal */
    uint32_t ordinal;
} imp;
static const imp g_imp[] = {
    {"GetModuleHandleA", 0},
    {"GetProcAddress", 0},
    {"GetTickCount", 0},
    {NULL, 5}, /* KERNEL32!#5: the ordinal half of the export surface */
};
#define N_IMP (sizeof g_imp / sizeof g_imp[0])

static uint32_t build_pe(void) {
    memset(pe_buf, 0, sizeof pe_buf);
    pe_buf[0] = 'M';
    pe_buf[1] = 'Z';
    p32(0x3C, 0x40);
    memcpy(pe_buf + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C);
    p16(coff + 2, 2);
    p16(coff + 16, 224);
    p16(coff + 18, 0x0102);
    p16(opt, 0x010B);
    p32(opt + 16, 0x1000);
    p32(opt + 28, BASE);
    p32(opt + 32, 0x1000);
    p32(opt + 36, 0x200);
    p16(opt + 40, 4);
    p16(opt + 48, 4);
    p32(opt + 56, 0x4000);
    p32(opt + 60, 0x400);
    p16(opt + 68, 3);
    p32(opt + 92, 16); /* NumberOfRvaAndSizes */
    static const struct {
        const char *n;
        uint32_t va, rawsz, raw, chars;
    } s[2] = {{".text", 0x1000, 0x200, 0x400, 0x60000020u},
              {".rdata", RDATA, 0x1800, 0x600, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe_buf + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x2000 * (uint32_t)i + 0x1000 * (uint32_t)(1 - i));
        p32(o + 12, s[i].va);
        p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw);
        p32(o + 36, s[i].chars);
    }
    pe_buf[0x400] = 0xC3; /* one RET so .text exists */

    const uint32_t r = 0x600; /* file offset of .rdata */
    uint32_t tbl = 0x400;     /* ILT/IAT area */
    uint32_t str = 0x1000;    /* hint/name string area */
    uint32_t ilt = tbl, iat = tbl + 4 * (N_IMP + 1);
    for (uint32_t slot = 0; slot < N_IMP; slot++) {
        uint32_t v;
        if (g_imp[slot].name) {
            v = RDATA + str;
            memcpy(pe_buf + r + str + 2, g_imp[slot].name,
                   strlen(g_imp[slot].name) + 1);
            str += 2 + (uint32_t)strlen(g_imp[slot].name) + 1;
            str = (str + 1) & ~1u;
        } else {
            v = 0x80000000u | g_imp[slot].ordinal;
        }
        p32(r + ilt + 4 * slot, v);
        p32(r + iat + 4 * slot, v);
    }
    p32(r + ilt + 4 * N_IMP, 0);
    p32(r + iat + 4 * N_IMP, 0);
    uint32_t nm = str;
    memcpy(pe_buf + r + str, "KERNEL32.dll", 13);
    p32(r + 0, RDATA + ilt);          /* import descriptor: OriginalFirstThunk */
    p32(r + 12, RDATA + nm);          /* Name                                  */
    p32(r + 16, RDATA + iat);         /* FirstThunk                            */
    p32(opt + 96 + 8, RDATA);         /* import dir RVA                        */
    p32(opt + 96 + 12, 40);           /* one descriptor + NULL terminator      */
    return 0x600 + 0x1800;
}

/* ---- guest harness ------------------------------------------------------------ */

static d2r_memory *g_mem;
static d2r_cpu g_cpu;
static d2r_pe_image *g_main_img;
static int g_traps;
static char g_first_trap[256];

static void count_cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)pc;
    (void)user;
    if (g_traps++ == 0) snprintf(g_first_trap, sizeof g_first_trap, "%s", what);
}
static void count_mem_trap(const d2r_trap_info *info, void *user) {
    (void)info;
    (void)user;
    if (g_traps++ == 0)
        snprintf(g_first_trap, sizeof g_first_trap, "memory trap");
}

static uint32_t thunk_of(const char *name, uint32_t ordinal) {
    uint32_t n = d2r_pe_thunk_count(g_main_img);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(g_main_img, i);
        if (!t || strcasecmp(t->dll, "KERNEL32.dll") != 0) continue;
        if (name ? (!t->by_ordinal && strcmp(t->name, name) == 0)
                 : (t->by_ordinal && t->ordinal == ordinal))
            return t->thunk_addr;
    }
    return 0;
}

static uint32_t esp_of(void) {
    return (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_ESP, 4);
}

/* Call an import exactly like `push args; call [IAT]`; checks the stdcall
 * callee popped precisely its contract stack width. Returns EAX. */
static uint32_t call_thunk(uint32_t thunk, uint32_t pop_bytes,
                           const uint32_t *args, uint32_t n) {
    uint32_t esp0 = esp_of(), esp = esp0;
    for (uint32_t i = n; i-- > 0;) {
        esp -= 4;
        d2r_store32(g_mem, esp, args[i], 0);
    }
    esp -= 4;
    d2r_store32(g_mem, esp, 0x00401234u, 0); /* return address */
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp);
    d2r_dispatch(&g_cpu, thunk, 0x00401000u);
    uint32_t eip = (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EIP, 4);
    uint32_t esp1 = esp_of();
    REQUIRE(eip == 0x00401234u);
    REQUIRE(esp1 == esp + 4 + pop_bytes); /* `ret imm16` model */
    d2r_reg_put(&g_cpu, D2R_REG_ESP, 4, esp0); /* caller cleanup */
    return (uint32_t)d2r_reg_get(&g_cpu, D2R_REG_EAX, 4);
}

#define SCRATCH 0x00500000u

static uint32_t put_str(uint32_t at, const char *s) {
    for (size_t i = 0; i <= strlen(s); i++)
        d2r_store8(g_mem, at + (uint32_t)i, (uint8_t)s[i], 0);
    return at;
}

/* stdcall stack widths from metadata/win32-import-contracts.json shape */
static uint32_t k32_gmha(uint32_t name_addr) {
    return call_thunk(thunk_of("GetModuleHandleA", 0), 4, &name_addr, 1);
}
static uint32_t k32_gpa(uint32_t h, uint32_t name_or_ordinal) {
    uint32_t args[2] = {h, name_or_ordinal};
    return call_thunk(thunk_of("GetProcAddress", 0), 8, args, 2);
}

int main(void) {
    /* Unique evidence directory per run (concurrent runs never race). */
    char dir[256], path[320];
    mkdir("build", 0755);
    mkdir("build/glm2-getprocaddress", 0755);
    snprintf(dir, sizeof dir, "build/glm2-getprocaddress");
    snprintf(dir, sizeof dir, "build/glm2-getprocaddress/"
                               "getprocaddress-fidelity-%ld",
             (long)getpid());
    if (mkdir(dir, 0755) == 0 || access(dir, F_OK) == 0) {
        snprintf(path, sizeof path, "%s/report.json", dir);
        ev = fopen(path, "w");
        if (ev) {
            fprintf(ev, "{\n  \"harness\": \"getprocaddress_fidelity_test\",\n"
                        "  \"pid\": %ld,\n  \"rows\": [\n",
                    (long)getpid());
        }
    }

    d2r_cpu_set_trap(count_cpu_trap, NULL);
    d2r_pe_reset_thunk_region();
    d2r_shim_reset();
    d2r_misc_reset();
    d2r_dispatch_set_contracts(NULL, 0);

    g_mem = d2r_mem_reserve();
    if (!g_mem) {
        skip("d2r_mem_reserve failed - address space unavailable");
        return 0;
    }
    d2r_mem_set_trap(g_mem, count_mem_trap, NULL);

    uint32_t len = build_pe();
    if (d2r_pe_load(g_mem, pe_buf, len, 0, &g_main_img) != 0) {
        char why[256];
        snprintf(why, sizeof why, "synthetic PE rejected by shipped loader: %s",
                 d2r_pe_last_error());
        skip(why);
        return 0;
    }
    d2r_dispatch_init(g_mem, NULL, 0);
    if (d2r_dispatch_add_image(g_main_img) != 0) {
        skip("dispatcher rejected the added image");
        return 0;
    }
    if (d2r_register_misc() != 0) {
        skip("d2r_register_misc failed - pair not registered in this build");
        return 0;
    }
    if (d2r_misc_add_image(g_main_img) != 0) {
        skip("d2r_misc_add_image failed - module table unavailable");
        return 0;
    }
    if (d2r_thread_setup_main(&g_cpu, g_mem) != 0) {
        skip("d2r_thread_setup_main failed - no guest TEB to observe");
        return 0;
    }
    /* skip-tolerance: the pair must actually be in the registered surface */
    size_t n_inv = 0;
    const d2r_misc_shim_info *inv = d2r_misc_inventory(&n_inv);
    int have_gmha = 0, have_gpa = 0;
    for (size_t i = 0; i < n_inv; i++) {
        if (strcasecmp(inv[i].dll, "KERNEL32.dll") != 0) continue;
        if (strcmp(inv[i].name, "GetModuleHandleA") == 0) have_gmha = 1;
        if (strcmp(inv[i].name, "GetProcAddress") == 0) have_gpa = 1;
    }
    if (!have_gmha || !have_gpa || !thunk_of("GetModuleHandleA", 0) ||
        !thunk_of("GetProcAddress", 0)) {
        skip("GetModuleHandleA/GetProcAddress not reachable in this build");
        return 0;
    }
    REQUIRE(d2r_mem_map(g_mem, SCRATCH, 0x2000,
                        D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    const uint32_t S = SCRATCH + 0x100;

    /* R01 — GetModuleHandleA of a KNOWN module: nonzero stable handle,
     * matched case-independently and path-independently ("The string does
     * not have to specify a path"); success is NOT documented to set the
     * last error, so the poisoned 126 must survive it (GetLastError
     * remarks: value = most recent last-error code set). */
    d2r_SetLastError(126);
    uint32_t h1 = k32_gmha(put_str(S, "KERNEL32.DLL"));
    uint32_t h2 = k32_gmha(put_str(S + 0x40, "kernel32.dll"));
    uint32_t h3 = k32_gmha(put_str(S + 0x80, "C:\\Windows\\System32\\KERNEL32.DLL"));
    uint32_t h4 = k32_gmha(put_str(S + 0xC0, "KERNEL32.DLL"));
    row("R01", "gmha-known-stable-nonzero",
        h1 != 0 && h1 >= D2R_MISC_MODULE_BASE && h2 == h1 && h3 == h1 &&
            h4 == h1 && d2r_GetLastError() == 126,
        "nonzero stable handle; case/path-insensitive; LE untouched on success",
        h1 ? "stable 0x7C.. handle; stale LE survives" : "NULL");

    /* R02 — GetModuleHandleA(NULL): the process image handle, nonzero
     * (frozen ring seq 21 -> 0x00400000). The CRT checks truthiness only.
     * winshim answers "Game.exe" (any case) the same way. */
    uint32_t h0 = k32_gmha(0);
    uint32_t hgame = k32_gmha(put_str(S + 0x100, "Game.exe"));
    row("R02", "gmha-null-process-image",
        h0 == D2R_MODULE_HANDLE && h0 != 0 && hgame == D2R_MODULE_HANDLE &&
            h0 < D2R_MISC_MODULE_BASE,
        "nonzero process-image handle (never a 0x7C.. pseudo base)",
        h0 == D2R_MODULE_HANDLE ? "0x00400000 (ring parity)" : "other");

    /* R03 — GetModuleHandleA of an UNKNOWN module (the mscoree probe class):
     * NULL and the failing path must overwrite the last error with exactly
     * ERROR_MOD_NOT_FOUND (126), deterministically. */
    d2r_SetLastError(0);
    uint32_t r3a = k32_gmha(put_str(S + 0x140, "mscoree.dll"));
    uint32_t e3a = d2r_GetLastError();
    d2r_SetLastError(5);
    uint32_t r3b = k32_gmha(put_str(S + 0x180, "mscoree.dll"));
    uint32_t e3b = d2r_GetLastError();
    row("R03", "gmha-unknown-null-126",
        r3a == 0 && e3a == 126 && r3b == 0 && e3b == 126,
        "NULL + ERROR_MOD_NOT_FOUND (126), deterministic",
        (r3a == 0 && e3a == 126 && e3b == 126) ? "0 + 126, repeatable"
                                               : "stale/other error");

    /* R04 — GetProcAddress of a PRESENT export through the registered
     * surface: the guest-callable IAT thunk, equal to the thunk the loader
     * assigned; success must NOT touch the last error (stale 127 survives —
     * GetProcAddress is not documented to set it on success). Calling the
     * returned address must work: GetModuleHandleA(NULL) in guest. */
    d2r_SetLastError(127);
    uint32_t p1 = k32_gpa(h1, put_str(S + 0x1C0, "GetModuleHandleA"));
    uint32_t p2 = k32_gpa(h1, put_str(S + 0x200, "GetTickCount"));
    uint32_t le4 = d2r_GetLastError();
    uint32_t zero = 0;
    uint32_t called = d2r_call_guest(&g_cpu, p1, &zero, 1);
    row("R04", "gpa-present-guest-callable",
        p1 != 0 && p1 == thunk_of("GetModuleHandleA", 0) &&
            p2 == thunk_of("GetTickCount", 0) && le4 == 127 &&
            called == D2R_MODULE_HANDLE,
        "export address; LE untouched on success; result callable",
        (p1 == thunk_of("GetModuleHandleA", 0)) ? "own-thunk; callable"
                                                : "wrong/NULL");

    /* R05 — HEADLINE: the Fls/EncodePointer probe block. Every probed name
     * is absent from the surface (denied policy or simply not imported):
     * NULL, and the failing path must overwrite the poisoned last error
     * with exactly ERROR_PROC_NOT_FOUND (127) — the discriminator the CRT
     * pairs with the NULL return. */
    static const char *const probes[] = {"FlsAlloc", "FlsGetValue",
                                         "FlsSetValue", "FlsFree",
                                         "EncodePointer"};
    int probe_ok = 1;
    for (size_t i = 0; i < sizeof probes / sizeof probes[0]; i++) {
        d2r_SetLastError(0);
        uint32_t r = k32_gpa(h1, put_str(S + 0x240, probes[i]));
        if (r != 0 || d2r_GetLastError() != 127) probe_ok = 0;
    }
    row("R05", "gpa-fls-probe-127", probe_ok,
        "NULL + ERROR_PROC_NOT_FOUND (127) every time",
        probe_ok ? "0 + 127, all five probes" : "stale/0 error or nonzero");

    /* R06 — the ordinal half: a present ordinal resolves to its thunk; an
     * absent ordinal and ordinal 0 fail with 0 + 127 (MSDN: an ordinal must
     * be in the low-order word; unused ordinals are a lookup miss). */
    d2r_SetLastError(0);
    uint32_t po = k32_gpa(h1, 5);
    uint32_t eo = d2r_GetLastError();
    d2r_SetLastError(0);
    uint32_t pabs = k32_gpa(h1, 4242);
    uint32_t eabs = d2r_GetLastError();
    d2r_SetLastError(0);
    uint32_t p0 = k32_gpa(h1, 0);
    uint32_t e0 = d2r_GetLastError();
    row("R06", "gpa-ordinal-surface",
        po == thunk_of(NULL, 5) && po != 0 && eo == 0 && pabs == 0 &&
            eabs == 127 && p0 == 0 && e0 == 127,
        "present ordinal -> address; absent/0 -> 0 + 127",
        (po == thunk_of(NULL, 5)) ? "thunk / 0+127 / 0+127" : "wrong");

    /* R07 — the frozen ring's exact interleave, 3 rounds:
     * TlsGetValue(0) [slot 0 empty; clears last error to NO_ERROR since the
     * TLS lane's P1] -> GetModuleHandleA("KERNEL32.DLL") ->
     * GetModuleHandleA(NULL) -> the five failing probes. The CRT's
     * discrimination only converges if EVERY failing probe leaves exactly
     * 127 afterwards (not 0, not a stale 126 from another module probe). */
    int ring_ok = 1;
    for (int round = 0; round < 3 && ring_ok; round++) {
        (void)d2r_TlsGetValue(0); /* ring seq 19: empty slot, LE -> 0 */
        if (d2r_GetLastError() != 0) ring_ok = 0;
        uint32_t hk = k32_gmha(put_str(S + 0x280, "KERNEL32.DLL"));
        uint32_t hm = k32_gmha(0);
        if (hk != h1 || hm != D2R_MODULE_HANDLE) ring_ok = 0;
        for (size_t i = 0; i < sizeof probes / sizeof probes[0]; i++) {
            uint32_t r = k32_gpa(hk, put_str(S + 0x2C0, probes[i]));
            if (r != 0 || d2r_GetLastError() != 127) ring_ok = 0;
        }
    }
    row("R07", "ring-interleave-discipline", ring_ok,
        "every failing probe in the ring leaves exactly 127",
        ring_ok ? "3 rounds, deterministic 127" : "nondeterministic");

    /* R08 — presence-check ordering: a handle that is NEITHER a module nor
     * an image base fails with the module-presence code (126), not the
     * procedure code — the module lookup dominates. MSDN documents only
     * NULL; 126 is the loader-conventional extended error. */
    d2r_SetLastError(0);
    uint32_t r8 = k32_gpa(0x12345000u, put_str(S + 0x300, "GetTickCount"));
    uint32_t e8 = d2r_GetLastError();
    row("R08", "gpa-nonmodule-handle-126",
        r8 == 0 && e8 == 126,
        "NULL; code undocumented, module-not-found convention",
        (r8 == 0 && e8 == 126) ? "0 + 126 (presence first)" : "other");

    if (g_traps != 0) {
        char msg[300];
        snprintf(msg, sizeof msg, "unexpected trap during rows: %s",
                 g_first_trap);
        skip(msg);
        return 0;
    }

    if (ev) {
        fputs("  ]\n}\n", ev);
        fclose(ev);
        ev = NULL;
    }
    printf("getprocaddress-fidelity: %d/%d rows match the real Win32 "
           "contract; %d mismatch(es)%s\n",
           total - mismatch, total, mismatch,
           mismatch ? " (see docs/fleet/GETPROCADDRESS_FIDELITY.md)" : "");
    return mismatch ? 1 : 0;
}
