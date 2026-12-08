/* d2r/bink_smack_register.c — opt-in honest failure-stub registrar for the
 * fifteen binkw32.dll / smackw32.dll imports Game.exe 1.14d binds by name.
 * See include/d2r/bink_smack_register.h for the contracts and
 * docs/fleet/BINK_SMACK_REGISTER.md for the parity evidence.
 *
 * Every body returns 0 — the same documented diagnostic value the default
 * audio-stub table returns — and adds only argument validation and
 * counters. No body reads guest string data, writes guest memory, allocates
 * guest arena or calls back into guest code: pointer arguments are checked
 * with d2r_mem_is_mapped only (a mapped check never dereferences). */

#include "d2r/bink_smack_register.h"

#include <stdatomic.h>
#include <stddef.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"

/* ---- the imported set (must equal Game.exe 1.14d's IAT) ------------------- */
/* X(id, dll, name, nargs, kind). nargs is stack_bytes / 4 from the exact
 * "@N" decoration (FACT); the registrar refuses to run if a row's decoration
 * ever disagrees. The fifteen rows are the SIDECAR_ABI.md must-implement
 * subset — any import Game.exe gains beyond them stays unregistered here and
 * the dispatcher traps loudly by name (the parity test pins set equality). */
#define BINK_SMACK_LIST(X)                                                    \
    X(BINK_OPEN,        "binkw32.dll", "_BinkOpen@8",            2, OPEN)     \
    X(BINK_CLOSE,       "binkw32.dll", "_BinkClose@4",           1, OBJECT)   \
    X(BINK_DOFRAME,     "binkw32.dll", "_BinkDoFrame@4",         1, OBJECT)   \
    X(BINK_NEXTFRAME,   "binkw32.dll", "_BinkNextFrame@4",       1, OBJECT)   \
    X(BINK_COPYTOBUF,   "binkw32.dll", "_BinkCopyToBuffer@28",   7, COPY)     \
    X(BINK_DDSURFTYPE,  "binkw32.dll", "_BinkDDSurfaceType@4",   1, OBJECT)   \
    X(BINK_OPENDSOUND,  "binkw32.dll", "_BinkOpenDirectSound@4", 1, OPEN)     \
    X(BINK_SETSNDSYS,   "binkw32.dll", "_BinkSetSoundSystem@8",  2, SET)      \
    X(BINK_WAIT,        "binkw32.dll", "_BinkWait@4",            1, OBJECT)   \
    X(SMACK_OPEN,       "smackw32.dll", "_SmackOpen@12",         3, OPEN)     \
    X(SMACK_CLOSE,      "smackw32.dll", "_SmackClose@4",         1, OBJECT)   \
    X(SMACK_DOFRAME,    "smackw32.dll", "_SmackDoFrame@4",       1, OBJECT)   \
    X(SMACK_NEXTFRAME,  "smackw32.dll", "_SmackNextFrame@4",     1, OBJECT)   \
    X(SMACK_TOBUFFER,   "smackw32.dll", "_SmackToBuffer@28",     7, COPY)     \
    X(SMACK_WAIT,       "smackw32.dll", "_SmackWait@4",          1, OBJECT)

enum row_id {
#define X(id, dll, name, nargs, kind) ID_##id,
    BINK_SMACK_LIST(X)
#undef X
    ID_COUNT
};

