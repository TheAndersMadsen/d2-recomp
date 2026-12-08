/* d2r/teb.h — Thread Environment Block for the FS-segment emulation.
 *
 * Recompiled x86 code reaches per-thread state through FS-relative accesses
 * (SEH head at FS:[0x00], stack bounds, LastError, TlsGetValue-style slot
 * access, NtCurrentTeb at FS:[0x18]). There is no way to install a real FS
 * base on macOS/iOS user code, so the lifter rewrites every `fs:[off]`
 * operand into a field access on the d2r_teb returned by d2r_teb_current().
 * The offsets below are the x86 Win32 TEB layout and are what the lifter's
 * segment hook keys on.
 *
 * FS-base selection (production, two supported modes):
 *   1. Lifter rewrite (chosen): `mov eax, fs:[0x18]` becomes
 *      `mov eax, [d2r_teb_current() + 0x18]` via the emit table keyed by
 *      D2R_TEB_OFF_*. No real segment register exists on arm64; this is the
 *      portable route and is testable on Linux.
 *   2. Arena-resident TEBs: the platform shell places one d2r_teb per thread
 *      at a fixed linear address inside the d2r_memory arena and calls
 *      d2r_teb_install() on thread entry, so d2r_teb_current() returns the
 *      emulated address. `self` then carries the arena-linear TEB address,
 *      matching Windows bit-for-bit. Both modes share this header unchanged.
 *
 * Header-only: no windows.h, no pthreads, C11.
 */
#ifndef D2R_TEB_H
#define D2R_TEB_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* FS-relative offsets (x86 Win32 TEB). The lifter's segment hook maps
 * `fs:[X]` to the struct member at offset X; keep these in sync. */
#define D2R_TEB_OFF_EXCEPTION_LIST 0x0000u /* SEH chain head                 */
#define D2R_TEB_OFF_STACK_BASE     0x0004u /* high address of stack          */
#define D2R_TEB_OFF_STACK_LIMIT    0x0008u /* low  address of stack          */
#define D2R_TEB_OFF_SELF           0x0018u /* NtCurrentTeb(): linear &teb    */
#define D2R_TEB_OFF_PEB            0x0030u /* PEB linear address (0 on Apple)*/
#define D2R_TEB_OFF_LAST_ERROR     0x0034u /* LastErrorValue (GetLastError)  */
#define D2R_TEB_OFF_TLS_SLOTS      0x0E10u /* TlsSlots[64], 4 bytes each     */
#define D2R_TEB_OFF_TLS_EXPANSION  0x0F94u /* pointer, 0 (no expansion)      */
#define D2R_TEB_TLS_SLOT_COUNT     64u

/* Field layout mirrors the Windows x86 TEB at the offsets lifted code
 * touches; gaps are reserved padding, never read. */
typedef struct d2r_teb {
    /* 0x000 */ uint32_t exception_list;         /* FS:[0x00] SEH head      */
    /* 0x004 */ uint32_t stack_base;             /* FS:[0x04]               */
    /* 0x008 */ uint32_t stack_limit;            /* FS:[0x08]               */
    /* 0x00C */ uint32_t subsystem_tib;          /* FS:[0x0C]               */
    /* 0x010 */ uint32_t fiber_data;             /* FS:[0x10]               */
    /* 0x014 */ uint32_t arbitrary_user_pointer; /* FS:[0x14]               */
    /* 0x018 */ uint32_t self;                   /* FS:[0x18] = &teb        */
    /* 0x01C */ uint8_t  reserved_01c[0x30 - 0x1C];
    /* 0x030 */ uint32_t process_environment_block; /* FS:[0x30]           */
    /* 0x034 */ uint32_t last_error_value;       /* FS:[0x34] GetLastError  */
    /* 0x038 */ uint8_t  reserved_038[0xE10 - 0x38];
    /* 0xE10 */ uint32_t tls_slots[D2R_TEB_TLS_SLOT_COUNT]; /* FS:[0xE10]  */
    /* 0xF10 */ uint8_t  reserved_f10[0xF94 - 0xF10];
    /* 0xF94 */ uint32_t tls_expansion_slots;    /* FS:[0xF94] (0 = none)   */
    /* 0xF98 */ uint8_t  reserved_f98[8];
} d2r_teb;

#define D2R_TEB_OUT_OF_INDEXES 0xFFFFFFFFu /* Win32 TLS_OUT_OF_INDEXES     */

/* Per-thread TEB. First call in a thread binds a static thread-local TEB and
 * sets `self`; d2r_teb_install() overrides it with an arena-resident TEB
 * (mode 2 above) and returns the previous pointer (NULL if none). */
d2r_teb *d2r_teb_current(void);
d2r_teb *d2r_teb_install(d2r_teb *teb);

/* Win32 TLS: TlsAlloc/TlsFree are process-wide slot grants; TlsGet/SetValue
 * touch the calling thread's TEB slot. */
uint32_t d2r_TlsAlloc(void);
int      d2r_TlsFree(uint32_t idx);
void    *d2r_TlsGetValue(uint32_t idx);
int      d2r_TlsSetValue(uint32_t idx, void *value);

#ifdef __cplusplus
}
#endif

/* Layout guards — these are the contract with the lifter's segment hook. */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(offsetof(d2r_teb, exception_list) == D2R_TEB_OFF_EXCEPTION_LIST,
               "TEB FS:[0x00]");
_Static_assert(offsetof(d2r_teb, stack_base) == D2R_TEB_OFF_STACK_BASE, "TEB FS:[0x04]");
_Static_assert(offsetof(d2r_teb, stack_limit) == D2R_TEB_OFF_STACK_LIMIT, "TEB FS:[0x08]");
_Static_assert(offsetof(d2r_teb, self) == D2R_TEB_OFF_SELF, "TEB FS:[0x18]");
_Static_assert(offsetof(d2r_teb, process_environment_block) == D2R_TEB_OFF_PEB, "TEB FS:[0x30]");
_Static_assert(offsetof(d2r_teb, last_error_value) == D2R_TEB_OFF_LAST_ERROR, "TEB FS:[0x34]");
_Static_assert(offsetof(d2r_teb, tls_slots) == D2R_TEB_OFF_TLS_SLOTS, "TEB FS:[0xE10]");
_Static_assert(offsetof(d2r_teb, tls_expansion_slots) == D2R_TEB_OFF_TLS_EXPANSION, "TEB FS:[0xF94]");
_Static_assert(sizeof(d2r_teb) >= 0x0FA0u, "TEB size");
#endif

#endif /* D2R_TEB_H */
