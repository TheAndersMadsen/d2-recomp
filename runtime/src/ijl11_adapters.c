/* d2r/ijl11_adapters.c — the honest failure bodies for the ijl11.dll
 * ordinals Game.exe imports (#2 ijlInit, #3 ijlFree, #5 ijlWrite) and
 * their DEFAULT-BOOT registration.
 * See include/d2r/ijl11_ordinals.h and docs/fleet/IJL11_ABI.md for the
 * verified ABI (stdcall, callee-pop 4/4/8, int32 IJLERR, 0 = OK) and the
 * contracts.
 *
 * These bodies never touch guest memory, never allocate guest arena and
 * never call back into guest code. ijlInit validates the caller's
 * JPEG_CORE_PROPERTIES range and records an opaque host-side cookie;
 * ijlWrite refuses unconditionally (the libjpeg-turbo-equivalent lane owns
 * decode/encode); ijlFree releases cookies idempotently. All shared state
 * is atomic; a guest sees only EAX.
 *
 * Lane history (impl-seams, wave 44): this TU lived at
 * ijl11_ordinals.c as an OPT-IN registrar with an orphan TU — no
 * production link set referenced it, so the boot preflight showed
 * ijl11!#2/#3/#5 unbound. The file is now the boot lane "ijl11"
 * (d2r_register_ijl11 pins the verified 1.14b ordinals) and
 * ijl11_ordinals.c is a one-line include shim of THIS file for any
 * consumer of the old name; do not link both TUs into one binary. */

#include "d2r/ijl11_ordinals.h"

#include <stdatomic.h>
#include <stddef.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"

/* Caller-owned JPEG_CORE_PROPERTIES lower bound. IJL11_ABI.md: "#2 zeroes
 * a ~0x4e40-byte struct through its one pointer" and the live state is the
 * "caller-owned JPEG_PROPERTIES (>= 0x4e40 bytes)". The stub writes none of
 * it; the bound is only the honesty check that the guest could have passed
 * a real struct at all. */
#define D2R_IJL_JCP_MIN_BYTES 0x4E40u

/* Cookie table. The guest never sees a cookie — init/free pairing is host
 * diagnostics for the boot lane. D2 drives one screenshot encoder; eight
 * slots are generous, and exhaustion is reported as IJL_MEMORY_ERROR
 * instead of being hidden. Each init call claims one slot (re-initing the
 * same pointer claims another); each free releases at most one. */
#define D2R_IJL_COOKIE_SLOTS 8u

static struct {
    _Atomic uint32_t live;   /* 0 = free slot, 1 = claimed               */
    _Atomic uint32_t props;  /* guest struct pointer; valid only if live */
} g_cookie[D2R_IJL_COOKIE_SLOTS];

static _Atomic uint64_t g_init_calls;
static _Atomic uint64_t g_init_refused;    /* NULL / uncommitted range  */
static _Atomic uint64_t g_init_exhausted;  /* no free slot              */
static _Atomic uint64_t g_write_calls;
static _Atomic uint64_t g_free_calls;

static d2r_ijl11_write_fn g_writer;
static void *g_writer_user;

void d2r_ijl11_set_writer(d2r_ijl11_write_fn fn, void *user) {
    g_writer = fn;
    g_writer_user = user;
}

/* #2 ijlInit — __stdcall, pops 4: a[0] = guest JPEG_CORE_PROPERTIES*.
 * The real body zeroes the whole struct and returns IJL_OK. This stub
 * cannot initialize codec state on this host, so success means only
 * "tracked": refuse pointers that could not name a real struct (loud,
 * trap-free), then claim a cookie. Never fabricate IJL_OK for a struct
 * the guest cannot use — the libjpeg lane will replace this body. */
static uint32_t stub_ijl_init(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add_explicit(&g_init_calls, 1, memory_order_relaxed);
    uint32_t props = a[0];
    if (props == 0 ||
        !d2r_mem_is_mapped(c->mem, props, D2R_IJL_JCP_MIN_BYTES)) {
        atomic_fetch_add_explicit(&g_init_refused, 1,
                                  memory_order_relaxed);
        return D2R_IJL_UNSUPPORTED_FUNCTION;
    }
    for (uint32_t i = 0; i < D2R_IJL_COOKIE_SLOTS; i++) {
        uint32_t expected = 0;
        if (atomic_compare_exchange_strong_explicit(
                &g_cookie[i].live, &expected, 1, memory_order_acq_rel,
                memory_order_relaxed)) {
            atomic_store_explicit(&g_cookie[i].props, props,
                                  memory_order_relaxed);
            return D2R_IJL_OK;
        }
    }
    atomic_fetch_add_explicit(&g_init_exhausted, 1, memory_order_relaxed);
    return D2R_IJL_MEMORY_ERROR;
}

