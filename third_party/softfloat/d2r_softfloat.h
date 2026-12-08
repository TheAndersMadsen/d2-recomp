/* d2r_softfloat.h — the one header d2-recomp code includes for SoftFloat.
 *
 * Not part of the SoftFloat distribution. It applies the project
 * configuration (platform.h: FAST_INT64, per-thread state) before the
 * upstream softfloat.h, so the extF80_* declarations and the THREAD_LOCAL
 * qualifiers on softfloat_roundingMode / softfloat_exceptionFlags /
 * extF80_roundingPrecision match the definitions in d2r_softfloat.c.
 */
#ifndef D2R_SOFTFLOAT_H
#define D2R_SOFTFLOAT_H
#include "platform.h"
#include "softfloat.h"
#endif
