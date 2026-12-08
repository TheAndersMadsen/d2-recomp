/* d2r/kernel32_rsrc_adapters_test.c — auto-build entry for the wave-44
 * KERNEL32 resource + local-memory adapter tests.
 *
 * the make-runtime generic rule only builds runtime/src test files, while
 * this lane's canonical test lives at
 * tests/glm_wave2/kernel32_rsrc_adapters_test.c (the roster path; the
 * lng-reader lane documented the same Makefile constraint in
 * docs/fleet/LNG_READER.md). This file is a one-line include shim so
 * the test runs under the stock wildcard without a Makefile edit. */
#include "../../tests/glm_wave2/kernel32_rsrc_adapters_test.c"
