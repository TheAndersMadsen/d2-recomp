/* d2r/audio_stub_adapters.c — DirectDraw / DirectSound / Bink / Smacker
 * failure stubs. See include/d2r/audio_stub_adapters.h and
 * docs/reversing/adapters/AUDIO_STUBS.md for the contracts.
 *
 * Bodies inspect dword arguments and guest pointers and update diagnostic
 * counters. Default stubs never allocate guest memory, fabricate a COM object or call
 * back into guest code. */
#include "d2r/audio_stub_adapters.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"

/* pc recorded in arena traps raised by a stub (never a real guest address) */
#define STUB_PC 0xFFFFFFF4u

/* ---- the opaque vendor-codec imports ------------------------------------- */
/* X(ID, dll, decorated name, stack bytes, scope). Bytes are the "@N" of the
 * decorated import, which the catalogue records as the stdcall
 * cleanup (parameter widths/kinds and return types stay unverified). */
#define OPAQUE_LIST(X)                                                        \
    X(BINK_CLOSE,       "binkw32.dll", "_BinkClose@4",          4,  BINK)     \
    X(BINK_COPYTOBUF,   "binkw32.dll", "_BinkCopyToBuffer@28",  28, BINK)     \
    X(BINK_DDSURFTYPE,  "binkw32.dll", "_BinkDDSurfaceType@4",  4,  BINK)     \
    X(BINK_DOFRAME,     "binkw32.dll", "_BinkDoFrame@4",        4,  BINK)     \
    X(BINK_NEXTFRAME,   "binkw32.dll", "_BinkNextFrame@4",      4,  BINK)     \
    X(BINK_OPEN,        "binkw32.dll", "_BinkOpen@8",           8,  BINK)     \
    X(BINK_OPENDSOUND,  "binkw32.dll", "_BinkOpenDirectSound@4", 4, BINK)     \
    X(BINK_SETSNDSYS,   "binkw32.dll", "_BinkSetSoundSystem@8", 8,  BINK)     \
    X(BINK_WAIT,        "binkw32.dll", "_BinkWait@4",           4,  BINK)     \
    X(SMACK_CLOSE,      "smackw32.dll", "_SmackClose@4",        4,  SMACK)    \
    X(SMACK_DOFRAME,    "smackw32.dll", "_SmackDoFrame@4",      4,  SMACK)    \
    X(SMACK_NEXTFRAME,  "smackw32.dll", "_SmackNextFrame@4",    4,  SMACK)    \
    X(SMACK_OPEN,       "smackw32.dll", "_SmackOpen@12",        12, SMACK)    \
    X(SMACK_TOBUFFER,   "smackw32.dll", "_SmackToBuffer@28",    28, SMACK)    \
    X(SMACK_WAIT,       "smackw32.dll", "_SmackWait@4",         4,  SMACK)

enum stub_id {
    ID_DDRAW_CREATE = 0,
    ID_DDRAW_ENUMERATE,
#define X(id, dll, name, bytes, scope) ID_##id,
    OPAQUE_LIST(X)
#undef X
    ID_COUNT
};

static _Atomic uint64_t g_calls[ID_COUNT];
static _Atomic uint64_t g_dsound_create_calls;
static _Atomic uint64_t g_dsound_enumerate_calls;

static void count(enum stub_id id) {
    atomic_fetch_add_explicit(&g_calls[id], 1, memory_order_relaxed);
}

static d2r_bink_lifecycle g_bink;
static d2r_bink_playback g_playback;

int d2r_audio_set_bink_lifecycle(const d2r_bink_lifecycle *lifecycle) {
    if (lifecycle && (!lifecycle->open || !lifecycle->close)) return -1;
    g_playback = (d2r_bink_playback){0};
    g_bink = lifecycle ? *lifecycle : (d2r_bink_lifecycle){0};
    return 0;
}

int d2r_audio_set_bink_playback(const d2r_bink_playback *playback) {
    if (playback && (playback->version != D2R_BINK_PLAYBACK_VERSION ||
        !playback->lifecycle.open || !playback->lifecycle.close ||
        !playback->do_frame || !playback->wait || !playback->copy ||
        !playback->next)) return -1;
    g_playback = playback ? *playback : (d2r_bink_playback){0};
    g_bink = playback ? playback->lifecycle : (d2r_bink_lifecycle){0};
    return 0;
}

static _Noreturn void playback_failure(const char *message) {
    d2r_trap(message, STUB_PC);
    /* Diagnostic hooks may return. Never resume a failed vendor call. */
    abort();
}

