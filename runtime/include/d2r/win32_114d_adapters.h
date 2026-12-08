/* d2r/win32_114d_adapters.h — guest-ABI import adapters for the 21 Win32
 * imports introduced by Diablo II 1.14d Game.exe beyond the 1.14b/kernel32_w
 * surface:
 *
 *   KERNEL32  CreateEventW, CreateFileW, CreateProcessW, GetProcessId,
 *             OpenProcess, OpenThread, RtlCaptureContext, IsBadStringPtrA
 *   ADVAPI32  AllocateAndInitializeSid, CheckTokenMembership
 *   WINTRUST  WinVerifyTrust
 *   CRYPT32   CertFreeCertificateContext, CertFindCertificateInStore,
 *             CryptMsgGetParam, CryptQueryObject, CertCloseStore,
 *             CryptMsgClose, CertGetNameStringW
 *   PSAPI     GetModuleInformation, GetModuleFileNameExA
 *   SHELL32   ShellExecuteA
 *
 * Every adapter is a d2r_shim_fn registered through d2r_register_shim_ex()
 * (__stdcall, nargs = catalogue stack_bytes / 4). Guest pointers are 32-bit
 * linear addresses in the d2r_memory arena validated via d2r_mem_can_access()
 * and accessed only through the guarded load/store helpers; unreadable or
 * unwritable guest buffers return Win32 failure status (ERROR_NOACCESS /
 * TRUE for IsBadStringPtrA) instead of faulting the host.
 *
 * Link note: CreateEventW delegates through d2r_kernel32_sync_table() so
 * wide-created events live in kernel32_sync's handle table and interoperate
 * with WaitForSingleObject / SetEvent / ResetEvent / OpenEventA / CloseHandle.
 * CreateFileW canonicalizes guest paths through d2r_kernel32_files_full_path()
 * and opens through d2r_CreateFileA(). Combined builds link both lanes; unit
 * tests link kernel32_sync_adapters.c and kernel32_files_adapters.c alongside
 * this module.
 */
#ifndef D2R_WIN32_114D_ADAPTERS_H
#define D2R_WIN32_114D_ADAPTERS_H

#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Number of imports registered by d2r_register_win32_114d(). */
#define D2R_WIN32_114D_SHIM_COUNT 21u

/* Win32 / HRESULT / NTSTATUS constants used by the 1.14d adapters. */
#define D2R_W114D_ERROR_CALL_NOT_IMPLEMENTED 120u
#define D2R_W114D_E_INVALIDARG               0x80070057u
#define D2R_W114D_TRUST_E_NOSIGNATURE        0x800B0100u
#define D2R_W114D_CRYPT_E_NOT_FOUND          0x80092004u
#define D2R_W114D_CRYPT_E_NO_MATCH           0x80092009u
#define D2R_W114D_SE_ERR_FNF                 2u
#define D2R_W114D_SE_ERR_ACCESSDENIED        5u

/* x86 structure sizes validated by RtlCaptureContext and GetModuleInformation. */
#define D2R_W114D_X86_CONTEXT_SIZE    716u /* sizeof(CONTEXT) on x86 (0x2CC) */
#define D2R_W114D_X86_MODULEINFO_SIZE 12u  /* sizeof(MODULEINFO) on x86      */

/* x86 CONTEXT_i386 | CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_SEGMENTS. */
#define D2R_W114D_CONTEXT_FLAGS 0x00010007u

/* Deterministic non-NULL synthetic SID token written by
 * AllocateAndInitializeSid and accepted by CheckTokenMembership / FreeSid.
 * Matches D2R_ADVAPI_FAKE_SID in d2r/advapi_adapters.h. */
#define D2R_W114D_FAKE_SID 0x53494421u

/* One registered import (for tests, coverage checks and diagnostics). */
typedef struct d2r_win32_114d_entry {
    const char    *dll;    /* canonical DLL basename ("KERNEL32.dll", ...)   */
    const char    *name;   /* exact import symbol name                       */
    uint32_t       nargs;  /* stack dwords (catalogue stack_bytes / 4)       */
    d2r_conv       conv;   /* always D2R_CONV_STDCALL                        */
    d2r_shim_level level;  /* declared HLE body grade                        */
} d2r_win32_114d_entry;

/* Return the static inventory table of all 21 registered imports. */
const d2r_win32_114d_entry *d2r_win32_114d_entries(uint32_t *count);

/* Register all 21 1.14d Win32 shims with the dispatcher. Process setup only:
 * call while guest threads are quiescent, after d2r_dispatch_init() and
 * before guest execution. Idempotent. Returns 0, or -1 if any registration
 * was rejected. */
int d2r_register_win32_114d(d2r_memory *mem);

/* Diagnostics counters (atomic, safe to read across threads). */
typedef struct d2r_win32_114d_stats {
    uint32_t events_created;    /* CreateEventW successes                    */
    uint32_t files_opened;      /* CreateFileW successes                     */
    uint32_t contexts_captured; /* RtlCaptureContext successes               */
    uint32_t sids_allocated;    /* AllocateAndInitializeSid successes        */
    uint32_t token_checks;      /* CheckTokenMembership successes            */
    uint32_t refused_calls;     /* bounded refusals (process/trust/crypt/sh) */
    uint32_t bad_guest_pointer; /* guest buffers rejected before access      */
} d2r_win32_114d_stats;

d2r_win32_114d_stats d2r_win32_114d_get_stats(void);

/* Reset all lane statistics (tests / teardown). Does not touch dispatcher
 * registrations (use d2r_shim_reset()). */
void d2r_win32_114d_reset(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_WIN32_114D_ADAPTERS_H */
