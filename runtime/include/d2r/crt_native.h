/* Guest-memory CRT operations. No host FILE, wchar_t, locale or PRNG state. */
#ifndef D2R_CRT_NATIVE_H
#define D2R_CRT_NATIVE_H
#include "d2r/cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum d2r_crt_op {
    D2R_CRT_MEMCPY, D2R_CRT_MEMMOVE, D2R_CRT_MEMSET, D2R_CRT_MEMCMP,
    D2R_CRT_MEMCHR, D2R_CRT_STRLEN, D2R_CRT_STRNLEN, D2R_CRT_STRCMP,
    D2R_CRT_STRNCMP, D2R_CRT_STRCPY, D2R_CRT_STRNCPY, D2R_CRT_STRCAT,
    D2R_CRT_STRNCAT, D2R_CRT_STRCHR, D2R_CRT_STRRCHR, D2R_CRT_STRSPN,
    D2R_CRT_STRCSPN, D2R_CRT_STRPBRK, D2R_CRT_STRSTR, D2R_CRT_STRREV,
    D2R_CRT_WCSLEN, D2R_CRT_WCSCMP, D2R_CRT_WCSNCMP, D2R_CRT_WCSCPY,
    D2R_CRT_WCSNCPY, D2R_CRT_WCSCHR, D2R_CRT_WCSRCHR,
    D2R_CRT_TOLOWER, D2R_CRT_TOUPPER, D2R_CRT_ISALPHA, D2R_CRT_ISDIGIT,
    D2R_CRT_ISSPACE, D2R_CRT_ISALNUM, D2R_CRT_STRICMP, D2R_CRT_STRNICMP,
    D2R_CRT_ATOL, D2R_CRT_STRTOL, D2R_CRT_STRTOUL,
    D2R_CRT_SPRINTF, D2R_CRT_VSPRINTF, D2R_CRT_SNPRINTF, D2R_CRT_VSNPRINTF,
    D2R_CRT_BSEARCH, D2R_CRT_MEMCPY_S, D2R_CRT_STRCPY_S,
    D2R_CRT_STRCAT_S, D2R_CRT_STRNCPY_S
} d2r_crt_op;

typedef struct d2r_crt_services {
    /* Restores ESP and returns guest EAX on normal completion. Cooperative
     * services must consume d2r_call_guest_ex's explicit outcome and retain
     * sticky stop; the result is ignored when stopped. d2r_call_guest remains
     * the legacy/unbound entry contract. */
    uint32_t (*call_guest)(d2r_cpu *, uint32_t, const uint32_t *, uint32_t);
} d2r_crt_services;

typedef struct d2r_crt_override {
    uint32_t address;
    const char *name;
    d2r_crt_op operation;
    uint32_t stack_args; /* fixed dwords, excludes return address */
} d2r_crt_override;

/* 1: handled, including sticky STOPPED without EAX/EIP/ESP return emulation.
 * Callers must check stop before continuing. On normal completion EAX holds
 * the result, EIP is popped and ESP += 4 (cdecl args remain).
 * 0: unsupported/precondition failed; guest registers and memory
 * are unchanged, so execute the original lifted function. Memory faults use
 * the arena trap contract. Call only verified function entries in the exact
 * 1.14b image; this module does not identify the loaded image for the caller.
 * Locale-sensitive operations require the image's unmodified C-locale flag.
 * Integer overflow, unsupported formatting (including ALL floating formats),
 * invalid-parameter cases and formatting beyond 4096 bytes stay lifted.
 * No qsort, rand, floating parse/format or libm override is provided.
 */
int d2r_crt_native_call(d2r_cpu *c, d2r_crt_op op,
                        const d2r_crt_services *services);
int d2r_crt_native_try(d2r_cpu *c, uint32_t address,
                       const d2r_crt_services *services);
const d2r_crt_override *d2r_crt_native_overrides(uint32_t *count);

/* Direct-call predicates: use the original lifted callee when zero. */
int d2r_crtn_atol(d2r_cpu *c);
int d2r_crtn_atol_alias(d2r_cpu *c);
int d2r_crtn_memset(d2r_cpu *c);
int d2r_crtn_sprintf(d2r_cpu *c);
int d2r_crtn_strncmp(d2r_cpu *c);
int d2r_crtn_strrchr(d2r_cpu *c);
int d2r_crtn_memcpy(d2r_cpu *c);
int d2r_crtn_vsprintf(d2r_cpu *c);
int d2r_crtn_vsnprintf(d2r_cpu *c);
int d2r_crtn_strncpy(d2r_cpu *c);
int d2r_crtn_snprintf(d2r_cpu *c);
int d2r_crtn_memmove(d2r_cpu *c);
int d2r_crtn_stricmp(d2r_cpu *c);
int d2r_crtn_tolower(d2r_cpu *c);
int d2r_crtn_toupper(d2r_cpu *c);
int d2r_crtn_strnicmp(d2r_cpu *c);
int d2r_crtn_strtol(d2r_cpu *c);
int d2r_crtn_strtoul(d2r_cpu *c);
int d2r_crtn_strpbrk(d2r_cpu *c);
int d2r_crtn_isalpha(d2r_cpu *c);
int d2r_crtn_isdigit(d2r_cpu *c);
int d2r_crtn_isspace(d2r_cpu *c);
int d2r_crtn_isalnum(d2r_cpu *c);
int d2r_crtn_strncat(d2r_cpu *c);
int d2r_crtn_strrev(d2r_cpu *c);
int d2r_crtn_strcspn(d2r_cpu *c);
int d2r_crtn_memcpy_s(d2r_cpu *c);
int d2r_crtn_strlen(d2r_cpu *c);
int d2r_crtn_strcmp(d2r_cpu *c);
int d2r_crtn_strcpy_s(d2r_cpu *c);
int d2r_crtn_strnlen(d2r_cpu *c);
int d2r_crtn_strcat_s(d2r_cpu *c);
int d2r_crtn_strncpy_s(d2r_cpu *c);

#ifdef __cplusplus
}
#endif
#endif