static uint32_t vendor_call(enum stub_id id, d2r_cpu *c, const uint32_t *a) {
    if (g_playback.version) {
        void *ctx = g_playback.lifecycle.context;
        int status;
        switch (id) {
        case ID_BINK_DOFRAME:
            status = g_playback.do_frame(ctx, c->mem, a[0]);
            if (status != 0) playback_failure("BinkDoFrame: playback provider failed");
            return 0;
        case ID_BINK_WAIT:
            status = g_playback.wait(ctx, c->mem, a[0]);
            if (status != 0 && status != 1)
                playback_failure("BinkWait: playback provider failed");
            return (uint32_t)status;
        case ID_BINK_COPYTOBUF: {
            /* Avoid implementation-defined uint32_t -> int32_t conversion. */
            int32_t pitch = a[2] <= INT32_MAX ? (int32_t)a[2] :
                -1 - (int32_t)(UINT32_MAX - a[2]);
            status = g_playback.copy(ctx, c->mem, a[0], a[1], pitch,
                                     a[3], a[4], a[5], a[6]);
            if (status != 0) playback_failure("BinkCopyToBuffer: playback provider failed");
            return 1;
        }
        case ID_BINK_NEXTFRAME: {
            uint32_t eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
            status = g_playback.next(ctx, c->mem, a[0]);
            if (status != 0 && status != 1)
                playback_failure("BinkNextFrame: playback provider failed");
            return eax;
        }
        default: break;
        }
    }

    if (g_bink.open && id == ID_BINK_OPEN)
        return g_bink.open(g_bink.context, c->mem, a[0], a[1]);
    if (g_bink.close && id == ID_BINK_CLOSE) {
        /* The bridge deliberately supplies no invented close result. */
        uint32_t eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
        g_bink.close(g_bink.context, c->mem, a[0]);
        return eax;
    }
    return 0;
}

/* ---- guest pointer helpers ----------------------------------------------- */
/* A nonzero pointer is usable when its whole range is committed (mapped) in the arena.
 * There is no write-permission query yet: a mapped read-only output slot
 * still raises the arena trap on the store, which is loud, not silent. */
static int ptr_ok(d2r_cpu *c, uint32_t addr, uint32_t len) {
    return addr != 0 && d2r_mem_is_mapped(c->mem, addr, len);
}

/* ---- DDRAW ----------------------------------------------------------------- */

/* DirectDrawCreate(lpGUID, lplpDD, pUnkOuter) — 12 bytes.
 *   lplpDD NULL/unmapped        -> E_INVALIDARG, nothing written
 *   else *lplpDD = 0 first, then:
 *   pUnkOuter != 0              -> E_INVALIDARG
 *   lpGUID not 0/1/2 and not a  -> DDERR_INVALIDDIRECTDRAWGUID
 *     mapped 16-byte range
 *   otherwise                   -> DDERR_NODIRECTDRAWSUPPORT
 * 1/2 are DDCREATE_HARDWAREONLY / DDCREATE_EMULATIONONLY (integers in the
 * nominal GUID pointer slot). No object is ever produced. */
static uint32_t stub_directdrawcreate(d2r_cpu *c, const uint32_t *a) {
    count(ID_DDRAW_CREATE);
    uint32_t guid = a[0], out = a[1], outer = a[2];
    if (!ptr_ok(c, out, 4)) return D2R_AUDIO_E_INVALIDARG;
    d2r_store32(c->mem, out, 0, STUB_PC);
    if (outer != 0) return D2R_AUDIO_E_INVALIDARG;
    if (guid > 2u && !ptr_ok(c, guid, 16))
        return D2R_AUDIO_DDERR_INVALIDDIRECTDRAWGUID;
    return D2R_AUDIO_DDERR_NODIRECTDRAWSUPPORT;
}

/* DirectDrawEnumerateA(lpCallback, lpContext) — 8 bytes. The callback is
 * never invoked (this build reports no DirectDraw devices as a failure, not
 * as an empty successful enumeration). NULL callback -> E_INVALIDARG. */
static uint32_t stub_directdrawenumeratea(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    count(ID_DDRAW_ENUMERATE);
    if (a[0] == 0) return D2R_AUDIO_E_INVALIDARG;
    return D2R_AUDIO_DDERR_NODIRECTDRAWSUPPORT;
}

/* ---- DSOUND (opt-in, ordinal-bound; see header) -------------------------- */

