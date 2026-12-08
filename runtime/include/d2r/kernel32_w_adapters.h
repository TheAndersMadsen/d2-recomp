/* d2r/kernel32_w_adapters.h — guest-ABI adapters for the KERNEL32
 * file-mapping, wide-character-twin, Toolhelp32 and date/time-format
 * imports the 1.14d import census classifies MISSING
 * (docs/fleet/IMPORT_CENSUS.md). See docs/fleet/W_ADAPTERS.md.
 *
 * Every adapter is a d2r_shim_fn registered through d2r_register_shim()
 * ("KERNEL32.dll", __stdcall, nargs = stack dwords). Guest pointers are
 * 32-bit linear addresses in the d2r_memory arena, reached only through
 * the guarded accessors; failures that Win32 reports as ERROR_NOACCESS
 * are preflighted, not trapped. Errors surface through d2r_SetLastError
 * (the TEB LastErrorValue shim). Doc comments on each body state the
 * real Win32 contract it approximates.
 *
 * Families and ownership:
 *   mapping        CreateFileMappingA/W, MapViewOfFile, UnmapViewOfFile,
 *                  FlushViewOfFile — anonymous or winshim-file-backed
 *                  mappings over d2r_VirtualAlloc regions of the arena.
 *   W-twins        CopyFileW, CreateDirectoryW, FindFirstFileW,
 *                  GetFileAttributesW, GetTempPathW, GetModuleHandleW,
 *                  LoadLibraryW — thin CP1252 conversions over existing
 *                  winshim/files-lane A paths (see the deviations in
 *                  docs/fleet/W_ADAPTERS.md).
 *   toolhelp       CreateToolhelp32Snapshot + Process32First/Next (A/W),
 *                  Thread32First/Next, Module32FirstW/NextW — honest empty
 *                  snapshots: valid handle, first/next always fail with
 *                  ERROR_NO_MORE_FILES and correct dwSize validation.
 *   locale dates   GetDateFormatA/W, GetTimeFormatA/W — deterministic
 *                  fixed en-US answers.
 *
 * Handle identity: mapping handles live at D2R_W_MAP_HANDLE_BASE+n,
 * snapshot handles at D2R_W_SNAP_HANDLE_BASE+n — both above every arena
 * address (winshim allocates regions below 0x80000000) so a handle can
 * never be mistaken for a guest pointer. The registered CloseHandle (the
 * files lane) does not know these handles yet: closing one through the
 * current production CloseHandle fails with ERROR_INVALID_HANDLE. The
 * cooperation export d2r_kernel32_w_close_handle() is provided so the
 * files lane can route them (PROPOSAL, docs/fleet/W_ADAPTERS.md).
 *
 * Being declared here is NOT coverage; an import is covered when it is
 * registered AND the dispatcher binds it against its contract. The five
 * names with ABI-catalogue rows (CreateFileMappingA, MapViewOfFile,
 * UnmapViewOfFile, GetDateFormatA, GetTimeFormatA) register with exactly
 * the catalogue stack widths; the other names have no catalogue rows yet,
 * so a contract-gated dispatcher traps on their thunks until rows are
 * added (the catalogue is not this lane's file).
 */
#ifndef D2R_KERNEL32_W_ADAPTERS_H
#define D2R_KERNEL32_W_ADAPTERS_H

#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Win32 values used beyond those in d2r/winshim.h and the files lane -- */

#define D2R_W_ERROR_NOT_SUPPORTED       50u   /* unsupported access/flag  */
#define D2R_W_ERROR_BAD_LENGTH          24u   /* Toolhelp32 dwSize wrong  */
#define D2R_W_ERROR_WRITE_FAULT         29u   /* view write-back failed   */
#define D2R_W_ERROR_INVALID_FLAGS     1004u   /* date/time flag combos    */
#define D2R_W_ERROR_FILE_INVALID      1006u   /* map of a zero-length file*/
#define D2R_W_ERROR_MAPPED_ALIGNMENT  1132u   /* view offset granularity  */
#define D2R_W_INVALID_HANDLE_VALUE  0xFFFFFFFFu
#define D2R_W_GENERIC_WRITE          0x40000000u
#define D2R_W_CREATE_ALWAYS                  2u

/* CreateFileMapping flProtect (PAGE_WRITECOPY is answered as READWRITE). */
#define D2R_W_PAGE_READONLY           0x02u
#define D2R_W_PAGE_READWRITE          0x04u
#define D2R_W_PAGE_WRITECOPY          0x08u

/* MapViewOfFile dwDesiredAccess (subset; other bits fail). */
#define D2R_W_FILE_MAP_COPY            0x01u
#define D2R_W_FILE_MAP_WRITE           0x02u
#define D2R_W_FILE_MAP_READ            0x04u
#define D2R_W_FILE_MAP_ALL_ACCESS    0xF001Fu

/* CreateToolhelp32Snapshot dwFlags. */
#define D2R_W_TH32CS_SNAPHEAPLIST      0x01u
#define D2R_W_TH32CS_SNAPPROCESS       0x02u
#define D2R_W_TH32CS_SNAPTHREAD        0x04u
#define D2R_W_TH32CS_SNAPMODULE        0x08u
#define D2R_W_TH32CS_SNAPMODULE32      0x10u
#define D2R_W_TH32CS_INHERIT         0x80000000u

/* GetDateFormat dwFlags (LOCALE_USE_CP_ACP / LOCALE_NOUSEROVERRIDE are
 * also accepted; everything else is ERROR_INVALID_FLAGS). */
