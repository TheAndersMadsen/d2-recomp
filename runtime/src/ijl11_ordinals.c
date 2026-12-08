/* d2r/ijl11_ordinals.c — backward-compat include shim. The ijl11 honest
 * failure bodies + the default-boot lane registrar now live in
 * runtime/src/ijl11_adapters.c (boot lane "ijl11", impl-seams wave 44:
 * the orphan TU is what left ijl11!#2/#3/#5 unbound in the boot
 * preflight). One-line shim, kernel32_rsrc_adapters_test.c pattern.
 * Do NOT link ijl11_ordinals.c and ijl11_adapters.c into one binary. */
#include "ijl11_adapters.c"
