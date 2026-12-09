/* d2r/kernel32_text_adapters.h — guest-import adapters for the KERNEL32
 * command-line / environment / code-page / locale / string-boot surface.
 *
 * d2r_register_kernel32_text() registers 28 native bodies with the
 * dispatcher (d2r_register_shim, KERNEL32.dll, stdcall). nargs below is the
 * stack DWORD count and equals metadata/win32-import-contracts.json
 * stack_bytes/4 for every row (tests/claude_wave4/ cross-checks this).
 *
 *   process text   GetCommandLineA, GetEnvironmentStrings (=A),
 *                  GetEnvironmentStringsW, FreeEnvironmentStringsA/W
 *   code pages     GetACP, GetOEMCP, IsValidCodePage, GetCPInfo,
 *                  MultiByteToWideChar, WideCharToMultiByte
 *   locale         GetUserDefaultLangID/LCID, GetSystemDefaultLangID/LCID,
 *                  GetLocaleInfoA/W, IsValidLocale, EnumSystemLocalesA
 *   string boot    LCMapStringA/W, GetStringTypeA/W, CompareStringA/W,
 *                  lstrlenA
 *   error state    GetLastError, SetLastError (TEB.LastErrorValue)
 *
 * Deliberately NOT registered here (other lanes own them):
 * GetEnvironmentVariableA/SetEnvironmentVariableA, GetVersion(ExA),
 * Get/SetStdHandle, OutputDebugStringA, GetPrivateProfileStringA,
 * GetProfileStringA, GetLogicalDriveStringsA, GetModuleFileNameA,
 * LoadStringA/CharNextA/CharLowerBuffA (USER32).
 *
 * Pointer rule: EVERY pointer parameter of the d2r_k32t_* functions is a
 * guest32 linear address in the d2r_memory arena (strings, buffers, CPINFO,
 * BOOL*). No host pointer is ever derived from a guest value without a
 * range check; the single exception on the host side is the d2r_memory
 * handle. Returned pointers (command line, environment block) are
 * arena-resident guest32 addresses. This differs from winshim.h, whose
 * "const char *" inputs are thunk-marshaled host copies: these adapters are
 * called straight from the dispatcher with the raw guest stack dwords.
 *
 * Fault policy: an unreadable/unwritable guest range raises the arena trap
 * (loud, like an access violation) and the call fails with
 * ERROR_NOACCESS (reads) or skips the store (writes). NULL where the Win32
 * contract forbids it fails with ERROR_INVALID_PARAMETER.
 *
 * Supported current contract: see docs/reversing/adapters/KERNEL32_TEXT.md.
 */
#ifndef D2R_KERNEL32_TEXT_ADAPTERS_H
#define D2R_KERNEL32_TEXT_ADAPTERS_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Extra Win32 error codes surfaced by these adapters (winshim.h has the
 * common ones: INVALID_PARAMETER 87, INSUFFICIENT_BUFFER 122,
 * NOT_ENOUGH_MEMORY 8). */
#define D2R_K32T_ERROR_CALL_NOT_IMPLEMENTED 120u
#define D2R_K32T_ERROR_NOACCESS             998u
#define D2R_K32T_ERROR_INVALID_FLAGS        1004u
#define D2R_K32T_ERROR_NO_UNICODE_TRANSLATION 1113u

/* Fixed process locale: en-US. */
#define D2R_K32T_LCID_EN_US 0x0409u

/* Register every adapter above. Call with guest threads quiescent, after
 * d2r_dispatch_init() and before guest execution (dispatch.h §contract 3).
 * Idempotent. Returns 0, or -1 if the dispatcher registry rejected one (the
 * earlier ones stay registered; the caller must treat that as fatal). */
int d2r_register_kernel32_text(void);

/* Registry introspection (tests, boot_imports_check-style tooling). */
uint32_t d2r_kernel32_text_count(void);
/* i < count: name, stack dwords, convention (always D2R_CONV_STDCALL). */
int d2r_kernel32_text_describe(uint32_t i, const char **name,
                               uint32_t *nargs, d2r_conv *conv);

/* Forget the bookkeeping of environment blocks handed to the guest (the
 * arena blocks themselves are not freed). Tests / process teardown. */
void d2r_kernel32_text_reset(void);

/* ---- guest32 implementations (what the registered shims call) ------------- */

uint32_t d2r_k32t_GetEnvironmentStringsA(d2r_memory *mem);
uint32_t d2r_k32t_GetEnvironmentStringsW(d2r_memory *mem);
int      d2r_k32t_FreeEnvironmentStringsA(d2r_memory *mem, uint32_t block);
int      d2r_k32t_FreeEnvironmentStringsW(d2r_memory *mem, uint32_t block);

uint32_t d2r_k32t_GetACP(void);   /* 1252 */
uint32_t d2r_k32t_GetOEMCP(void); /* 437  */
int      d2r_k32t_IsValidCodePage(uint32_t code_page);
int      d2r_k32t_GetCPInfo(d2r_memory *mem, uint32_t code_page,
                            uint32_t cpinfo);
int32_t  d2r_k32t_MultiByteToWideChar(d2r_memory *mem, uint32_t code_page,
                                      uint32_t flags, uint32_t src,
                                      int32_t cb_src, uint32_t dst,
                                      int32_t cch_dst);
/* Supports single-byte pages (1252, 437, 28591) with optional WC_COMPOSITECHECK
 * composition (Latin-1/CP1252 NFC pairs + WC_DISCARDNS/WC_DEFAULTCHAR/WC_SEPCHARS)
 * and UTF-8 (65001, rejecting WC_COMPOSITECHECK with 1004). Equal pointers -> 87. */
int32_t  d2r_k32t_WideCharToMultiByte(d2r_memory *mem, uint32_t code_page,
                                      uint32_t flags, uint32_t src,
                                      int32_t cch_src, uint32_t dst,
                                      int32_t cb_dst, uint32_t default_char,
                                      uint32_t used_default_char);

int32_t  d2r_k32t_GetLocaleInfo(d2r_memory *mem, uint32_t locale,
                                uint32_t lctype, uint32_t dst, int32_t cch,
                                int wide);
int      d2r_k32t_IsValidLocale(uint32_t locale, uint32_t flags);
/* Calls `callback` (guest stdcall LOCALE_ENUMPROCA) with "00000409". */
int      d2r_k32t_EnumSystemLocalesA(d2r_cpu *c, uint32_t callback,
                                     uint32_t flags);

int32_t  d2r_k32t_LCMapString(d2r_memory *mem, uint32_t locale,
                              uint32_t flags, uint32_t src, int32_t cch_src,
                              uint32_t dst, int32_t cch_dst, int wide);
int      d2r_k32t_GetStringType(d2r_memory *mem, uint32_t locale,
                                uint32_t info_type, uint32_t src,
                                int32_t cch_src, uint32_t char_type,
                                int wide);
/* CSTR_LESS_THAN 1 / CSTR_EQUAL 2 / CSTR_GREATER_THAN 3, 0 on failure.
 * Any negative comparison count scans to NUL (unlike conversion counts). */
int32_t  d2r_k32t_CompareString(d2r_memory *mem, uint32_t locale,
                                uint32_t flags, uint32_t s1, int32_t cch1,
                                uint32_t s2, int32_t cch2, int wide);
int32_t  d2r_k32t_lstrlenA(d2r_memory *mem, uint32_t str);

#ifdef __cplusplus
}
#endif
#endif /* D2R_KERNEL32_TEXT_ADAPTERS_H */
