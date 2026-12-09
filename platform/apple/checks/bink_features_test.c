/* bink_features_test.c — tests DirectSound aux ring, ijl11/JPEG writer,
 * USER32 DIB scratch reuse, d2r_file_dup_slice, and (with FFmpeg) streaming
 * Bink playback + suspend clock-gap clamping. */
#define _POSIX_C_SOURCE 200809L
#define D2R_NO_WIN32_ALIASES 1

#include "d2r/address_space.h"
#include "d2r/audio_stub_adapters.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/dsound_adapters.h"
#include "d2r/ijl11_ordinals.h"
#include "d2r/kernel32_memory_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/user32shim.h"
#include "d2r/winshim.h"
#include "jpeg_writer.h"

#ifdef D2R_HAVE_BINK_PLAYER
#include "bink_player.h"
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_checks;
static int g_failures;

#define CHECK(cond)                                                         \
    do {                                                                    \
        g_checks++;                                                         \
        if (!(cond)) {                                                      \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            g_failures++;                                                   \
        }                                                                   \
    } while (0)

static void on_cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    fprintf(stderr, "TRAP pc=0x%08x: %s\n", pc, what ? what : "(null)");
    g_failures++;
}

static uint8_t g_pe[0x1600];
static uint32_t g_ijl_slot[3];
static void p16(uint32_t o, uint32_t v) { g_pe[o] = (uint8_t)v; g_pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFFu); p16(o + 2, v >> 16); }

static uint32_t build_min_pe(void) {
    memset(g_pe, 0, sizeof g_pe);
    g_pe[0] = 'M'; g_pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(g_pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014Cu); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102u);
    p16(opt, 0x010Bu); p32(opt + 16, 0x1000u); p32(opt + 28, 0x00400000u);
    p32(opt + 32, 0x1000u); p32(opt + 36, 0x200u); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000u); p32(opt + 60, 0x400u); p16(opt + 68, 3); p32(opt + 92, 16);

    memcpy(g_pe + sect, ".text", 5);
    p32(sect + 8, 0x1000u); p32(sect + 12, 0x1000u); p32(sect + 16, 0x200u);
    p32(sect + 20, 0x400u); p32(sect + 36, 0x60000020u);

    uint32_t s1 = sect + 40u;
    memcpy(g_pe + s1, ".rdata", 6);
    p32(s1 + 8, 0x1000u); p32(s1 + 12, 0x2000u); p32(s1 + 16, 0x1000u);
    p32(s1 + 20, 0x600u); p32(s1 + 36, 0x40000040u);
    g_pe[0x400] = 0xC3u;

    /* Minimal import table for ijl11.dll ordinals #2 (init), #3 (free), #5 (write). */
    const uint32_t RDATA = 0x2000u, RAW = 0x600u;
    const uint32_t desc = 0u, oft = 40u, ft = 64u, nm = 88u;
    static const uint32_t ords[3] = {2u, 3u, 5u};
    memcpy(g_pe + RAW + nm, "ijl11.dll", 10);
    p32(RAW + desc + 0u, RDATA + oft);
    p32(RAW + desc + 12u, RDATA + nm);
    p32(RAW + desc + 16u, RDATA + ft);
    for (uint32_t k = 0; k < 3u; ++k) {
        uint32_t thunk = 0x80000000u | ords[k];
        p32(RAW + oft + 4u * k, thunk);
        p32(RAW + ft + 4u * k, thunk);
        g_ijl_slot[k] = 0x00400000u + RDATA + ft + 4u * k;
    }
    p32(opt + 96u + 8u, RDATA + desc);
    p32(opt + 96u + 12u, 40u);
    return (uint32_t)sizeof g_pe;
}

static uint32_t call_stdcall(d2r_cpu *c, uint32_t target,
                             const uint32_t *args, uint32_t argc) {
    return d2r_call_guest(c, target, args, argc);
}

typedef struct jpg_capture {
    uint8_t *bytes;
    size_t   len;
    char     guest_path[128];
} jpg_capture;

static int test_jpg_writer(void *user, const char *guest_path,
                           const uint8_t *pixels, uint32_t width,
                           uint32_t height, uint32_t stride_bytes,
                           int is_bgr, int bottom_up, int quality) {
    jpg_capture *cap = user;
    snprintf(cap->guest_path, sizeof cap->guest_path, "%s", guest_path);
    free(cap->bytes);
    cap->bytes = NULL;
    cap->len = 0u;
    return d2r_jpeg_encode_rgb24(pixels, width, height, stride_bytes,
                                 is_bgr, bottom_up, quality,
                                 &cap->bytes, &cap->len);
}