/* DirectSoundCreate(pcGuidDevice, ppDS, pUnkOuter) — 12 bytes.
 *   ppDS NULL/unmapped -> E_INVALIDARG, nothing written
 *   else *ppDS = 0 first, then:
 *   pUnkOuter != 0     -> DSERR_NOAGGREGATION
 *   guid != 0 and not a mapped 16-byte range -> E_INVALIDARG
 *   otherwise          -> DSERR_NODRIVER (D2Sound logs and continues) */
static uint32_t stub_directsoundcreate(d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add_explicit(&g_dsound_create_calls, 1, memory_order_relaxed);
    uint32_t guid = a[0], out = a[1], outer = a[2];
    if (!ptr_ok(c, out, 4)) return D2R_AUDIO_E_INVALIDARG;
    d2r_store32(c->mem, out, 0, STUB_PC);
    if (outer != 0) return D2R_AUDIO_DSERR_NOAGGREGATION;
    if (guid != 0 && !ptr_ok(c, guid, 16)) return D2R_AUDIO_E_INVALIDARG;
    return D2R_AUDIO_DSERR_NODRIVER;
}

/* DirectSoundEnumerateA(pDSEnumCallback, pContext) — 8 bytes. Callback never
 * invoked; NULL -> E_INVALIDARG, otherwise DSERR_NODRIVER. */
static uint32_t stub_directsoundenumeratea(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    atomic_fetch_add_explicit(&g_dsound_enumerate_calls, 1,
                              memory_order_relaxed);
    if (a[0] == 0) return D2R_AUDIO_E_INVALIDARG;
    return D2R_AUDIO_DSERR_NODRIVER;
}

/* ---- Bink / Smacker: default UNIMPLEMENTED ----------------------------------------- */
/* Without an explicit lifecycle binding EAX = 0 for every call. BinkOpen/SmackOpen return no handle. BinkSetSoundSystem,
 * BinkOpenDirectSound and BinkDDSurfaceType do not require a Bink handle and
 * can run independently of those opens. A nonzero counter therefore does not
 * prove the guest ignored a failed open. Zero from BinkDDSurfaceType may look
 * like a valid surface type; this is a diagnostic stub, not API emulation.
 * The catalogue verifies stack cleanup, not vendor parameter/return types. */
