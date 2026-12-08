/* d2r/kernel32_filetime_adapters.h — guest-ABI adapters for the KERNEL32
 * file-timestamp imports the boot preflight reported unbound:
 *
 *   GetFileTime 4      SetFileTime 4
 *
 * Marshaling only: the winshim bodies (d2r_GetFileTime/d2r_SetFileTime,
 * documented in winshim.h) own the file table and the FILETIME
 * conversion; these adapters copy guest FILETIME pointers in and out of
 * the arena. Registered setup-time only via
 * d2r_register_kernel32_filetime(). */
#ifndef D2R_KERNEL32_FILETIME_ADAPTERS_H
#define D2R_KERNEL32_FILETIME_ADAPTERS_H

#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One registered import (name, shim body, stack dwords) — the table
 * accessor exposes fn so tests can call adapters directly. */
typedef struct d2r_k32ft_binding {
    const char *name;
    d2r_shim_fn fn;
    uint32_t    nargs;
} d2r_k32ft_binding;

/* The table d2r_register_kernel32_filetime() registers, in order. */
const d2r_k32ft_binding *d2r_kernel32_filetime_table(uint32_t *count);

/* Register both rows with d2r_register_shim("KERNEL32.dll", ...,
 * D2R_CONV_STDCALL). Setup-time only. Returns 0, or -1 if any
 * registration failed. */
int d2r_register_kernel32_filetime(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_FILETIME_ADAPTERS_H */