#define D2R_W_DATE_SHORTDATE           0x01u
#define D2R_W_DATE_LONGDATE            0x02u
#define D2R_W_DATE_YEARMONTH           0x08u
#define D2R_W_DATE_MONTHDAY            0x20u
/* GetTimeFormat dwFlags. */
#define D2R_W_TIME_NOMINUTESORSECONDS  0x01u
#define D2R_W_TIME_NOTIMEMARKER        0x04u
#define D2R_W_TIME_FORCE24HOURFORMAT   0x08u
#define D2R_W_LOCALE_USE_CP_ACP    0x40000000u
#define D2R_W_LOCALE_NOUSEROVERRIDE 0x80000000u

/* x86 structure sizes the Toolhelp32 walkers validate dwSize against. */
#define D2R_W_PROCESS32_SIZE           296u  /* PROCESSENTRY32           */
#define D2R_W_PROCESS32W_SIZE          556u  /* PROCESSENTRY32W          */
#define D2R_W_THREAD32_SIZE             28u  /* THREADENTRY32            */
#define D2R_W_MODULE32_SIZE            548u  /* MODULEENTRY32            */
#define D2R_W_MODULE32W_SIZE          1064u  /* MODULEENTRY32W           */
#define D2R_W_FIND_DATAW_SIZE          592u  /* WIN32_FIND_DATAW         */

/* Fixed process locale of the date/time answers (kernel32_text policy). */
#define D2R_W_LCID_EN_US             0x0409u

/* Guest handle identities (above every arena address, below nothing the
 * winshim handle table hands out; see the header comment on CloseHandle). */
#define D2R_W_MAP_HANDLE_BASE        0x81000000u
#define D2R_W_SNAP_HANDLE_BASE       0x82000000u

/* ---- registration inventory ----------------------------------------------- */

/* One registered import (tests, docs, coverage tooling). */
typedef struct d2r_kernel32_w_entry {
    const char *dll;   /* "KERNEL32.dll"                                     */
    const char *name;  /* import name, exact case                            */
    uint32_t    nargs; /* stack dwords (contract stack_bytes / 4)            */
    d2r_conv    conv;  /* always D2R_CONV_STDCALL                            */
} d2r_kernel32_w_entry;

const d2r_kernel32_w_entry *d2r_kernel32_w_entries(uint32_t *count);

/* Register every entry above (d2r_register_shim, KERNEL32.dll, stdcall).
 * Process setup only: guest threads quiescent, after d2r_dispatch_init,
 * before guest execution. Idempotent. Returns 0, or -1 when the registry
 * refused one (earlier registrations stay). */
int d2r_register_kernel32_w(void);

/* Census-missing KERNEL32 imports NO lane registers, and why. The
 * dispatcher keeps them unbound so a guest call traps loudly. */
typedef struct d2r_kernel32_w_gap {
    const char *dll;
    const char *name;
    const char *reason;
} d2r_kernel32_w_gap;

const d2r_kernel32_w_gap *d2r_kernel32_w_unavailable(uint32_t *count);

/* ---- cross-lane cooperation (PROPOSAL surface) ----------------------------- */

/* Offered so the files lane's CloseHandle can route our handles: 1 when
 * `handle` was a snapshot handle (now closed), -1 when it is not ours
 * (mapping handles are process-lifetime objects and are never closed —
 * real kernel mappings outlive the closing thread's interest, but the
 * object record stays until reset, like the real object table). */
int d2r_kernel32_w_close_handle(uint32_t handle);

/* ---- host-side codepage helpers (CP1252, exported for tests) --------------- */

/* UTF-16LE guest string at `waddr` -> CP1252 bytes in `out` (no NUL).
 * At most `max_units` units are read; the string must terminate within
 * them. Unmappable units become '?'. Returns the byte count, or -1 when
 * the guest range is unreadable/unterminated or `out` is too small. */
int32_t d2r_kernel32_w_guest_wide_to_acp(d2r_memory *mem, uint32_t waddr,
                                         uint32_t max_units, char *out,
                                         uint32_t cap);

/* CP1252 string -> UTF-16LE guest buffer at `waddr`, NUL included.
 * `cap_units` bounds the output including the NUL. Returns 0, or -1 when
 * the string does not fit or the guest range is unwritable (the buffer is
 * then left untouched past the preflight failure). */
int d2r_kernel32_w_acp_to_guest_wide(d2r_memory *mem, uint32_t waddr,
                                     const char *s, uint32_t cap_units);

/* ---- stats / reset --------------------------------------------------------- */

typedef struct d2r_kernel32_w_stats {
    uint32_t mappings_created;   /* CreateFileMappingA/W success           */
    uint32_t views_mapped;       /* MapViewOfFile success                  */
    uint32_t flush_writebacks;   /* file-backed view bytes pushed to a file*/
    uint32_t snapshots_created;  /* CreateToolhelp32Snapshot success       */
    uint32_t bad_guest_pointer;  /* inputs/outputs failing validation      */
} d2r_kernel32_w_stats;

d2r_kernel32_w_stats d2r_kernel32_w_get_stats(void);

/* Tests / process teardown: drop every mapping, view and snapshot record
 * (mapping regions are released back to the arena when possible; a failed
 * release stays arena-owned, like misc lane datafiles). Does not touch the
 * dispatcher registry (use d2r_shim_reset()). */
void d2r_kernel32_w_reset(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_W_ADAPTERS_H */