#define X(id, dll, name, bytes, scope)                                        \
    static uint32_t stub_##id(d2r_cpu *c, const uint32_t *a) {                \
        (void)c; (void)a;                                                     \
        count(ID_##id);                                                       \
        return vendor_call(ID_##id, c, a);                                    \
    }
OPAQUE_LIST(X)
#undef X

/* ---- tables ------------------------------------------------------------------ */

typedef struct stub_row {
    d2r_audio_stub_info info;
    d2r_shim_fn         fn;
} stub_row;

static const stub_row g_rows[ID_COUNT] = {
    [ID_DDRAW_CREATE] = {
        {"ddraw.dll", "DirectDrawCreate", 12, D2R_AUDIO_SCOPE_DDRAW,
         "*lplpDD=NULL; DDERR_NODIRECTDRAWSUPPORT (E_INVALIDARG for NULL "
         "lplpDD/pUnkOuter, DDERR_INVALIDDIRECTDRAWGUID for a bad GUID)"},
        stub_directdrawcreate},
    [ID_DDRAW_ENUMERATE] = {
        {"ddraw.dll", "DirectDrawEnumerateA", 8, D2R_AUDIO_SCOPE_DDRAW,
         "callback never invoked; DDERR_NODIRECTDRAWSUPPORT (E_INVALIDARG "
         "for NULL callback)"},
        stub_directdrawenumeratea},
#define X(id, dll, name, bytes, scope)                                        \
    [ID_##id] = {{dll, name, bytes, D2R_AUDIO_SCOPE_##scope,                  \
                  (ID_##id == ID_BINK_OPEN || ID_##id == ID_BINK_CLOSE) ?     \
                  "default unavailable; optional isolated Bink lifecycle" :   \
                  (ID_##id == ID_BINK_DOFRAME || ID_##id == ID_BINK_WAIT ||  \
                   ID_##id == ID_BINK_COPYTOBUF || ID_##id == ID_BINK_NEXTFRAME) ? \
                  "default returns 0; optional isolated Bink playback" :   \
                  "UNIMPLEMENTED: returns 0 (open calls: NULL = cannot "      \
                  "open)"}, stub_##id},
    OPAQUE_LIST(X)
#undef X
};

static const d2r_audio_stub_deferred g_deferred[] = {
    {"dsound.dll", 1, D2R_AUDIO_SCOPE_DSOUND,
     "catalogue: unverified ordinal, unknown convention; skipped by -ns"},
    {"dsound.dll", 2, D2R_AUDIO_SCOPE_DSOUND,
     "catalogue: unverified ordinal, unknown convention; skipped by -ns"},
    {"ijl11.dll", 2, D2R_AUDIO_SCOPE_JPEG,
     "catalogue: unverified ordinal, unknown convention; JPEG unimplemented"},
    {"ijl11.dll", 3, D2R_AUDIO_SCOPE_JPEG,
     "catalogue: unverified ordinal, unknown convention; JPEG unimplemented"},
    {"ijl11.dll", 5, D2R_AUDIO_SCOPE_JPEG,
     "catalogue: unverified ordinal, unknown convention; JPEG unimplemented"},
};

/* ---- public API -------------------------------------------------------------- */

static int register_rows(int bink_only) {
    int rc = 0;
    for (uint32_t i = 0; i < ID_COUNT; i++) {
        const stub_row *r = &g_rows[i];
        if (bink_only && r->info.scope != D2R_AUDIO_SCOPE_BINK) continue;
        if (d2r_register_shim_ex(r->info.dll, r->info.name, r->fn,
                                 r->info.stack_bytes / 4u,
                                 D2R_CONV_STDCALL, "audio_stub",
                                 "deliberately unavailable audio/video: "
                                 "documented failure values and diagnostic "
                                 "counters, never a fabricated COM object",
                                 D2R_SHIM_STUB) != 0)
            rc = -1;
    }
    return rc;
}

int d2r_register_audio_stubs(void) {
    return register_rows(0);
}

int d2r_register_bink_playback_stubs(void) {
    return register_rows(1);
}

int d2r_register_audio_stub_dsound_ordinals(uint32_t create_ordinal,
                                            uint32_t enumerate_ordinal) {
    if (create_ordinal == 0 || enumerate_ordinal == 0 ||
        create_ordinal == enumerate_ordinal)
        return -1;
    int rc = 0;
    if (d2r_register_shim_ordinal_ex("dsound.dll", create_ordinal,
                                     stub_directsoundcreate, 3,
                                     D2R_CONV_STDCALL, "audio_stub",
                                     "audio_stub DirectSoundCreate failure "
                                     "body bound to a verified ordinal "
                                     "(delegating callers: audio_deferred, "
                                     "the ordinal bindings)",
                                     D2R_SHIM_STUB) != 0)
        rc = -1;
    if (d2r_register_shim_ordinal_ex("dsound.dll", enumerate_ordinal,
                                     stub_directsoundenumeratea, 2,
                                     D2R_CONV_STDCALL, "audio_stub",
                                     "audio_stub DirectSoundEnumerateA "
                                     "failure body bound to a verified "
                                     "ordinal (delegating callers: "
                                     "audio_deferred, the ordinal bindings)",
                                     D2R_SHIM_STUB) != 0)
        rc = -1;
    return rc;
}

uint32_t d2r_audio_stub_count(void) {
    return ID_COUNT;
}

const d2r_audio_stub_info *d2r_audio_stub_info_at(uint32_t i) {
    return i < ID_COUNT ? &g_rows[i].info : NULL;
}

uint32_t d2r_audio_stub_deferred_count(void) {
    return (uint32_t)(sizeof g_deferred / sizeof g_deferred[0]);
}

const d2r_audio_stub_deferred *d2r_audio_stub_deferred_at(uint32_t i) {
    return i < d2r_audio_stub_deferred_count() ? &g_deferred[i] : NULL;
}

uint64_t d2r_audio_stub_call_count(uint32_t i) {
    return i < ID_COUNT ? atomic_load(&g_calls[i]) : 0;
}

uint64_t d2r_audio_stub_dsound_create_calls(void) {
    return atomic_load(&g_dsound_create_calls);
}

uint64_t d2r_audio_stub_dsound_enumerate_calls(void) {
    return atomic_load(&g_dsound_enumerate_calls);
}

uint64_t d2r_audio_stub_total_calls(void) {
    uint64_t n = atomic_load(&g_dsound_create_calls) +
                 atomic_load(&g_dsound_enumerate_calls);
    for (uint32_t i = 0; i < ID_COUNT; i++) n += atomic_load(&g_calls[i]);
    return n;
}

void d2r_audio_stub_reset_counts(void) {
    for (uint32_t i = 0; i < ID_COUNT; i++) atomic_store(&g_calls[i], 0);
    atomic_store(&g_dsound_create_calls, 0);
    atomic_store(&g_dsound_enumerate_calls, 0);
}
