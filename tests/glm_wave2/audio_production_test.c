/* tests/glm_wave2/audio_production_test.c — production-path audio evidence
 * for the shipped host-side audio stack (wave 44 glm2-audio-evidence lane).
 *
 * Composes the three production modules exactly as the shipped lanes do —
 * RIFF WAVE asset decode (runtime/src/wavfile.c), the deterministic software
 * mixer (runtime/src/mixer.c) and the registered audio stub adapter lane
 * (runtime/src/audio_stub_adapters.c) — in one process, with every guest
 * import call going through the REAL dispatcher (thunk lookup, contract
 * gate, stdcall stack cleanup) of a synthetic PE, and every PCM byte
 * authored here. No Blizzard bytes, no device audio, no SDL: this is the
 * host-side production path, which is what platform/host/sdl_audio.c pulls
 * from.
 *
 * What is proved:
 *   1. the production registration calls (d2r_register_audio_stubs,
 *      d2r_register_audio_stub_dsound_ordinals) install the lane and bind
 *      guest DSOUND.dll ordinal calls through the real dispatcher to the
 *      published failure stubs: DSERR_NODRIVER / E_INVALIDARG HRESULTs in
 *      EAX, *ppDS zeroed exactly when the stub says so, stdcall stack
 *      balance to the byte, diagnostic counters exact, no CPU trap — the
 *      guest-facing audio start path is the documented stub while the host
 *      PCM engine renders below it;
 *   2. authored WAV bytes (PCM16 mono 22050 Hz + PCM16 stereo 48000 Hz,
 *      with an unknown odd-sized LIST chunk and pad byte in the chunk walk)
 *      decode through d2r_wav_parse and attach to the mixer as a looping
 *      whole-buffer sample voice and a one-shot streaming voice pulled
 *      through the production stream-read callback;
 *   3. a bounded, deterministic run of 32 render cycles of 240 frames (the
 *      exact d2r_mixer_render float path) hashes to exact pinned FNV-1a
 *      constants — full-run and first-cycle — and the voice census is exact
 *      per cycle (the 720-frame stream retires with cycle 3, the looping
 *      sample voice persists); the s16 device-format path
 *      d2r_mixer_render_s16 hashes to its own pinned constant;
 *   4. contract-exact gain endpoints no FP contraction can perturb: volume
 *      -100 dB renders exact +0.0f everywhere, master -100 dB likewise,
 *      hard-right pan leaves the left channel exactly +0.0f with a nonzero
 *      right;
 *   5. lifecycle idempotence: voice stop retires at the next render pass,
 *      re-stop gets D2R_MIXER_ERR_HANDLE, stop_all twice is quiescent, and
 *      restarting the same authored WAV reproduces the first-cycle hash
 *      bit-for-bit;
 *   6. corrupt WAVs are rejected cleanly (FORMAT/CORRUPT/TRUNCATED/
 *      UNSUPPORTED, *out stays NULL) and the production render path with
 *      zero voices is exact silence.
 *
 * Determinism: with -ffp-contract=off every float op in the render path is
 * a correctly-rounded IEEE operation (the mixer is libm-free), so the
 * pinned hashes are bit-identical for gcc and clang on any IEEE platform.
 *
 * Exact link set — the shipped audio lanes' closure, nothing invented
 * (AUDIO_STUB_TEST_SRC from the Makefile plus the generic runtime rule's
 * mixer.c / wavfile.c / address_space.c; the two TEB fakes stand in for
 * winshim.c exactly as the shipped tests/claude_wave4/audio_stub_test.c):
 *
 *   tests/glm_wave2/audio_production_test.c
 *   runtime/src/audio_stub_adapters.c runtime/src/dispatch.c
 *   runtime/src/cpu.c runtime/src/pe_image.c runtime/src/address_space.c
 *   runtime/src/mixer.c runtime/src/wavfile.c
 *
 * Reproduce (repository root, unique output dir per run):
 *
 *   out=$(mktemp -d build/glm2-audio-evidence/run-XXXXXXXX); mkdir -p "$out"
 *   for cc in gcc clang; do
 *     $cc -std=c11 -O0 -g -Wall -Wextra -Werror -ffp-contract=off \
 *         -Iruntime/include -o "$out/$cc" \
 *         tests/glm_wave2/audio_production_test.c \
 *         runtime/src/audio_stub_adapters.c runtime/src/dispatch.c \
 *         runtime/src/cpu.c runtime/src/pe_image.c \
 *         runtime/src/address_space.c runtime/src/mixer.c \
 *         runtime/src/wavfile.c -pthread -lm
 *     timeout 60s "$out/$cc"
 *   done
 *
 * `--print-hashes` prints the computed FNV-1a constants instead of
 * asserting them (regeneration aid; every other check still runs).
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "d2r/address_space.h"
#include "d2r/audio_stub_adapters.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/mixer.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/wavfile.h"

/* ---- fakes for winshim's TEB accessors (dispatch.c links against them),
 * exactly as in the shipped tests/claude_wave4/audio_stub_test.c ---------- */
