/* platform.h — d2-recomp build configuration for Berkeley SoftFloat 3e.
 *
 * Not part of the SoftFloat distribution: this file replaces the per-target
 * build/<target>/platform.h that the upstream makefiles supply. Every
 * SoftFloat source includes it first. Settings:
 *   - little-endian hosts only (arm64 macOS/iOS/Linux, x86_64), as cpu.h;
 *   - INLINE is "static inline": the header helpers then need no external
 *     definitions, so -O0 builds link too;
 *   - gcc/clang builtins for count-leading-zeros and unsigned __int128;
 *   - SOFTFLOAT_FAST_INT64 so the extF80_* value API (not extF80M_*) exists;
 *   - per-thread rounding mode / exception flags / extF80 rounding
 *     precision (THREAD_LOCAL), because the game runs several threads.
 */
#ifndef D2R_SOFTFLOAT_PLATFORM_H
#define D2R_SOFTFLOAT_PLATFORM_H

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "third_party/softfloat: little-endian host required"
#endif
#if !defined(__SIZEOF_INT128__)
#error "third_party/softfloat: needs unsigned __int128 (gcc/clang, 64-bit)"
#endif

#define LITTLEENDIAN 1
#define INLINE static inline
#define SOFTFLOAT_BUILTIN_CLZ 1
#define SOFTFLOAT_INTRINSIC_INT128 1
#define THREAD_LOCAL _Thread_local
#ifndef SOFTFLOAT_FAST_INT64
#define SOFTFLOAT_FAST_INT64 1
#endif

#include "opts-GCC.h"

#endif /* D2R_SOFTFLOAT_PLATFORM_H */