#define X(id, dll, name, nargs, kind)                                         \
    {dll, name, (uint32_t)(4 * (nargs)), D2R_BSMACK_##kind, ST_##id},
#define ST_BINK_OPEN                                                          \
    "EAX 0 = NULL handle (cannot open); name/GUID pointer validated, never read"
#define ST_BINK_CLOSE                                                         \
    "EAX 0 = nothing done (no decode/surface); nonzero handles counted as alien"
#define ST_BINK_DOFRAME ST_BINK_CLOSE
#define ST_BINK_NEXTFRAME ST_BINK_CLOSE
#define ST_BINK_COPYTOBUF                                                     \
    "EAX 0 = nothing copied (no blit); dst pointer validated, guest memory never written"
#define ST_BINK_DDSURFTYPE ST_BINK_CLOSE
#define ST_BINK_OPENDSOUND ST_BINK_OPEN
#define ST_BINK_SETSNDSYS                                                     \
    "EAX 0; configuration plug, arguments never dereferenced"
#define ST_BINK_WAIT ST_BINK_CLOSE
#define ST_SMACK_OPEN ST_BINK_OPEN
#define ST_SMACK_CLOSE ST_BINK_CLOSE
#define ST_SMACK_DOFRAME ST_BINK_CLOSE
#define ST_SMACK_NEXTFRAME ST_BINK_CLOSE
#define ST_SMACK_TOBUFFER ST_BINK_COPYTOBUF
#define ST_SMACK_WAIT ST_BINK_CLOSE

static const d2r_bink_smack_stub_info k_rows[ID_COUNT] = {
    BINK_SMACK_LIST(X)
};

#undef ST_BINK_OPEN
#undef ST_BINK_CLOSE
#undef ST_BINK_DOFRAME
#undef ST_BINK_NEXTFRAME
#undef ST_BINK_COPYTOBUF
#undef ST_BINK_DDSURFTYPE
#undef ST_BINK_OPENDSOUND
#undef ST_BINK_SETSNDSYS
#undef ST_BINK_WAIT
#undef ST_SMACK_OPEN
#undef ST_SMACK_CLOSE
#undef ST_SMACK_DOFRAME
#undef ST_SMACK_NEXTFRAME
#undef ST_SMACK_TOBUFFER
#undef ST_SMACK_WAIT
#undef X

/* ---- diagnostics ------------------------------------------------------------ */

static _Atomic uint64_t g_calls[ID_COUNT];
static _Atomic uint64_t g_refusals;      /* OPEN/COPY: NULL/unmapped pointer */
static _Atomic uint64_t g_alien_handles; /* OBJECT/COPY: handle never issued */

/* A nonzero pointer is usable when its whole range is committed in the
 * arena. The mapped query reads nothing: an unmapped argument must refuse
 * in diagnostics, not fault. There is no write-permission query yet — a
 * read-only slot still raises the arena trap on any real store, which this
 * stub never attempts. */
static int ptr_ok(d2r_cpu *c, uint32_t addr, uint32_t len) {
    return addr != 0 && d2r_mem_is_mapped(c->mem, addr, len);
}

/* ---- kind bodies (each row's shim funnels into its kind) --------------------- */
/* Body names intentionally match the uppercase kind tokens in the list so a
 * plain token paste selects them. */

/* OPEN — BinkOpen/SmackOpen/BinkOpenDirectSound. a[0] = name/GUID pointer
 * (NAME-INFERENCE). NULL or unmapped: this open can never produce an
 * object — count the refusal and answer 0, the NULL handle. One byte is
 * range-checked; the string itself is never read. */
static uint32_t kind_OPEN(uint32_t idx, d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add_explicit(&g_calls[idx], 1, memory_order_relaxed);
    if (!ptr_ok(c, a[0], 1))
        atomic_fetch_add_explicit(&g_refusals, 1, memory_order_relaxed);
    return 0;
}

/* OBJECT — Close/DoFrame/NextFrame/Wait/DDSurfaceType. a[0] = handle
 * (NAME-INFERENCE). This registrar never issues a handle, so a nonzero
 * handle cannot have come from here: count it as alien, do nothing else.
 * Real BinkClose/SmackClose are void; the deterministic EAX 0 is a
 * documented diagnostic, not a claimed success. */
static uint32_t kind_OBJECT(uint32_t idx, d2r_cpu *c, const uint32_t *a) {
    (void)c;
    atomic_fetch_add_explicit(&g_calls[idx], 1, memory_order_relaxed);
    if (a[0] != 0)
        atomic_fetch_add_explicit(&g_alien_handles, 1,
                                  memory_order_relaxed);
    return 0;
}

/* COPY — BinkCopyToBuffer/SmackToBuffer. a[0] = handle, a[1] = destination
 * pointer (NAME-INFERENCE; the @28 byte count is FACT). Never blits: the
 * destination is only range-checked (4 bytes), never written, and the
 * answer is 0 = nothing copied. */
static uint32_t kind_COPY(uint32_t idx, d2r_cpu *c, const uint32_t *a) {
    atomic_fetch_add_explicit(&g_calls[idx], 1, memory_order_relaxed);
    if (a[0] != 0)
        atomic_fetch_add_explicit(&g_alien_handles, 1,
                                  memory_order_relaxed);
    if (!ptr_ok(c, a[1], 4))
        atomic_fetch_add_explicit(&g_refusals, 1, memory_order_relaxed);
    return 0;
}

/* SET — BinkSetSoundSystem. Configuration plug: arguments recorded in the
 * call count only, never dereferenced. */
static uint32_t kind_SET(uint32_t idx, d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    atomic_fetch_add_explicit(&g_calls[idx], 1, memory_order_relaxed);
    return 0;
}

/* ---- one shim per imported name ----------------------------------------------- */

#define X(id, dll, name, nargs, kind)                                         \
    static uint32_t stub_##id(d2r_cpu *c, const uint32_t *a) {                \
        return kind_##kind((uint32_t)ID_##id, c, a);                          \
    }
