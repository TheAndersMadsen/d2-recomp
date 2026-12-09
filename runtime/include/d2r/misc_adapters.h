/* d2r/misc_adapters.h — guest import adapters for the small DLL lanes:
 * IMM32, SHELL32, VERSION, ole32 and KERNEL32's module-handle /
 * dynamic-loading group (GetModuleHandleA, GetModuleFileNameA, LoadLibraryA,
 * LoadLibraryExA, FreeLibrary, GetProcAddress).
 *
 * The adapters are d2r_shim_fn bodies: they read their stdcall arguments as
 * guest dwords, validate the guest buffers they access against the arena, and return
 * the Win32 result in EAX. d2r_register_misc() binds them with
 * d2r_register_shim() using the stack widths recorded in
 * metadata/win32-import-contracts.json (docs/reversing/adapters/MISC.md has
 * the table). It must run before guest threads, like every shim
 * registration (dispatch.h contract item 3).
 *
 * Dynamic module model (no host DLLs are ever loaded):
 *   - a "module" is a DLL name some added image imports (plus a KERNEL32
 *     baseline). Its handle is a deterministic pseudo base in
 *     0x7C000000.. that is NEVER mapped and never a host pointer;
 *   - GetProcAddress returns a GUEST-CALLABLE address or 0: the IAT thunk
 *     address of the same DLL!name (or DLL!#ordinal) from an added image,
 *     or an export VA of the main image. Names that are not already bound
 *     by an added image resolve to 0 + ERROR_PROC_NOT_FOUND;
 *   - modules that are not imported (dbghelp, imagehlp, psapi, tlhelp32,
 *     keyhook, mscoree, glide3x, ...) fail LoadLibrary/GetModuleHandle with
 *     0 + ERROR_MOD_NOT_FOUND, and any GetProcAddress on a handle that is not
 *     a module fails with the same code.
 * LOAD_LIBRARY_AS_DATAFILE (flag 2) is a separate real read-only raw PE32
 * mapping using the file sandbox. Its base|1 handle is FreeLibrary-owned,
 * excluded from module/procedure queries, and reclaimed at arena destruction.
 * No code or initialization is executed. Files are limited to 64 MiB; mapping
 * uses free spans in 0x50000000..0x60000000. Resource API decoding is separate.
 * Other loading modes beyond flags 0/8/2 are rejected.
 * A returned thunk still needs a registered shim to be callable; calling a
 * thunk without one traps loudly in the dispatcher (never silently).
 */
#ifndef D2R_MISC_ADAPTERS_H
#define D2R_MISC_ADAPTERS_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/dispatch.h"
#include "d2r/pe_image.h"

#ifdef __cplusplus
extern "C" {
#endif

/* HRESULT / Win32 values surfaced by the adapters. */
#define D2R_MISC_S_OK             0u
#define D2R_MISC_E_INVALIDARG     0x80070057u
#define D2R_MISC_E_FAIL           0x80004005u
#define D2R_MISC_ERROR_PROC_NOT_FOUND 127u
#define D2R_MISC_ERROR_NOACCESS 998u
#define D2R_MISC_ERROR_RESOURCE_DATA_NOT_FOUND 1812u

/* First pseudo module base and spacing (never mapped). */
#define D2R_MISC_MODULE_BASE   0x7C000000u
#define D2R_MISC_MODULE_STRIDE 0x00100000u
#define D2R_MISC_MAX_MODULES   64u
#define D2R_MISC_MAX_IMAGES    8u

/* One registered adapter, as exposed for coverage checks. */
typedef struct d2r_misc_shim_info {
    const char *dll;     /* canonical catalogue spelling, e.g. "KERNEL32.dll" */
    const char *name;
    uint32_t    nargs;   /* stack dwords = contract stack_bytes / 4           */
} d2r_misc_shim_info;

/* Register every adapter with the dispatcher. Returns 0, or -1 when the
 * dispatcher registry rejects one (nothing is half-reported: the first
 * failure is returned after attempting all). Requires external
 * serialization with guest execution. */
int d2r_register_misc(void);

/* The registration inventory (static table; `*count` receives its length).
 * Equals the set d2r_register_misc() registers; a test compares it with the
 * observed dispatcher bindings and tools compare it with the catalogue. */
const d2r_misc_shim_info *d2r_misc_inventory(size_t *count);

/* Forget images, modules, refcounts and configuration (tests / re-init).
 * Requires quiescent guest execution; images must remain alive until then. */
void d2r_misc_reset(void);

/* Make an image's import table (module presence + GetProcAddress targets)
 * and, for the image loaded at D2R_MODULE_HANDLE, its exports visible. The
 * image must outlive guest execution. Up to D2R_MISC_MAX_IMAGES. Setup-time
 * only. Returns 0 or -1. */
int d2r_misc_add_image(const d2r_pe_image *img);

/* Optional virtual native DLL hook (e.g. glide3x.dll). Must be registered
 * after d2r_misc_reset / before guest execution; cleared on reset. */
typedef uint32_t (*d2r_native_proc_fn)(const char *name, uint32_t ordinal, int by_ordinal);
int d2r_misc_register_native_module(const char *dll_name, d2r_native_proc_fn proc_fn);

/* Resolve the guest path of a module handle (0 or D2R_MODULE_HANDLE for the
 * main executable, a loaded translated module handle, or a baseline DLL).
 * Writes NUL-terminated path into `out` and returns its byte length, or -1 if
 * unknown or `out` cannot hold the path. Safe during guest execution. */
int d2r_misc_module_path(uint32_t handle, char *out, size_t cap);

/* Guest-style Windows directory SHGetFolderPathA returns for the per-user
 * CSIDLs (default "C:\\Users\\Player"). The path is only synthesised — no
 * directory is created and nothing touches the host; the game's own
 * CreateDirectoryA goes through winshim's sandbox. Returns 0, or -1 for a
 * NULL/empty/over-long (> 200 chars) path. */
int d2r_misc_set_user_root(const char *guest_path);

/* Counters for tests / diagnostics. */
typedef struct d2r_misc_stats {
    uint32_t proc_resolved;   /* GetProcAddress hits                    */
    uint32_t proc_failed;     /* GetProcAddress misses                  */
    uint32_t module_failed;   /* LoadLibrary/GetModuleHandle failures   */
} d2r_misc_stats;
d2r_misc_stats d2r_misc_get_stats(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_MISC_ADAPTERS_H */
