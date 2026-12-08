/* audio_deferred_adapters_test.c — authored tests for the default-boot
 * binding of the deferred DSOUND/ijl11 ordinals
 * (runtime/src/audio_deferred_adapters.c + the ijl11 lane registrar in
 * runtime/src/ijl11_adapters.c).
 *
 * The bodies behind the registrations have their own deep suites
 * (tests/claude_wave4/audio_stub_test.c, the IJL11_ABI tier); this file
 * pins the LANE contract: the exact verified 1.14b ordinals are bound,
 * the registrars refuse mangled constants, and re-registration is
 * last-wins-safe like every shim.
 *
 * Auto-build note: the generic make runtime rule links
 * runtime/src/audio_deferred_adapters*.c; the sibling bodies
 * (audio_stub_adapters.c, ijl11_adapters.c via the ijl11_ordinals.c
 * shim) are included in this TU (single-TU pattern of the rsrc lane
 * test). */
#include "../../runtime/src/cpu.c" /* first: carries _POSIX_C_SOURCE */
#include "../../runtime/src/pe_image.c"
#include "../../runtime/src/winshim.c"
#define g_unresolved g_adef_dispatch_unresolved
#include "../../runtime/src/dispatch.c"
#undef g_unresolved
/* the registered dsound bodies live in this TU (not matched by the
 * audio_deferred wildcard); the ijl11 bodies arrive through the
 * ijl11_ordinals.c include shim -> ijl11_adapters.c */
#include "../../runtime/src/audio_stub_adapters.c"
#include "../../runtime/src/ijl11_ordinals.c"

#include "d2r/audio_deferred_adapters.h"
#include "d2r/ijl11_ordinals.h"

#include <stdio.h>

static unsigned checks;
static unsigned failed;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            failed++;                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        } else {                                                           \
            checks++;                                                      \
        }                                                                  \
    } while (0)

#define CHECK_EQ(got, want)                                                \
    do {                                                                   \
        uint32_t g_ = (uint32_t)(got), w_ = (uint32_t)(want);              \
        if (g_ != w_) {                                                    \
            failed++;                                                      \
            printf("FAIL %s:%d: %s == %u (got %u)\n", __FILE__,            \
                   __LINE__, #got, w_, g_);                                \
        } else {                                                           \
            checks++;                                                      \
        }                                                                  \
    } while (0)

/* The deferred table audio_stub_adapters.c documents (the lane's own
 * honesty record): these five ordinals were the opt-in gap before this
 * lane existed. The registrar must bind exactly them. */
static void test_deferred_surface(void) {
    CHECK_EQ(d2r_audio_stub_deferred_count(), 5);
    {
        const d2r_audio_stub_deferred *d0 =
            d2r_audio_stub_deferred_at(0);
        CHECK(d0 != NULL);
        CHECK(d0->ordinal == 1); /* dsound create */
        CHECK(d2r_audio_stub_deferred_at(1)->ordinal == 2);
        CHECK(d2r_audio_stub_deferred_at(2)->ordinal == 2); /* ijl init */
        CHECK(d2r_audio_stub_deferred_at(3)->ordinal == 3); /* ijl free */
        CHECK(d2r_audio_stub_deferred_at(4)->ordinal == 5); /* ijl write */
    }
}

static void test_registration(void) {
    /* the pinned 1.14b mapping registers cleanly (both lanes) */
    CHECK_EQ(d2r_register_ijl11(), 0);
    CHECK_EQ(d2r_register_audio_deferred(), 0);
    /* last-wins re-registration stays successful (shim contract) */
    CHECK_EQ(d2r_register_ijl11(), 0);
    CHECK_EQ(d2r_register_audio_deferred(), 0);
    /* guard rails of the underlying registrars: zero / duplicate
     * ordinals are refused, so the lane constants can never silently
     * collapse onto one another */
    CHECK_EQ(d2r_register_audio_stub_dsound_ordinals(0, 2), (uint32_t)-1);
    CHECK_EQ(d2r_register_audio_stub_dsound_ordinals(1, 0), (uint32_t)-1);
    CHECK_EQ(d2r_register_audio_stub_dsound_ordinals(2, 2), (uint32_t)-1);
    CHECK_EQ(d2r_register_audio_stub_ijl11_ordinals(0, 3, 5),
             (uint32_t)-1);
    CHECK_EQ(d2r_register_audio_stub_ijl11_ordinals(2, 2, 5),
             (uint32_t)-1);
    CHECK_EQ(d2r_register_audio_stub_ijl11_ordinals(2, 3, 2),
             (uint32_t)-1);
    /* the honest mapping still lands after the negatives */
    CHECK_EQ(d2r_register_audio_stub_dsound_ordinals(1, 2), 0);
    CHECK_EQ(d2r_register_audio_stub_ijl11_ordinals(2, 3, 5), 0);
    d2r_shim_reset();
}

int main(void) {
    test_deferred_surface();
    test_registration();
    printf("audio_deferred_adapters: %u checks, %u failed\n", checks,
           failed);
    return failed ? 1 : 0;
}