static _Thread_local d2r_teb *fake_teb;
d2r_teb *d2r_teb_current(void) { return fake_teb; }
d2r_teb *d2r_teb_install(d2r_teb *teb) {
    d2r_teb *prev = fake_teb;
    fake_teb = teb;
    return prev;
}

/* ---- check harness ------------------------------------------------------- */
static int g_checks, g_failures, g_print;

#define CHECK(cond)                                                          \
    do {                                                                     \
        g_checks++;                                                          \
        if (!(cond)) {                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)
#define CHECK_EQ(got, want)                                                  \
    do {                                                                     \
        uint32_t g_ = (uint32_t)(got), w_ = (uint32_t)(want);                \
        if (g_ != w_) {                                                      \
            printf("FAIL %s:%d: %s = %u, want %u\n",                         \
                   __FILE__, __LINE__, #got, g_, w_);                        \
            g_failures++;                                                    \
        }                                                                    \
        g_checks++;                                                          \
    } while (0)

/* 32-bit FNV-1a, same shape as the shipped dc6/dcc/dt1 test oracles. */
static uint32_t fnv1a(const void *p, size_t n)
{
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}

/* Hash oracle: assert against the pinned constant, or print the computed
 * value when regenerating constants with --print-hashes. */
static void check_hash(const char *what, uint32_t got, uint32_t want)
{
    if (g_print)
        printf("hash %-16s %08x\n", what, got);
    CHECK_EQ(got, want);
}

/* ---- authored WAV construction (synthetic bytes only) -------------------- */
static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, uint32_t v)
{
    put16(p, (uint16_t)(v & 0xFFFFu));
    put16(p + 2, (uint16_t)(v >> 16));
}

/* Deterministic linear-congruential pattern: irregular values, no game
 * data, identical on every run and platform. */
static uint32_t lcg_state = 0x12345678u;
static uint32_t lcg(void)
{
    lcg_state = lcg_state * 1103515245u + 12345u;
    return lcg_state >> 8;
}

#define MONO_FRAMES   256u
#define MONO_RATE     22050u
#define STEREO_FRAMES 720u                    /* exactly 3 render cycles */
#define STEREO_RATE   48000u

static uint32_t g_mono[MONO_FRAMES];
static uint32_t g_stereo_l[STEREO_FRAMES], g_stereo_r[STEREO_FRAMES];

static void author_samples(void)
{
    uint32_t i;
    for (i = 0; i < MONO_FRAMES; i++)
        g_mono[i] = lcg() % 6000u;
    for (i = 0; i < STEREO_FRAMES; i++) {
        g_stereo_l[i] = lcg() % 4000u;
        g_stereo_r[i] = (g_stereo_l[i] * 3u + i * 7u) % 5000u;
    }
}

static int16_t mono_sample(uint32_t i)
{
    return (int16_t)(g_mono[i] - 3000u);      /* -3000 .. 2999 */
}
static int16_t stereo_l(uint32_t i)
{
    return (int16_t)(g_stereo_l[i] - 2000u);  /* -2000 .. 1999 */
}
static int16_t stereo_r(uint32_t i)
{
    return (int16_t)(g_stereo_r[i] - 2500u);  /* -2500 .. 2499 */
}

/* Build a real 16-bit PCM RIFF file: fmt + an unknown odd-sized LIST chunk
 * (exercises skip + pad byte) + data. Returns the total byte count. */
static size_t build_wav_pcm16(uint8_t *buf, size_t cap, uint16_t channels,
                              uint32_t rate, const int16_t *interleaved,
                              uint32_t frames)
{
    const uint32_t data_bytes = frames * (uint32_t)channels * 2u;
    const uint32_t list_bytes = 5u;           /* odd: forces a pad byte */
    const uint32_t riff_bytes = 4u /* "WAVE" */ + 8u + 16u + 8u + list_bytes +
                                1u + 8u + data_bytes;
    size_t o = 0;
    uint32_t i;

    if (cap < 12u + (size_t)riff_bytes)
        return 0;

    memcpy(buf + o, "RIFF", 4); o += 4;
    put32(buf + o, riff_bytes); o += 4;
    memcpy(buf + o, "WAVE", 4); o += 4;
    memcpy(buf + o, "fmt ", 4); o += 4;
    put32(buf + o, 16); o += 4;
    put16(buf + o, D2R_WAV_TAG_PCM); o += 2;
    put16(buf + o, channels); o += 2;
    put32(buf + o, rate); o += 4;
    put32(buf + o, rate * (uint32_t)channels * 2u); o += 4;   /* byte rate */
    put16(buf + o, (uint16_t)(channels * 2u)); o += 2;        /* align */
    put16(buf + o, 16); o += 2;                               /* bits */
    memcpy(buf + o, "LIST", 4); o += 4;
    put32(buf + o, list_bytes); o += 4;
    memcpy(buf + o, "INFO", 4); o += 4;
    buf[o++] = 0x2A;
    buf[o++] = 0x00;                          /* pad byte */
    memcpy(buf + o, "data", 4); o += 4;
    put32(buf + o, data_bytes); o += 4;
    for (i = 0; i < frames * (uint32_t)channels; i++) {
        put16(buf + o, (uint16_t)interleaved[i]);
        o += 2;
    }
    return o;
}

static void build_mono_interleaved(int16_t *dst, uint32_t frames)
{
    uint32_t i;
    for (i = 0; i < frames; i++)
        dst[i] = mono_sample(i);
}

static void build_stereo_interleaved(int16_t *dst, uint32_t frames)
{
    uint32_t i;
    for (i = 0; i < frames; i++) {
        dst[2 * i] = stereo_l(i);
        dst[2 * i + 1] = stereo_r(i);
    }
}

/* ---- dispatcher / PE scaffolding (shipped audio_stub_test pattern) ------- */
#define BASE  0x00400000u
#define RDATA 0x2000u
#define RAW   0x600u                        /* file offset of .rdata */
#define DATA  0x10000000u
#define OUT_VA (DATA + 0x100u)
#define UNMAPPED 0x50000000u
#define CALLBACK_VA 0x00401234u             /* never invoked */

/* HRESULT arithmetic: MAKE_HRESULT(severity=1, facility, code). */
#define HR(fac, code) (0x80000000u | ((uint32_t)(fac) << 16) | (uint32_t)(code))
#define EXP_INVALIDARG  0x80070057u
#define EXP_DS_NODRIVER HR(0x878, 120)      /* DSERR_NODRIVER */

/* Wave34-shaped catalogue: dsound #1 = stdcall/12, #2 = stdcall/8. */
static const d2r_import_contract g_contracts[] = {
    {"dsound.dll", NULL, 1, D2R_CONTRACT_STDCALL, 12},
    {"dsound.dll", NULL, 2, D2R_CONTRACT_STDCALL, 8},
};

static uint8_t pe[0x1600];
static uint32_t imp_slot[2];                /* IAT VAs of dsound #1 / #2 */

/* One DLL (dsound.dll), two ordinal imports (#1 create, #2 enumerate).
 * Header layout mirrors the proven synthetic PE of the shipped
 * tests/claude_wave4/audio_stub_test.c (identities only, no Blizzard
 * bytes). */
static void p16(uint32_t o, uint16_t v)
{
    pe[o] = (uint8_t)v;
    pe[o + 1] = (uint8_t)(v >> 8);
}
static void w32(uint32_t o, uint32_t v)
{
    p16(o, (uint16_t)(v & 0xFFFFu));
    p16(o + 2, (uint16_t)(v >> 16));
}

static void build_pe(void)
{
    const uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    /* .rdata layout: OFT, FT, dll name, import descriptors */
    const uint32_t oft = 0x00u, ft = 0x10u, nm = 0x20u, desc = 0x30u;
    uint32_t i;

    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z';
    w32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    p16(coff, 0x014C);                      /* i386 */
    p16(coff + 2, 2);                       /* 2 sections */
    p16(coff + 16, 224);                    /* optional header size */
    p16(coff + 18, 0x0102);                 /* PE32 */
    p16(opt, 0x010B);                       /* PE32 optional magic */
    w32(opt + 16, 0x1000);                  /* AddressOfEntryPoint */
    w32(opt + 28, BASE);                    /* ImageBase */
    w32(opt + 32, 0x1000);                  /* SectionAlignment */
    w32(opt + 36, 0x200);                   /* FileAlignment */
    p16(opt + 40, 4);                       /* major OS version */
    p16(opt + 48, 4);                       /* major subsystem version */
    w32(opt + 56, 0x3000);                  /* SizeOfImage */
    w32(opt + 60, 0x400);                   /* SizeOfHeaders */
    p16(opt + 68, 3);                       /* Subsystem console */
    w32(opt + 92, 16);                      /* NumberOfRvaAndSizes */
    w32(opt + 96 + 8, RDATA + desc);        /* import directory VA */
    w32(opt + 96 + 12, 40);                 /* import directory size */

    {
        static const struct {
            const char *n; uint32_t va, raw, rawsz, chars;
        } s[2] = {
            {".text",  0x1000, 0x400, 0x200, 0x60000020u},
            {".rdata", RDATA,  RAW,   0x1000, 0x40000040u},
        };
        for (i = 0; i < 2; i++) {
            const uint32_t o = sect + 40u * i;
            memcpy(pe + o, s[i].n, strlen(s[i].n));
            w32(o + 8, 0x1000);             /* virtual size */
            w32(o + 12, s[i].va);
            w32(o + 16, s[i].rawsz);
            w32(o + 20, s[i].raw);
            w32(o + 36, s[i].chars);
        }
    }
    pe[0x400] = 0xC3;                       /* .text: one ret */

    w32(RAW + desc + 0, RDATA + oft);       /* OriginalFirstThunk */
    w32(RAW + desc + 12, RDATA + nm);       /* Name */
    w32(RAW + desc + 16, RDATA + ft);       /* FirstThunk */
    memcpy(pe + RAW + nm, "dsound.dll", 11);
    for (i = 0; i < 2; i++) {
        const uint32_t thunk = 0x80000000u | (i + 1u);   /* ordinal i+1 */
        w32(RAW + oft + 4 * i, thunk);
        w32(RAW + ft + 4 * i, thunk);
        imp_slot[i] = BASE + RDATA + ft + 4 * i;
    }
}

/* Hand-written "lifted" probe at 0x401000: push args[n-1..0], call
 * [imp_slot[idx]], record ESP/EAX, restore ESP so a trapped call cannot
 * unbalance the harness. */
static uint32_t esp_of(d2r_cpu *c)
{
    return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
}
static void push_arg(d2r_cpu *c, uint32_t v)
{
    const uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}

static uint32_t probe_slot, probe_args[8], probe_n;
static uint32_t probe_esp_before, probe_esp_after, probe_eax;

/* stdcall-style return: pop the sentinel d2r_call_guest pushed. */
static void ret_n(d2r_cpu *c, uint32_t n)
{
    const uint32_t esp = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, (uint32_t)d2r_load(c->mem, esp, 4, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + n);
}

static void f_probe(d2r_cpu *c)
{
    uint32_t i;
    probe_esp_before = esp_of(c);
    for (i = probe_n; i > 0; i--)
        push_arg(c, probe_args[i - 1]);
    push_arg(c, 0x401000u + 6u);            /* call [slot] */
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, probe_slot, 4, 0x401000u),
                 0x401000u);
    probe_esp_after = esp_of(c);
    probe_eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
    d2r_reg_put(c, D2R_REG_ESP, 4, probe_esp_before);
    ret_n(c, 0);                            /* return via the sentinel */
}