static void test_dsound_aux(void) {
    d2r_dsound_aux_flush();
    CHECK(d2r_dsound_aux_queued_frames() == 0u);

    int16_t pcm[256 * 2];
    for (int i = 0; i < 256; ++i) {
        pcm[i * 2 + 0] = 16384;
        pcm[i * 2 + 1] = -8192;
    }
    CHECK(d2r_dsound_aux_push_s16(pcm, 256u) == 256u);
    CHECK(d2r_dsound_aux_queued_frames() == 256u);

    float out[128 * 2];
    d2r_dsound_set_paused(1);
    d2r_dsound_render(out, 128u);
    CHECK(fabsf(out[0]) < 1e-6f);
    CHECK(d2r_dsound_aux_queued_frames() == 256u); /* paused must not drain */

    d2r_dsound_set_paused(0);
    d2r_dsound_render(out, 128u);
    CHECK(fabsf(out[0] - 0.5f) < 0.01f);
    CHECK(fabsf(out[1] + 0.25f) < 0.01f);
    CHECK(d2r_dsound_aux_queued_frames() == 128u);

    d2r_dsound_aux_flush();
    CHECK(d2r_dsound_aux_queued_frames() == 0u);
}

static void test_user32_dib_reuse(d2r_memory *mem) {
    d2r_user32_reset();
    const uint32_t SCR = 0x11000000u;
    CHECK(d2r_mem_map(mem, SCR, 0x10000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    const uint32_t BMI = SCR;
    const uint32_t BITS_OUT = SCR + 0x800u;
    memset(d2r_mem_host_ptr(mem, BMI, 40u + 256u * 4u), 0, 40u + 256u * 4u);
    d2r_store32(mem, BMI + 0u, 40u, 0);
    d2r_store32(mem, BMI + 4u, 640u, 0);
    d2r_store32(mem, BMI + 8u, (uint32_t)-480, 0);
    d2r_store16(mem, BMI + 12u, 1u, 0);
    d2r_store16(mem, BMI + 14u, 8u, 0);
    d2r_store32(mem, BMI + 16u, 0u, 0);

    uint32_t hdc = d2r_GetDC(0u);
    CHECK(hdc != 0u);
    uint32_t first_bits = 0u;
    /* 100 * 307,200 bytes = 30.7 MB (> 16 MB scratch limit if leaked). */
    for (int i = 0; i < 100; ++i) {
        uint32_t dib = d2r_CreateDIBSection(mem, hdc, BMI, 0u, BITS_OUT, 0u, 0u);
        CHECK(dib != 0u);
        uint32_t bits = d2r_load32(mem, BITS_OUT, 0);
        if (i == 0) first_bits = bits;
        CHECK(bits == first_bits);
        CHECK(d2r_DeleteObject(dib) == 1);
    }
    (void)d2r_ReleaseDC(0u, hdc);
    d2r_user32_reset();
}

static void test_ijl11_and_file_slice(d2r_memory *mem, d2r_cpu *c) {
    uint32_t pe_len = build_min_pe();
    d2r_pe_image *img = NULL;
    CHECK(d2r_pe_load(mem, g_pe, pe_len, 0, &img) == 0 && img != NULL);
    d2r_dispatch_init(mem, NULL, 0);
    CHECK(d2r_dispatch_add_image(img) == 0);
    CHECK(d2r_register_ijl11() == 0);

    const uint32_t SCR = 0x12000000u;
    CHECK(d2r_mem_map(mem, SCR, 0x40000u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    const uint32_t JCP = SCR;
    const uint32_t PIX = SCR + 0x6000u;
    const uint32_t PATH = SCR + 0x16000u;

    uint8_t *rgb = d2r_mem_host_ptr(mem, PIX, 64u * 48u * 3u);
    for (uint32_t y = 0; y < 48u; ++y) {
        for (uint32_t x = 0; x < 64u; ++x) {
            size_t o = ((size_t)y * 64u + x) * 3u;
            rgb[o + 0] = (uint8_t)(x * 4u);
            rgb[o + 1] = (uint8_t)(y * 5u);
            rgb[o + 2] = (uint8_t)((x + y) * 2u);
        }
    }
    strcpy((char *)d2r_mem_host_ptr(mem, PATH, 64u), "Screenshot000.jpg");

    d2r_store32(mem, JCP + 0x04u, PIX, 0);
    d2r_store32(mem, JCP + 0x08u, 64u, 0);
    d2r_store32(mem, JCP + 0x0Cu, 48u, 0);
    d2r_store32(mem, JCP + 0x10u, 0u, 0);
    d2r_store32(mem, JCP + 0x18u, 1u /* IJL_RGB */, 0);
    d2r_store32(mem, JCP + 0x20u, PATH, 0);
    d2r_store32(mem, JCP + 0x50u, 90u, 0);

    uint32_t va_init = d2r_load32(mem, g_ijl_slot[0], 0);
    uint32_t va_free = d2r_load32(mem, g_ijl_slot[1], 0);
    uint32_t va_write = d2r_load32(mem, g_ijl_slot[2], 0);
    CHECK(va_init && va_write && va_free);

    /* Without writer: default honest failure unchanged. */
    d2r_ijl11_set_writer(NULL, NULL);
    CHECK(call_stdcall(c, va_init, &JCP, 1u) == D2R_IJL_OK);
    CHECK(call_stdcall(c, va_write, (uint32_t[2]){JCP, 8u}, 2u) == D2R_IJL_UNSUPPORTED_FUNCTION);
    CHECK(call_stdcall(c, va_free, &JCP, 1u) == D2R_IJL_OK);

    /* With writer: produces valid baseline JFIF JPEG. */
    jpg_capture cap = {0};
    d2r_ijl11_set_writer(test_jpg_writer, &cap);
    CHECK(call_stdcall(c, va_init, &JCP, 1u) == D2R_IJL_OK);
    CHECK(call_stdcall(c, va_write, (uint32_t[2]){JCP, 8u}, 2u) == D2R_IJL_OK);
    CHECK(call_stdcall(c, va_free, &JCP, 1u) == D2R_IJL_OK);
    CHECK(strcmp(cap.guest_path, "Screenshot000.jpg") == 0);
    CHECK(cap.bytes != NULL && cap.len > 256u);
    CHECK(cap.bytes[0] == 0xFFu && cap.bytes[1] == 0xD8u &&
          cap.bytes[2] == 0xFFu && cap.bytes[3] == 0xE0u);
    CHECK(cap.bytes[cap.len - 2u] == 0xFFu && cap.bytes[cap.len - 1u] == 0xD9u);
    free(cap.bytes);

    d2r_ijl11_set_writer(NULL, NULL);
    CHECK(call_stdcall(c, va_write, (uint32_t[2]){JCP, 8u}, 2u) == D2R_IJL_UNSUPPORTED_FUNCTION);

    /* File dup slice check on a temporary host root */
    char tmp_dir[] = "/tmp/d2r-slice-XXXXXX";
    CHECK(mkdtemp(tmp_dir) != NULL);
    char tmp_file[256];
    snprintf(tmp_file, sizeof tmp_file, "%s/test.bin", tmp_dir);
    FILE *tf = fopen(tmp_file, "wb");
    CHECK(tf != NULL);
    if (tf) {
        fwrite("0123456789ABCDEF", 1, 16, tf);
        fclose(tf);
    }
    d2r_file_set_root(tmp_dir);
    uint32_t fh = d2r_CreateFileA("C:\\test.bin", D2R_GENERIC_READ, 1u /* FILE_SHARE_READ */,
                                  D2R_OPEN_EXISTING, 0u);
    CHECK(fh != D2R_INVALID_HANDLE);
    CHECK(d2r_SetFilePointer(fh, 6, NULL, D2R_FILE_BEGIN) == 6u);
    int fd = -1;
    int64_t off = 0, sz = 0;
    CHECK(d2r_file_dup_slice(fh, &fd, &off, &sz) == 1);
    CHECK(fd >= 0 && off == 6 && sz == 10);
    uint8_t tail[11] = {0};
    CHECK(pread(fd, tail, 10, (off_t)off) == 10);
    CHECK(memcmp(tail, "6789ABCDEF", 10) == 0);
    close(fd);
    CHECK(d2r_CloseHandle(fh) == 1);
    d2r_file_set_root(NULL);
    unlink(tmp_file);
    rmdir(tmp_dir);

    d2r_dispatch_shutdown();
    d2r_pe_destroy(img);
}

#ifdef D2R_HAVE_BINK_PLAYER
static uint64_t g_fake_now_ns = 1000000000ULL;
static uint64_t fake_clock_ns(void *user) {
    (void)user;
    return g_fake_now_ns;
}

static void test_bink_optional_mpq(d2r_memory *mem, const char *game_dir) {
    char mpq_path[1024];
    snprintf(mpq_path, sizeof mpq_path, "%s/d2video.mpq", game_dir);
    FILE *f = fopen(mpq_path, "rb");
    if (!f) return; /* Private game data is optional on CI */

    /* Locate the first uncompressed BIKi header on a 512-byte sector boundary. */
    uint8_t buf[512];
    int64_t bik_off = -1;
    for (int64_t off = 0; off < 64LL * 1024LL * 1024LL; off += 512) {
        if (fread(buf, 1, sizeof buf, f) != sizeof buf) break;
        if (memcmp(buf, "BIKi", 4) == 0) {
            uint32_t w = (uint32_t)buf[20] | ((uint32_t)buf[21] << 8);
            uint32_t h = (uint32_t)buf[24] | ((uint32_t)buf[25] << 8);
            if (w == 640u && (h == 480u || h == 292u)) {
                bik_off = off;
                break;
            }
        }
    }
    fclose(f);
    if (bik_off < 0) return;

    CHECK(d2r_register_kernel32_memory() == 0);
    d2r_file_set_root(game_dir);
    uint32_t fh = d2r_CreateFileA("C:\\d2video.mpq", D2R_GENERIC_READ, 1u /* FILE_SHARE_READ */,
                                  D2R_OPEN_EXISTING, 0u);
    CHECK(fh != D2R_INVALID_HANDLE);
    CHECK(d2r_SetFilePointer(fh, (int32_t)bik_off, NULL, D2R_FILE_BEGIN) != D2R_INVALID_HANDLE);

    d2r_bink_player *bp = d2r_bink_player_create();
    CHECK(bp != NULL);
    g_fake_now_ns = 1000000000ULL;
    d2r_bink_player_set_clock(bp, fake_clock_ns, NULL);

    d2r_bink_playback pb;
    d2r_bink_player_get_callbacks(bp, &pb);
    uint32_t bink = pb.lifecycle.open(pb.lifecycle.context, mem, fh, 0x00800000u);
    CHECK(bink != 0u);
    uint32_t bw = d2r_load32(mem, bink + 0u, 0);
    uint32_t bh = d2r_load32(mem, bink + 4u, 0);
    uint32_t bf = d2r_load32(mem, bink + 8u, 0);
    CHECK(bw == 640u && (bh == 480u || bh == 292u) && bf > 10u);

    const uint32_t DST = 0x13000000u;
    CHECK(d2r_mem_map(mem, DST, 640u * 480u * 4u, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_dsound_aux_flush();

    /* Initial frame should not block, then wait() returns 1 until ~frame_ns elapses. */
    CHECK(pb.wait(pb.lifecycle.context, mem, bink) == 0);
    CHECK(pb.do_frame(pb.lifecycle.context, mem, bink) == 0);
    CHECK(pb.copy(pb.lifecycle.context, mem, bink, DST, (int32_t)(640u * 4u), bh, 0u, 0u, 2u) == 0);
    CHECK(pb.next(pb.lifecycle.context, mem, bink) == 0);
    CHECK(d2r_load32(mem, bink + 12u, 0) == 2u);
    CHECK(pb.wait(pb.lifecycle.context, mem, bink) == 1);

    /* Simulate a 5-second iOS background suspension: wait() must shift pacing rather than fast-forwarding. */
    g_fake_now_ns += 5000000000ULL;
    CHECK(pb.wait(pb.lifecycle.context, mem, bink) == 1);
    g_fake_now_ns += 50000000ULL;
    CHECK(pb.wait(pb.lifecycle.context, mem, bink) == 0);

    for (int k = 0; k < 4; ++k) {
        CHECK(pb.do_frame(pb.lifecycle.context, mem, bink) == 0);
        CHECK(pb.copy(pb.lifecycle.context, mem, bink, DST, (int32_t)(640u * 4u), bh, 0u, 0u, 2u) == 0);
        CHECK(pb.next(pb.lifecycle.context, mem, bink) == 0);
    }
    CHECK(d2r_dsound_aux_queued_frames() > 0u);

    pb.lifecycle.close(pb.lifecycle.context, mem, bink);
    CHECK(d2r_dsound_aux_queued_frames() == 0u);
    d2r_bink_player_destroy(bp);
    (void)d2r_CloseHandle(fh);
    d2r_file_set_root(NULL);
}
#endif

int main(int argc, char **argv) {
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    d2r_cpu_set_trap(on_cpu_trap, NULL);

    d2r_cpu c;
    CHECK(d2r_thread_setup_main(&c, mem) == 0);

    test_dsound_aux();
    test_user32_dib_reuse(mem);
    test_ijl11_and_file_slice(mem, &c);

#ifdef D2R_HAVE_BINK_PLAYER
    if (argc > 1 && argv[1] && argv[1][0])
        test_bink_optional_mpq(mem, argv[1]);
#else
    (void)argc; (void)argv;
#endif

    (void)d2r_mem_destroy(mem);
    printf("bink_features_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