BINK_SMACK_LIST(X)
#undef X

static d2r_shim_fn k_shims[ID_COUNT] = {
#define X(id, dll, name, nargs, kind) stub_##id,
    BINK_SMACK_LIST(X)
#undef X
};

/* ---- public API -------------------------------------------------------------- */

static uint32_t decoration_bytes(const char *name) {
    const char *at = name;
    while (*at && *at != '@') at++;
    if (*at != '@' || !at[1]) return 0;
    uint32_t n = 0;
    for (const char *d = at + 1; *d; d++) {
        if (*d < '0' || *d > '9') return 0;
        n = n * 10u + (uint32_t)(*d - '0');
    }
    return n;
}

int d2r_register_bink_smack_stubs(void) {
    /* Table self-check, loud: a row whose @N decoration does not equal its
     * stack_bytes would guess a stack cleanup — refuse the whole registrar. */
    for (uint32_t i = 0; i < ID_COUNT; i++) {
        uint32_t nargs = k_rows[i].stack_bytes / 4u;
        if (decoration_bytes(k_rows[i].name) != k_rows[i].stack_bytes ||
            nargs == 0 || k_rows[i].stack_bytes % 4u != 0 ||
            nargs > D2R_SHIM_MAX_ARGS)
            return -1;
    }
    int rc = 0;
    for (uint32_t i = 0; i < ID_COUNT; i++) {
        if (d2r_register_shim_ex(k_rows[i].dll, k_rows[i].name, k_shims[i],
                                 k_rows[i].stack_bytes / 4u,
                                 D2R_CONV_STDCALL, "audio_stub",
                                 "deliberately unavailable vendor codecs "
                                 "(Bink/Smacker): documented failure values, "
                                 "no fabricated COM object, decoration "
                                 "self-checked against stack_bytes",
                                 D2R_SHIM_STUB) != 0)
            rc = -1;
    }
    return rc;
}

uint32_t d2r_bink_smack_stub_count(void) {
    return ID_COUNT;
}

const d2r_bink_smack_stub_info *d2r_bink_smack_stub_at(uint32_t i) {
    return i < ID_COUNT ? &k_rows[i] : NULL;
}

uint64_t d2r_bink_smack_stub_calls(uint32_t i) {
    return i < ID_COUNT ? atomic_load(&g_calls[i]) : 0;
}

uint64_t d2r_bink_smack_stub_refusals(void) {
    return atomic_load(&g_refusals);
}

uint64_t d2r_bink_smack_stub_alien_handles(void) {
    return atomic_load(&g_alien_handles);
}

void d2r_bink_smack_stub_reset(void) {
    for (uint32_t i = 0; i < ID_COUNT; i++) atomic_store(&g_calls[i], 0);
    atomic_store(&g_refusals, 0);
    atomic_store(&g_alien_handles, 0);
}