static const d2r_target g_targets[] = {{0x00401000u, f_probe}};

static int ntraps, nmemtraps;
static void count_trap(const char *what, uint32_t pc, void *user)
{
    (void)what; (void)pc; (void)user;
    ntraps++;
}
static void mem_trap(const d2r_trap_info *info, void *user)
{
    (void)info; (void)user;
    nmemtraps++;
}

static d2r_cpu g_c;
static d2r_memory *g_mem;
static d2r_pe_image *g_img;

/* Call import `idx` with `n` dwords; *balanced = callee popped exactly the
 * pushed argument bytes (stdcall contract). */
static uint32_t call_import(uint32_t idx, const uint32_t *args, uint32_t n,
                            int *balanced)
{
    probe_slot = imp_slot[idx];
    probe_n = n;
    memcpy(probe_args, args, 4u * n);
    probe_esp_after = 0;
    d2r_reg_put(&g_c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    (void)d2r_call_guest(&g_c, 0x00401000u, NULL, 0);
    if (balanced)
        *balanced = probe_esp_after == probe_esp_before;
    return probe_eax;
}

static void out_set(uint32_t v) { d2r_store32(g_mem, OUT_VA, v, 0); }
static uint32_t out_get(void) { return d2r_load32(g_mem, OUT_VA, 0); }

/* ---- 1. production stub adapter path through the real dispatcher --------- */
static void test_stub_adapter_path(void)
{
    /* registration gate: zero/identical ordinals refused */
    CHECK(d2r_register_audio_stub_dsound_ordinals(0, 2) == -1);
    CHECK(d2r_register_audio_stub_dsound_ordinals(1, 0) == -1);
    CHECK(d2r_register_audio_stub_dsound_ordinals(2, 2) == -1);
    CHECK(d2r_register_audio_stub_dsound_ordinals(1, 2) == 0);

    d2r_audio_stub_reset_counts();

    /* DirectSoundCreate(NULL, &out, NULL): the published production result
     * is the DSERR_NODRIVER HRESULT, *ppDS zeroed, stack balanced, clean. */
    {
        const uint32_t a[3] = {0, OUT_VA, 0};
        int bal = 0;
        out_set(0xDEADBEEFu);
        ntraps = 0;
        CHECK_EQ(call_import(0, a, 3, &bal), EXP_DS_NODRIVER);
        CHECK(bal);
        CHECK_EQ(out_get(), 0);
        CHECK_EQ(ntraps, 0);
    }
    /* bad device GUID pointer: *ppDS zeroed first, then E_INVALIDARG */
    {
        const uint32_t a[3] = {UNMAPPED, OUT_VA, 0};
        int bal = 0;
        out_set(0xDEADBEEFu);
        CHECK_EQ(call_import(0, a, 3, &bal), EXP_INVALIDARG);
        CHECK(bal);
        CHECK_EQ(out_get(), 0);
    }
    /* NULL out pointer: rejected before any store */
    {
        const uint32_t a[3] = {0, 0, 0};
        int bal = 0;
        CHECK_EQ(call_import(0, a, 3, &bal), EXP_INVALIDARG);
        CHECK(bal);
    }
    /* DirectSoundEnumerateA(callback, ctx): NODRIVER, callback never runs */
    {
        const uint32_t a[2] = {CALLBACK_VA, 0x1234};
        int bal = 0;
        CHECK_EQ(call_import(1, a, 2, &bal), EXP_DS_NODRIVER);
        CHECK(bal);
    }
    CHECK_EQ(nmemtraps, 0);
    CHECK_EQ(d2r_audio_stub_dsound_create_calls(), 3);
    CHECK_EQ(d2r_audio_stub_dsound_enumerate_calls(), 1);
    CHECK_EQ(d2r_audio_stub_total_calls(), 4);
}

/* ---- WAV parsing onto the mixer ------------------------------------------ */
typedef struct {
    const int16_t *samples;                 /* decoded interleaved frames */
    uint32_t frames, channels, pos;
} wav_stream;

/* Production-shaped pull: sequential frames, 0 = end of stream. */
static uint32_t stream_read(void *user, int16_t *dst, uint32_t frames)
{
    wav_stream *s = user;
    uint32_t n = s->frames - s->pos;
    if (n > frames)
        n = frames;
    memcpy(dst, s->samples + (size_t)s->pos * s->channels,
           (size_t)n * s->channels * sizeof(int16_t));
    s->pos += n;
    return n;
}

static void play_sample_voice(d2r_mixer *m, const d2r_wav *w,
                              d2r_mixer_voice *out)
{
    d2r_mixer_voice_opts o;
    memset(&o, 0, sizeof o);
    o.sample.samples = w->samples;
    o.sample.frame_count = w->frame_count;
    o.sample.channels = w->channels;
    o.sample.sample_rate = w->sample_rate;
    o.loop_count = D2R_MIXER_LOOP_FOREVER;
    CHECK(d2r_mixer_play(m, &o, out) == D2R_MIXER_OK);
    CHECK(*out != 0);
}

enum { CYCLES = 32, FRAMES_PER_CYCLE = 240 };

static float cycle_pcm[CYCLES * FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS];

/* ---- 2+3. authored WAVs -> mixer -> bounded render -> FNV-1a oracle ------ */
static void test_production_render(const d2r_wav *mono, const d2r_wav *stereo)
{
    d2r_mixer *m = d2r_mixer_create(16);
    wav_stream ws;
    d2r_mixer_voice v_music = 0, v_stream = 0;
    d2r_mixer_voice_opts o;
    uint32_t cycle;

    CHECK(m != NULL);
    if (m == NULL)
        return;
    CHECK_EQ(d2r_mixer_max_voices(m), 16);
    CHECK(d2r_mixer_set_master(m, 0) == D2R_MIXER_OK);

    /* voice 1: whole-buffer looping sample voice from the authored mono wav */
    play_sample_voice(m, mono, &v_music);

    /* voice 2: one-shot streaming voice pulled from the decoded stereo wav
     * through the production stream-read callback */
    ws.samples = stereo->samples;
    ws.frames = stereo->frame_count;
    ws.channels = stereo->channels;
    ws.pos = 0;
    memset(&o, 0, sizeof o);
    o.stream.read = stream_read;
    o.stream.user = &ws;
    o.stream.channels = stereo->channels;
    o.stream.sample_rate = stereo->sample_rate;
    CHECK(d2r_mixer_play(m, &o, &v_stream) == D2R_MIXER_OK);
    CHECK(v_stream != 0);
    CHECK_EQ(d2r_mixer_active_voices(m), 2);

    /* Bounded deterministic run: 32 cycles x 240 frames = 160 ms at 48 kHz.
     * The stereo stream is 720 frames = exactly 3 cycles, so the voice
     * census is exact: the stream renders during cycles 1-3 and retires at
     * the end of cycle 3; the looping sample voice persists. */
    for (cycle = 0; cycle < CYCLES; cycle++) {
        d2r_mixer_render(m, cycle_pcm + (size_t)cycle * FRAMES_PER_CYCLE *
                                    D2R_MIXER_CHANNELS,
                         FRAMES_PER_CYCLE);
        CHECK_EQ(d2r_mixer_active_voices(m), cycle < 2 ? 2 : 1);
    }
    CHECK_EQ(ws.pos, stereo->frame_count);  /* drained exactly once */
    CHECK_EQ(d2r_mixer_active_voices(m), 1);

    check_hash("compose_cycle1",
               fnv1a(cycle_pcm,
                     FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS * sizeof(float)),
               0x8e5f18b0u);
    check_hash("compose_full", fnv1a(cycle_pcm, sizeof cycle_pcm),
               0x0a9c7aa4u);

    d2r_mixer_destroy(m);
}

/* ---- 4. s16 device-format hash + contract-exact gain endpoints ----------- */
static int16_t s16_pcm[FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS];

static void render_expect_silence(d2r_mixer *m, const char *what)
{
    uint32_t i;
    (void)m;
    for (i = 0; i < FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS; i++) {
        if (cycle_pcm[i] != 0.0f) {
            printf("FAIL: %s: out[%u] = %g, want exact +0\n",
                   what, (unsigned)i, (double)cycle_pcm[i]);
            g_failures++;
            return;
        }
    }
    g_checks++;
}

static void test_render_s16_and_gains(const d2r_wav *mono)
{
    d2r_mixer *m = d2r_mixer_create(8);
    d2r_mixer_voice v = 0;
    d2r_mixer_voice_opts o;
    uint32_t i;
    int left_exact_zero = 1, right_sounded = 0;

    CHECK(m != NULL);
    if (m == NULL)
        return;

    /* the quantized device-format path over the authored mono wav */
    play_sample_voice(m, mono, &v);
    d2r_mixer_render_s16(m, s16_pcm, FRAMES_PER_CYCLE);
    check_hash("s16_mono", fnv1a(s16_pcm, sizeof s16_pcm), 0xf7edd721u);
    d2r_mixer_stop_all(m);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    CHECK_EQ(d2r_mixer_active_voices(m), 0);

    /* voice volume -100 dB is contract-exact silence (+0.0f everywhere) */
    memset(&o, 0, sizeof o);
    o.sample.samples = mono->samples;
    o.sample.frame_count = mono->frame_count;
    o.sample.channels = mono->channels;
    o.sample.sample_rate = mono->sample_rate;
    o.loop_count = D2R_MIXER_LOOP_FOREVER;
    o.volume_cdb = D2R_MIXER_VOLUME_MIN;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    memset(cycle_pcm, 0xAA,
           FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS * sizeof(float));
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    render_expect_silence(m, "volume-min");
    CHECK_EQ(d2r_mixer_active_voices(m), 1);
    d2r_mixer_stop_all(m);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);

    /* hard-right pan: left channel exactly +0.0f, right carries the voice */
    o.volume_cdb = 0;
    o.pan = D2R_MIXER_PAN_MAX;
    CHECK(d2r_mixer_play(m, &o, &v) == D2R_MIXER_OK);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    for (i = 0; i < FRAMES_PER_CYCLE; i++) {
        if (cycle_pcm[2 * i] != 0.0f)
            left_exact_zero = 0;
        if (cycle_pcm[2 * i + 1] != 0.0f)
            right_sounded = 1;
    }
    CHECK(left_exact_zero);
    CHECK(right_sounded);
    d2r_mixer_stop_all(m);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);

    /* master -100 dB is contract-exact silence for every voice */
    CHECK(d2r_mixer_set_master(m, D2R_MIXER_VOLUME_MIN) == D2R_MIXER_OK);
    play_sample_voice(m, mono, &v);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    render_expect_silence(m, "master-min");
    d2r_mixer_destroy(m);
}