/* #5 ijlWrite — __stdcall, pops 8: a[0] = guest struct pointer, a[1] =
 * int stage. When no host writer is installed, refuses unconditionally with
 * D2R_IJL_UNSUPPORTED_FUNCTION. When a writer is registered, extracts the
 * verified JPEG_CORE_PROPERTIES fields and delegates whole-image writes
 * (stage == 8). */
static uint32_t stub_ijl_write(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add_explicit(&g_write_calls, 1, memory_order_relaxed);
    d2r_ijl11_write_fn writer = g_writer;
    if (!writer || !c || !c->mem) return D2R_IJL_UNSUPPORTED_FUNCTION;
    uint32_t props = a[0];
    uint32_t stage = a[1];
    if (stage != 8u || props == 0u ||
        !d2r_mem_is_mapped(c->mem, props, 0x54u))
        return D2R_IJL_UNSUPPORTED_FUNCTION;

    uint32_t dib_va = d2r_load32(c->mem, props + 0x04u, 0u);
    uint32_t width  = d2r_load32(c->mem, props + 0x08u, 0u);
    int32_t  h_raw  = (int32_t)d2r_load32(c->mem, props + 0x0Cu, 0u);
    uint32_t pad    = d2r_load32(c->mem, props + 0x10u, 0u);
    uint32_t color  = d2r_load32(c->mem, props + 0x18u, 0u);
    uint32_t path_va = d2r_load32(c->mem, props + 0x20u, 0u);
    int32_t  qual   = (int32_t)d2r_load32(c->mem, props + 0x50u, 0u);

    if (h_raw == 0 || h_raw == INT32_MIN) return D2R_IJL_UNSUPPORTED_FUNCTION;
    int bottom_up = h_raw < 0;
    uint32_t height = (uint32_t)(bottom_up ? -(int64_t)h_raw : (int64_t)h_raw);
    if (!dib_va || !path_va || width == 0u || width > 4096u ||
        height == 0u || height > 4096u || pad > 256u)
        return D2R_IJL_UNSUPPORTED_FUNCTION;
    if (color != 1u && color != 2u) return D2R_IJL_UNSUPPORTED_FUNCTION;

    uint64_t stride = (uint64_t)width * 3u + pad;
    uint64_t span = stride * height;
    if (span == 0u || span > 64u * 1024u * 1024u ||
        !d2r_mem_is_mapped(c->mem, dib_va, (uint32_t)span))
        return D2R_IJL_UNSUPPORTED_FUNCTION;

    char path[512];
    size_t i = 0u;
    for (; i + 1u < sizeof path; ++i) {
        if (!d2r_mem_is_mapped(c->mem, path_va + (uint32_t)i, 1u)) {
            path[i] = '\0';
            break;
        }
        path[i] = (char)d2r_load8(c->mem, path_va + (uint32_t)i, 0u);
        if (!path[i]) break;
    }
    path[sizeof path - 1u] = '\0';
    if (!path[0]) return D2R_IJL_UNSUPPORTED_FUNCTION;

    const uint8_t *pixels = (const uint8_t *)d2r_mem_host_ptr(c->mem, dib_va, (uint32_t)span);
    if (!pixels) return D2R_IJL_UNSUPPORTED_FUNCTION;

    if (qual <= 0 || qual > 100) qual = 75;
    int rc = writer(g_writer_user, path, pixels, width, height,
                    (uint32_t)stride, color == 2u, bottom_up, qual);
    return rc == 0 ? D2R_IJL_OK : D2R_IJL_UNSUPPORTED_FUNCTION;
}

/* #3 ijlFree — __stdcall, pops 4: a[0] = same guest struct pointer.
 * Idempotent: releases one live cookie for this pointer and always
 * returns IJL_OK (the ABI doc's least-hostile default for Free; a pointer
 * we never tracked owns nothing and freeing it again is a no-op, never a
 * fault). */
