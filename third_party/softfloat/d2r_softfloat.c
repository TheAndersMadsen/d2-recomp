/* d2r_softfloat.c — single-translation-unit build of the vendored subset of
 * Berkeley SoftFloat 3e (see README.d2r.md).
 *
 * Not part of the SoftFloat distribution. Compiling this one file builds
 * every vendored source with the d2-recomp configuration (platform.h), so
 * consumers need no per-file rules. The upstream sources are unmodified;
 * three upstream constructs trip the project's -Wall -Wextra -Werror policy
 * (an intended switch fall-through in extF80_roundToInt.c and an unused
 * "packReturn" label in s_roundPackToF32.c / s_roundPackToF64.c), so exactly
 * those two diagnostics are silenced here, for this file only.
 *
 *   cc -std=c11 -Ithird_party/softfloat -c third_party/softfloat/d2r_softfloat.c
 */
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wunused-label"
#endif

#include "extF80_add.c"
#include "extF80_div.c"
#include "extF80_eq.c"
#include "extF80_eq_signaling.c"
#include "extF80_isSignalingNaN.c"
#include "extF80_le.c"
#include "extF80_le_quiet.c"
#include "extF80_lt.c"
#include "extF80_lt_quiet.c"
#include "extF80_mul.c"
#include "extF80_rem.c"
#include "extF80_roundToInt.c"
#include "extF80_sqrt.c"
#include "extF80_sub.c"
#include "extF80_to_f32.c"
#include "extF80_to_f64.c"
#include "extF80_to_i32.c"
#include "extF80_to_i32_r_minMag.c"
#include "extF80_to_i64.c"
#include "extF80_to_i64_r_minMag.c"
#include "f32_to_extF80.c"
#include "f64_to_extF80.c"
#include "i32_to_extF80.c"
#include "i64_to_extF80.c"
#include "s_add128.c"
#include "s_addMagsExtF80.c"
#include "s_approxRecip_1Ks.c"
#include "s_approxRecip32_1.c"
#include "s_approxRecipSqrt_1Ks.c"
#include "s_approxRecipSqrt32_1.c"
#include "s_commonNaNToExtF80UI.c"
#include "s_commonNaNToF32UI.c"
#include "s_commonNaNToF64UI.c"
#include "s_extF80UIToCommonNaN.c"
#include "s_f32UIToCommonNaN.c"
#include "s_f64UIToCommonNaN.c"
#include "s_le128.c"
#include "s_lt128.c"
#include "s_normRoundPackToExtF80.c"
#include "s_normSubnormalExtF80Sig.c"
#include "s_normSubnormalF32Sig.c"
#include "s_normSubnormalF64Sig.c"
#include "softfloat_raiseFlags.c"
#include "softfloat_state.c"
#include "s_propagateNaNExtF80UI.c"
#include "s_roundPackToExtF80.c"
#include "s_roundPackToF32.c"
#include "s_roundPackToF64.c"
#include "s_roundToI32.c"
#include "s_roundToI64.c"
#include "s_shiftRightJam128.c"
#include "s_shiftRightJam32.c"
#include "s_shiftRightJam64.c"
#include "s_shiftRightJam64Extra.c"
#include "s_shortShiftLeft128.c"
#include "s_shortShiftRightJam64.c"
#include "s_shortShiftRightJam64Extra.c"
#include "s_sub128.c"
#include "s_subMagsExtF80.c"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