/* ---- 5. stop/start/stop idempotence -------------------------------------- */
static void test_lifecycle(const d2r_wav *mono)
{
    d2r_mixer *m = d2r_mixer_create(4);
    d2r_mixer_voice v1 = 0, v2 = 0;
    d2r_mixer_voice_opts bad;
    uint32_t h_first, h_restart;

    CHECK(m != NULL);
    if (m == NULL)
        return;

    play_sample_voice(m, mono, &v1);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    h_first = fnv1a(cycle_pcm,
                    FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS * sizeof(float));
    check_hash("lifecycle_first", h_first, 0x6ec7c885u);

    /* stop lands at the next render pass; the retired voice stays retired */
    CHECK(d2r_mixer_voice_stop(m, v1) == D2R_MIXER_OK);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    CHECK_EQ(d2r_mixer_active_voices(m), 0);
    render_expect_silence(m, "post-stop");
    CHECK(d2r_mixer_voice_stop(m, v1) == D2R_MIXER_ERR_HANDLE);
    CHECK(d2r_mixer_voice_stop(m, 0) == D2R_MIXER_ERR_HANDLE);

    /* argument gate: neither a sample nor a stream -> refused, no voice */
    memset(&bad, 0, sizeof bad);
    v2 = 0x11223344u;
    CHECK(d2r_mixer_play(m, &bad, &v2) == D2R_MIXER_ERR_ARG);
    CHECK_EQ(v2, 0);

    /* restart of the same authored wav: bit-identical first cycle */
    play_sample_voice(m, mono, &v2);
    CHECK_EQ(d2r_mixer_active_voices(m), 1);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    h_restart = fnv1a(cycle_pcm,
                      FRAMES_PER_CYCLE * D2R_MIXER_CHANNELS * sizeof(float));
    CHECK_EQ(h_restart, h_first);
    check_hash("lifecycle_restart", h_restart, 0x6ec7c885u);

    /* stop_all twice is idempotent quiescence: silence, no voices, twice */
    d2r_mixer_stop_all(m);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    CHECK_EQ(d2r_mixer_active_voices(m), 0);
    d2r_mixer_stop_all(m);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    CHECK_EQ(d2r_mixer_active_voices(m), 0);
    render_expect_silence(m, "post-stop-all");

    d2r_mixer_destroy(m);
}

