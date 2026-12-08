/* Source-only boundary evidence, not a cinematic playback test.
 * Reuse the authored driver's dispatch/guest-stack and helper-capture fixture.
 * Its alternate main remains compiled but is not run. No game bytes required.
 * Link d2gfx_driver.c + address_space.c with -pthread -lm. */
#define main d2r_existing_driver_fixture_main
#include "../../runtime/src/d2gfx_driver_test.c"
#undef main

int main(void) {
    setup();
    test_install();
    CHECK(rd(D2R_D2GFX_MODE_TABLE + 4u * 4u) == 0x72D390u);
    wr(D2R_D2GFX_ACTIVE_PTR, rd(D2R_D2GFX_MODE_TABLE + 4u));
    CHECK(slot(1, SETTINGS, HELPERS, NOSTACK) == 1);
    g_nrec = 0;
    CHECK(slot(3, 1, 0, NOSTACK) == 1);
    const rec *published = find_rec(H0, 0);
    CHECK(published && published->ecx == D2R_D2GFX_FB_VA &&
          published->edx == 640 && published->a[0] == 480);
    d2r_d2gfx_info info;
    d2r_d2gfx_get_info(&info);
    CHECK(info.fb_va == D2R_D2GFX_FB_VA && info.width == 640 && info.height == 480);
    /* Native allocation exists, but is indexed; no fabricated packed buffer. */
    d2r_store8(M, info.fb_va, 7, 0);
    for (uint32_t i = 0; i < 20; ++i) d2r_store8(M, OUT_VA + i, 0xA5, 0);
    for (uint32_t s = 13; s <= 18; ++s)
        CHECK(slot(s, OUT_VA, 0, S(OUT_VA)) == 0);
    for (uint32_t i = 0; i < 20; ++i)
        CHECK(d2r_load8(M, OUT_VA + i, 0) == 0xA5);
    CHECK(d2r_load8(M, info.fb_va, 0) == 7);

    cap capture = {0};
    d2r_video_backend backend = {"boundary-capture", &capture, cap_create,
        cap_destroy, cap_palette, cap_upload, cap_present};
    d2r_d2gfx_set_backend(&backend);
    wr(PAL_VA + 7u * 4u, 0x00332211u);
    slot(28, PAL_VA, 0, NOSTACK);
    CHECK(slot(8, 0, 0, NOSTACK) == 1);
    CHECK(capture.uploads == 1 && capture.presents == 1);
    CHECK(capture.pix && capture.pix[0] == d2r_rgba_pack(0x11, 0x22, 0x33, 255));
    CHECK(d2r_load8(M, info.fb_va, 0) == 7);

    g_nrec = 0;
    CHECK(slot(9, 1, 2, NOSTACK) == 1);
    const rec *cleared = find_rec(H0, 0);
    published = find_rec(H0, 1);
    CHECK(cleared && cleared->ecx == 0 && cleared->edx == 0);
    CHECK(published && published->ecx == info.fb_va && published->edx == 800 &&
          published->a[0] == 600);
    CHECK(slot(4, 0, 0, NOSTACK) == 1);
    d2r_d2gfx_get_info(&info);
    CHECK(info.fb_va == 0);
    CHECK(d2r_mem_is_mapped(M, D2R_D2GFX_FB_VA, 800u * 600u));
    CHECK(slot(8, 0, 0, NOSTACK) == 0);
    d2r_d2gfx_set_backend(NULL);
    free(capture.pix);
    d2r_d2gfx_uninstall(M);
    CHECK(d2r_mem_is_mapped(M, D2R_D2GFX_FB_VA, 800u * 600u));
    d2r_dispatch_shutdown();
    CHECK(d2r_mem_destroy(M) == 0);
    CHECK(g_traps == 0);
    printf("graphics boundary: %d/%d checks passed\n", g_checks - g_fail, g_checks);
    puts("scope: native indexed publication / cinematic stubs / palette present / stale mapped storage; no Glide lock or playback proof");
    return g_fail ? 1 : 0;
}
