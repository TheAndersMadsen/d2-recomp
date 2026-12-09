/* d2r/kernel32_memory_adapters.h — x86 import adapters for the KERNEL32
 * memory family (Heap*, GetProcessHeap, Global*, Virtual*, IsBad*Ptr,
 * GlobalMemoryStatus, GetSystemInfo).
 *
 * The raw winshim bodies (d2r/winshim.h) are C functions: they take the
 * emulated address space as an extra first parameter and some of their
 * parameter lists differ from Win32 (d2r_HeapCreate takes base/reserve,
 * not flOptions/dwInitialSize/dwMaximumSize). Those C signatures are NOT
 * the x86 ABI. The adapters in kernel32_memory_adapters.c are
 * d2r_shim_fn bodies (d2r/dispatch.h): they receive the guest stack
 * dwords exactly as the Win32 prototype lays them out, translate them to
 * the raw shim, apply the Win32 return/LastError conventions documented
 * in docs/reversing/adapters/KERNEL32_MEMORY.md and return EAX.
 *
 * Every entry is __stdcall with nargs*4 == the stack_bytes recorded in
 * metadata/win32-import-contracts.json (all 19 are status "verified").
 * Nothing here is registered for an import that the catalogue does not
 * describe.
 * HeapAlloc / HeapReAlloc preserve LastError, including allocation failure;
 * HeapSize failure reports ERROR_INVALID_PARAMETER. Heap caps, rounded
 * capacity / logical-size zeroing, and moveable Global handles remain the
 * documented raw winshim limitations.
 *
 * Process-setup contract (dispatch.h): call d2r_register_kernel32_memory()
 * once, after d2r_dispatch_init() and before any guest thread runs; the
 * registry is frozen from then on.
 */
#ifndef D2R_KERNEL32_MEMORY_ADAPTERS_H
#define D2R_KERNEL32_MEMORY_ADAPTERS_H

#include <stdint.h>

#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One adapter registration (DLL!name -> shim, stack dwords, convention). */
typedef struct d2r_k32mem_adapter {
    const char *dll;   /* "KERNEL32.dll" (registry compares case-insensitive) */
    const char *name;  /* exact import name                                    */
    d2r_shim_fn fn;
    uint32_t    nargs; /* stack DWORDS = contract stack_bytes / 4              */
    d2r_conv    conv;  /* always D2R_CONV_STDCALL here                          */
} d2r_k32mem_adapter;

/* The adapter table (static storage); *count receives its length. */
const d2r_k32mem_adapter *d2r_kernel32_memory_table(uint32_t *count);

/* Register every adapter with d2r_register_shim. Returns 0, or -1 on the
 * first refused registration (registry full / bad entry). Not safe while
 * guest threads run (see the dispatcher's process-setup contract). */
int d2r_register_kernel32_memory(void);

/* Optional hook invoked after VirtualFree(..., MEM_RELEASE) succeeds. */
typedef void (*d2r_vfree_release_hook_fn)(d2r_memory *mem, uint32_t addr);
void d2r_kernel32_memory_set_release_hook(d2r_vfree_release_hook_fn fn);

/* Fixed MEMORYSTATUS values reported by the GlobalMemoryStatus adapter
 * (synthetic and deterministic; see KERNEL32_MEMORY.md). */
#define D2R_K32MEM_STATUS_SIZE        32u
#define D2R_K32MEM_MEMORY_LOAD        25u
#define D2R_K32MEM_TOTAL_PHYS         0x40000000u /* 1 GiB   */
#define D2R_K32MEM_AVAIL_PHYS         0x30000000u
#define D2R_K32MEM_TOTAL_PAGEFILE     0x80000000u /* 2 GiB   */
#define D2R_K32MEM_AVAIL_PAGEFILE     0x60000000u
#define D2R_K32MEM_TOTAL_VIRTUAL      0x7FFE0000u /* x86 user VA, 2 GiB less 128 KiB */
#define D2R_K32MEM_AVAIL_VIRTUAL      0x70000000u

/* Highest user-mode address (x86 without /3GB); VirtualQuery above it
 * fails with ERROR_INVALID_PARAMETER like Win32. */
#define D2R_K32MEM_MAX_APP_ADDRESS    0x7FFEFFFFu

#define D2R_K32MEM_HEAP_REALLOC_IN_PLACE_ONLY 0x00000010u
#define D2R_K32MEM_ERROR_NOACCESS             998u

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_MEMORY_ADAPTERS_H */