/* ---- 6. corrupt wav rejected cleanly -------------------------------------- */
static void expect_wav_rejected(const char *what, const uint8_t *buf,
                                size_t n, int want_err)
{
    d2r_wav *w = (d2r_wav *)0x1;
    const int rc = d2r_wav_parse(buf, n, &w);
    g_checks++;
    if (rc != want_err || w != NULL) {
        g_failures++;
        printf("FAIL %s:%d: %s rejected rc=%d (%s) w=%p, want rc=%d, NULL\n",
               __FILE__, __LINE__, what, rc, d2r_wav_errstr(rc), (void *)w,
               want_err);
    }
}

static void test_corrupt_rejected(void)
{
    d2r_mixer *m;
    uint8_t buf[256];
    size_t n;
    uint32_t silence_ref;

    /* a. not RIFF at all */
    memcpy(buf, "1234abcdIGNORED", 16);
    expect_wav_rejected("garbage", buf, 16, D2R_WAV_ERR_FORMAT);

    /* b. RIFF/WAVE with no chunks: no fmt, no data */
    memcpy(buf, "RIFF", 4);
    put32(buf + 4, 4);
    memcpy(buf + 8, "WAVE", 4);
    expect_wav_rejected("no-chunks", buf, 12, D2R_WAV_ERR_CORRUPT);

    /* c. fmt chunk header declares 16 bytes, payload cut off */
    memcpy(buf, "RIFF", 4);
    put32(buf + 4, 100);
    memcpy(buf + 8, "WAVE", 4);
    memcpy(buf + 12, "fmt ", 4);
    put32(buf + 16, 16);
    memcpy(buf + 20, "\x01\x00\x02\x00\x00\x00", 6);   /* half a fmt */
    n = 26;
    expect_wav_rejected("fmt-truncated", buf, n, D2R_WAV_ERR_TRUNCATED);

    /* d. IEEE float codec: valid RIFF, unsupported tag */
    {
        static const uint8_t fmtflt[24] = {
            'f', 'm', 't', ' ', 16, 0, 0, 0, 3, 0, 1, 0,
            0x80, 0xBB, 0, 0, 0, 0x0E, 1, 0, 4, 0, 32, 0 };
        memcpy(buf, "RIFF", 4);
        put32(buf + 4, 4 + 24 + 12);
        memcpy(buf + 8, "WAVE", 4);
        memcpy(buf + 12, fmtflt, 24);
        memcpy(buf + 36, "data\4\0\0\0\0\0\0\0", 12);
        expect_wav_rejected("float-tag", buf, 48, D2R_WAV_ERR_UNSUPPORTED);
    }

    /* e. three channels: unsupported layout */
    {
        static const uint8_t fmt3[24] = {
            'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 3, 0,
            0x80, 0xBB, 0, 0, 0, 0x0E, 1, 0, 6, 0, 16, 0 };
        memcpy(buf, "RIFF", 4);
        put32(buf + 4, 4 + 24 + 12);
        memcpy(buf + 8, "WAVE", 4);
        memcpy(buf + 12, fmt3, 24);
        memcpy(buf + 36, "data\4\0\0\0\0\0\0\0", 12);
        expect_wav_rejected("3-channels", buf, 48, D2R_WAV_ERR_UNSUPPORTED);
    }

    /* f. data chunk before fmt: the walk skips the early data, the complete
     * fmt parses, and nothing decodable remains */
    memcpy(buf, "RIFF", 4);
    put32(buf + 4, 100);
    memcpy(buf + 8, "WAVE", 4);
    memcpy(buf + 12, "data", 4);
    put32(buf + 16, 4);
    put32(buf + 20, 0);
    memcpy(buf + 24, "fmt ", 4);
    put32(buf + 28, 16);
    /* tag 1, 1 ch, 22050 Hz, byte rate 0, align 2, 16 bits */
    memcpy(buf + 32, "\x01\x00\x01\x00\x22\x56\x00\x00"
                     "\x00\x00\x00\x00\x02\x00\x10\x00", 16);
    n = 48;
    expect_wav_rejected("data-before-fmt", buf, n, D2R_WAV_ERR_CORRUPT);

    /* end to end: a rejected asset starts nothing; the production render
     * path with zero voices is exact silence with the expected hash. */
    m = d2r_mixer_create(4);
    CHECK(m != NULL);
    if (m == NULL)
        return;
    CHECK_EQ(d2r_mixer_active_voices(m), 0);
    memset(cycle_pcm, 0, sizeof s16_pcm);
    silence_ref = fnv1a(cycle_pcm, sizeof s16_pcm);
    d2r_mixer_render(m, cycle_pcm, FRAMES_PER_CYCLE);
    CHECK_EQ(d2r_mixer_active_voices(m), 0);
    check_hash("silence_reject", fnv1a(cycle_pcm, sizeof s16_pcm),
               silence_ref);
    render_expect_silence(m, "zero-voice");
    d2r_mixer_destroy(m);
}

