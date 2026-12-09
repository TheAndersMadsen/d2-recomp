/* d2r/kernel32_files_adapters.h — guest-ABI adapters for the KERNEL32 file,
 * enumeration, module-path and current-directory imports.
 *
 * winshim.c implements these APIs over host types (const char *, void *,
 * uint32_t *). The adapters in kernel32_files_adapters.c are the import
 * bodies the dispatcher calls with raw guest stack dwords (d2r_shim_fn): they
 * copy guest LPCSTR inputs into bounded host strings, validate guest buffers
 * against the arena before any file I/O, write guest DWORD outputs through
 * the guarded store, and forward to winshim.
 *
 * Registered imports (all KERNEL32.dll, all __stdcall, dword counts =
 * metadata/win32-import-contracts.json stack_bytes / 4):
 *
 *   CreateFileA 7      ReadFile 5        WriteFile 5     SetFilePointer 4
 *   GetFileSize 2      GetFileType 1     FlushFileBuffers 1
 *   CloseHandle 1      FindFirstFileA 2  FindNextFileA 2 FindClose 1
 *   GetFileAttributesA 1
 *   GetCurrentDirectoryA 2  SetCurrentDirectoryA 1
 *
 * GetModuleFileNameA is NOT registered here: the misc lane owns it and
 * implements the documented truncation contract (returns nSize with
 * ERROR_INSUFFICIENT_BUFFER). No lane may double-register it.
 *
 * CloseHandle is registered here and ONLY here: it first offers the handle
 * to d2r_kernel32_sync_close_handle() (kernel32_sync_adapters.c), which
 * closes event handles and returns 1, or returns -1 when the sync lane does
 * not own the handle, in which case winshim's d2r_CloseHandle routes
 * thread, search and file handles. Unknown handles fail with
 * ERROR_INVALID_HANDLE, never success. Because of that call this module has
 * a strong link-time dependency on kernel32_sync_adapters.c: combined builds
 * link both lanes, and standalone consumers must supply the symbol (the
 * lane's test defines a not-owned stub returning -1).
 *
 * Unsupported, reported explicitly (never silently emulated): a non-NULL
 * lpOverlapped on ReadFile/WriteFile fails with ERROR_NOT_SUPPORTED, counts
 * in d2r_kernel32_files_stats and logs one stderr line per API.
 *
 * See docs/reversing/adapters/KERNEL32_FILES.md for exact semantics and
 * deviations.
 */
#ifndef D2R_KERNEL32_FILES_ADAPTERS_H
#define D2R_KERNEL32_FILES_ADAPTERS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Win32 values used by the adapters beyond those in d2r/winshim.h. */
#define D2R_ERROR_NOT_SUPPORTED        50u
#define D2R_ERROR_NEGATIVE_SEEK        131u
#define D2R_ERROR_FILENAME_EXCED_RANGE 206u
#define D2R_ERROR_DIRECTORY            267u
#define D2R_ERROR_NOACCESS             998u
#define D2R_INVALID_FILE_ATTRIBUTES    0xFFFFFFFFu
#define D2R_INVALID_SET_FILE_POINTER   0xFFFFFFFFu
#define D2R_FILE_TYPE_UNKNOWN          0u
#define D2R_FILE_TYPE_DISK             1u

/* ANSI path bound: MAX_PATH including the NUL. Longer guest strings fail
 * with ERROR_FILENAME_EXCED_RANGE before touching the file system. */
#define D2R_K32F_MAX_PATH 260u

/* One registered import (for tests, docs and the root's coverage report). */
typedef struct d2r_k32f_binding {
    const char *name;   /* import name in KERNEL32.dll                     */
    uint32_t    nargs;  /* stack dwords (contract stack_bytes / 4)         */
} d2r_k32f_binding;

/* The table d2r_register_kernel32_files() registers, in order. */
const d2r_k32f_binding *d2r_kernel32_files_bindings(uint32_t *count);

/* Register every import above with d2r_register_shim("KERNEL32.dll", ...,
 * D2R_CONV_STDCALL). Process setup only: call while guest threads are
 * quiescent, before guest execution (dispatch.h contract step 3). Returns
 * 0, or -1 if any registration failed. */
int d2r_register_kernel32_files(void);

/* Guest current directory (process-global, Win32 form "C:\dir"). The
 * sandbox root (d2r_file_set_root) is the guest drive root "C:\"; relative
 * guest paths are joined to this directory before winshim resolves them.
 * Default "C:\". Shell setup: pass a Win32-style absolute path; returns 0,
 * or -1 if it is not absolute or exceeds D2R_K32F_MAX_PATH. Does not check
 * existence (SetCurrentDirectoryA does). */
int d2r_kernel32_files_set_current_directory(const char *win32_path);
/* Copy of the current guest directory into `out` (NUL-terminated). */
void d2r_kernel32_files_get_current_directory(char *out, uint32_t cap);

/* Canonicalize a guest path: join relative paths to the guest current
 * directory, fold '/' to '\', collapse "." and ".." (".." stops at the
 * drive root, as Win32 does). `out` receives "C:\..." form. Returns 0 or
 * the Win32 error (ERROR_FILENAME_EXCED_RANGE, ERROR_INVALID_PARAMETER).
 * Exposed for tests. */
uint32_t d2r_kernel32_files_full_path(const char *in, char *out, uint32_t cap);

typedef struct d2r_k32f_stats {
    uint32_t overlapped_rejected; /* ReadFile/WriteFile with lpOverlapped */
    uint32_t bad_guest_pointer;   /* inputs/outputs failing validation    */
} d2r_k32f_stats;
d2r_k32f_stats d2r_kernel32_files_stats(void);

/* Optional CloseHandle delegation hook for secondary lanes (e.g. kernel32_w
 * snapshot/mapping handles) without adding a strong link dependency. Callback
 * returns 1 if closed, 0 on failure (INVALID_HANDLE), or -1 if not owned. */
typedef int (*d2r_close_handle_hook_fn)(uint32_t handle);
void d2r_kernel32_files_set_close_fallback(d2r_close_handle_hook_fn fn);

/* Tests: reset the current directory to "C:\" and zero the stats. */
void d2r_kernel32_files_reset(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_FILES_ADAPTERS_H */