static uint32_t stub_ijl_free(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    atomic_fetch_add_explicit(&g_free_calls, 1, memory_order_relaxed);
    uint32_t props = a[0];
    for (uint32_t i = 0; i < D2R_IJL_COOKIE_SLOTS; i++) {
        uint32_t expected = 1;
        if (atomic_load_explicit(&g_cookie[i].props,
                                 memory_order_relaxed) == props &&
            atomic_compare_exchange_strong_explicit(
                &g_cookie[i].live, &expected, 0, memory_order_acq_rel,
                memory_order_relaxed))
            break;
    }
    return D2R_IJL_OK;
}

/* ---- public API -------------------------------------------------------------- */

int d2r_register_audio_stub_ijl11_ordinals(uint32_t init_ord,
                                           uint32_t free_ord,
                                           uint32_t write_ord) {
    if (init_ord == 0 || free_ord == 0 || write_ord == 0 ||
        init_ord == free_ord || init_ord == write_ord ||
        free_ord == write_ord)
        return -1;
    int rc = 0;
    if (d2r_register_shim_ordinal_ex("ijl11.dll", init_ord,
                                     stub_ijl_init, 1,
                                     D2R_CONV_STDCALL, "ijl11",
                                     "honest ijl11 failure body on the "
                                     "verified ordinal (stdcall 4/4/8; "
                                     "ijlWrite refuses — the "
                                     "decode lane owns encode/decode)",
                                     D2R_SHIM_STUB) != 0)
        rc = -1;
    if (d2r_register_shim_ordinal_ex("ijl11.dll", free_ord,
                                     stub_ijl_free, 1,
                                     D2R_CONV_STDCALL, "ijl11",
                                     "honest ijl11 failure body on the "
                                     "verified ordinal (idempotent cookie "
                                     "release; never touches guest memory)",
                                     D2R_SHIM_STUB) != 0)
        rc = -1;
    if (d2r_register_shim_ordinal_ex("ijl11.dll", write_ord,
                                     stub_ijl_write, 2,
                                     D2R_CONV_STDCALL, "ijl11",
                                     "honest ijl11 failure body on the "
                                     "verified ordinal: ijlWrite refuses "
                                     "unconditionally (IJLERR != 0)",
                                     D2R_SHIM_STUB) != 0)
        rc = -1;
    return rc;
}

uint64_t d2r_ijl11_stub_init_calls(void) {
    return atomic_load(&g_init_calls);
}

uint64_t d2r_ijl11_stub_init_refused(void) {
    return atomic_load(&g_init_refused);
}

uint64_t d2r_ijl11_stub_init_exhausted(void) {
    return atomic_load(&g_init_exhausted);
}

uint64_t d2r_ijl11_stub_write_calls(void) {
    return atomic_load(&g_write_calls);
}

uint64_t d2r_ijl11_stub_free_calls(void) {
    return atomic_load(&g_free_calls);
}

uint32_t d2r_ijl11_stub_live_cookies(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < D2R_IJL_COOKIE_SLOTS; i++)
        n += atomic_load(&g_cookie[i].live) != 0;
    return n;
}

void d2r_ijl11_stub_reset(void) {
    for (uint32_t i = 0; i < D2R_IJL_COOKIE_SLOTS; i++) {
        atomic_store(&g_cookie[i].live, 0);
        atomic_store(&g_cookie[i].props, 0);
    }
    atomic_store(&g_init_calls, 0);
    atomic_store(&g_init_refused, 0);
    atomic_store(&g_init_exhausted, 0);
    atomic_store(&g_write_calls, 0);
    atomic_store(&g_free_calls, 0);
}

/* ---- default-boot lane registration ---------------------------------- */

/* Pin the verified 1.14b Game.exe ordinals (observed IAT: ijl11!#2/#3/#5,
 * catalogue-verified stdcall 4/4/8 — the mapping the opt-in registrar's
 * own header documents) and bind the three bodies. Setup-time only
 * (dispatch.h contract step 3). Returns 0, or -1 on refusal/failure. */
int d2r_register_ijl11(void) {
    return d2r_register_audio_stub_ijl11_ordinals(
        2 /* ijlInit */, 3 /* ijlFree */, 5 /* ijlWrite */);
}