/* ---- main ----------------------------------------------------------------- */
int main(int argc, char **argv)
{
    uint8_t wav_buf[4096];
    int16_t mono_iv[MONO_FRAMES], stereo_iv[STEREO_FRAMES * 2];
    d2r_wav *mono = NULL, *stereo = NULL;
    size_t n;

    g_print = argc > 1 && strcmp(argv[1], "--print-hashes") == 0;
    alarm(60);   /* bounded: this test cannot block, but a stuck lane must
                  * fail loudly, not hang an aggregate run */

    /* Production host infrastructure: arena, synthetic PE, dispatcher,
     * contract catalogue, registered audio stub lane. */
    d2r_cpu_set_trap(count_trap, NULL);
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (g_mem == NULL)
        return 1;
    d2r_mem_set_trap(g_mem, mem_trap, NULL);
    build_pe();
    {
        const int lrc = d2r_pe_load(g_mem, pe, sizeof pe, 0, &g_img);
        if (lrc != 0)
            printf("FAIL pe load: %s\n", d2r_pe_last_error());
        CHECK(lrc == 0 && g_img != NULL);
        if (g_img == NULL)
            return 1;
        CHECK_EQ(d2r_pe_thunk_count(g_img), 2);
        CHECK(d2r_mem_map(g_mem, DATA, 0x1000,
                          D2R_PROT_READ | D2R_PROT_WRITE) == 0);
        d2r_dispatch_init(g_mem, g_targets, 1);
        CHECK(d2r_dispatch_add_image(g_img) == 0);
        d2r_shim_reset();
        d2r_dispatch_set_contracts(g_contracts, 2);
        CHECK(d2r_thread_setup_main(&g_c, g_mem) == 0);

        /* the production registration entries, in production order */
        CHECK(d2r_register_audio_stubs() == 0);
        CHECK(d2r_register_audio_stubs() == 0);        /* idempotent */

        test_stub_adapter_path();
    }

    /* Author the WAV assets and decode them through the production parser. */
    author_samples();
    build_mono_interleaved(mono_iv, MONO_FRAMES);
    n = build_wav_pcm16(wav_buf, sizeof wav_buf, 1, MONO_RATE, mono_iv,
                        MONO_FRAMES);
    CHECK(n > 44);
    CHECK(d2r_wav_parse(wav_buf, n, &mono) == D2R_WAV_OK);
    CHECK(mono != NULL && mono->frame_count == MONO_FRAMES &&
          mono->channels == 1 && mono->sample_rate == MONO_RATE &&
          mono->src_tag == D2R_WAV_TAG_PCM && mono->src_bits == 16);
    CHECK(mono != NULL &&
          memcmp(mono->samples, mono_iv, sizeof mono_iv) == 0);

    build_stereo_interleaved(stereo_iv, STEREO_FRAMES);
    n = build_wav_pcm16(wav_buf, sizeof wav_buf, 2, STEREO_RATE, stereo_iv,
                        STEREO_FRAMES);
    CHECK(n > 44);
    CHECK(d2r_wav_parse(wav_buf, n, &stereo) == D2R_WAV_OK);
    CHECK(stereo != NULL && stereo->frame_count == STEREO_FRAMES &&
          stereo->channels == 2 && stereo->sample_rate == STEREO_RATE &&
          stereo->src_tag == D2R_WAV_TAG_PCM && stereo->src_bits == 16);
    CHECK(stereo != NULL &&
          memcmp(stereo->samples, stereo_iv, sizeof stereo_iv) == 0);

    if (mono == NULL || stereo == NULL)
        return 1;

    test_production_render(mono, stereo);
    test_render_s16_and_gains(mono);
    test_lifecycle(mono);
    test_corrupt_rejected();

    /* clean teardown: assets last, then the guest infrastructure */
    d2r_wav_free(stereo);
    d2r_wav_free(mono);
    d2r_pe_destroy(g_img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_shim_reset();
    d2r_mem_destroy(g_mem);

    alarm(0);
    if (g_failures != 0) {
        printf("audio production: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("audio production: PASS stub dispatch lane, authored WAV -> mixer "
           "render with exact FNV-1a oracles, corrupt-wav rejection, "
           "stop/start/stop idempotence (%d checks)\n", g_checks);
    return 0;
}
