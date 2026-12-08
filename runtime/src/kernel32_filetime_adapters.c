/* d2r/kernel32_filetime_adapters.c — KERNEL32 GetFileTime/SetFileTime
 * guest adapters. See include/d2r/kernel32_filetime_adapters.h and the
 * winshim body comments for the semantics (creation-time deviation,
 * SetFileTime not persisted). */
#include "d2r/kernel32_filetime_adapters.h"

#include <string.h>

#include "d2r/winshim.h"

#define K32 "KERNEL32.dll"

static uint32_t caller_pc(d2r_cpu *c) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    const uint8_t *p = d2r_mem_host_ptr(c->mem, esp, 4);
    return p ? (uint32_t)p[0] | (uint32_t)p[1] << 8 |
                   (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24
             : 0xFFFFFFFCu;
}

/* Read one guest FILETIME into host dwords; 0 on success, -1 unreadable. */
static int get_guest_ft(d2r_cpu *c, uint32_t addr, uint32_t out[2]) {
    const uint8_t *p;
    if (addr == 0) return 1; /* NULL: leave unchanged */
    p = d2r_mem_host_ptr(c->mem, addr, 8);
    if (!p) return -1;
    out[0] = (uint32_t)p[0] | (uint32_t)p[1] << 8 |
             (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    out[1] = (uint32_t)p[4] | (uint32_t)p[5] << 8 |
             (uint32_t)p[6] << 16 | (uint32_t)p[7] << 24;
    return 0;
}

static void put_guest_ft(d2r_cpu *c, uint32_t addr, const uint32_t ft[2]) {
    d2r_store32(c->mem, addr, ft[0], caller_pc(c));
    d2r_store32(c->mem, addr + 4u, ft[1], caller_pc(c));
}

/* BOOL GetFileTime(HANDLE, LPFILETIME, LPFILETIME, LPFILETIME) */
static uint32_t a_GetFileTime(d2r_cpu *c, const uint32_t *a) {
    uint32_t creation[2] = {0, 0}, access[2] = {0, 0}, write_[2] = {0, 0};
    if (!d2r_GetFileTime(a[0], creation, access, write_))
        return 0; /* winshim set ERROR_INVALID_HANDLE */
    if (a[1]) put_guest_ft(c, a[1], creation);
    if (a[2]) put_guest_ft(c, a[2], access);
    if (a[3]) put_guest_ft(c, a[3], write_);
    return 1;
}

/* BOOL SetFileTime(HANDLE, const FILETIME *, const FILETIME *,
 * const FILETIME *) — NULL-validated, values not persisted (winshim). */
static uint32_t a_SetFileTime(d2r_cpu *c, const uint32_t *a) {
    uint32_t creation[2] = {0, 0}, access[2] = {0, 0}, write_[2] = {0, 0};
    /* A non-NULL guest FILETIME pointer must be readable before we act
     * (Win32 would fault; we fail ERROR_NOACCESS instead of guessing). */
    if ((a[1] && get_guest_ft(c, a[1], creation)) ||
        (a[2] && get_guest_ft(c, a[2], access)) ||
        (a[3] && get_guest_ft(c, a[3], write_))) {
        d2r_SetLastError(998u /* ERROR_NOACCESS, files-lane spelling */);
        return 0;
    }
    return d2r_SetFileTime(a[0], creation, access, write_);
}

#define FT_ROW(n, k) {#n, a_##n, k}
static const d2r_k32ft_binding g_bindings[] = {
    FT_ROW(GetFileTime, 4),
    FT_ROW(SetFileTime, 4),
};

const d2r_k32ft_binding *d2r_kernel32_filetime_table(uint32_t *count) {
    if (count)
        *count = (uint32_t)(sizeof g_bindings / sizeof g_bindings[0]);
    return g_bindings;
}

int d2r_register_kernel32_filetime(void) {
    for (uint32_t i = 0; i < sizeof g_bindings / sizeof g_bindings[0]; i++)
        if (d2r_register_shim_ex(K32, g_bindings[i].name, g_bindings[i].fn,
                                 g_bindings[i].nargs, D2R_CONV_STDCALL,
                                 "kernel32_filetime",
                                 "FILETIME marshaling over the winshim file "
                                 "table (GetFileTime/SetFileTime); the winshim "
                                 "bodies own the conversion",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    return 0;
}
