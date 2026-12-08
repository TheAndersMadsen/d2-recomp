/* d2r/ordinal_bindings.c — census-exact ordinal-keyed import bindings.
 * See include/d2r/ordinal_bindings.h for the per-DLL contract and
 * docs/fleet/ORDINAL_BINDINGS.md for the census evidence behind every row.
 *
 * This file owns NO import bodies except the ijl11.dll failure stubs, whose
 * ABI is deliberately unverified (proof PENDING, never registered). WS2_32
 * handlers resolve through the socket-stub table and DSOUND registration
 * delegates to the audio-stub lane, so behaviour keeps a single source of
 * truth and only identities are duplicated here — as data, checked for
 * parity on every resolve. */
#include "d2r/ordinal_bindings.h"

#include <string.h>
#include <strings.h>

#include "d2r/audio_stub_adapters.h"
#include "d2r/socket_stub_adapters.h"

/* ---- the ijl11.dll direct failure bodies -------------------------------- */
/* The catalogue records the ordinals as observed but unverified ("No name
 * or stack cleanup is inferred"): the honest body returns 0/NULL and this
 * module never registers it. A guessed stdcall arity could corrupt the
 * caller's stack silently; leaving the thunk unbound makes the dispatcher
 * trap loudly by name instead. Exposed for the future ijl11 lane. */
static uint32_t ijl_unimplemented(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return 0;
}

/* ---- the census table ----------------------------------------------------- */
/* Every ordinal import of the three ordinal-only DLLs of 1.14d Game.exe
 * (tools/recomp/pe.py over priv/game/1.14d/Game.exe; ordinals and names are
 * facts). WS2_32 arities are the verified catalogue stack_bytes / 4 and are
 * cross-checked against the socket-stub table on every resolve. */
static const d2r_ordinal_binding k_rows[] = {
    /* WS2_32.dll — 24 rows, fn == NULL: resolve via the stub table. */
    {"WS2_32.dll", 1,   "accept",          NULL, 3, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 2,   "bind",            NULL, 3, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 3,   "closesocket",     NULL, 1, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 4,   "connect",         NULL, 3, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 5,   "getpeername",     NULL, 3, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 6,   "getsockname",     NULL, 3, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 9,   "htons",           NULL, 1, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 10,  "ioctlsocket",     NULL, 3, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 11,  "inet_addr",       NULL, 1, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 12,  "inet_ntoa",       NULL, 1, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 13,  "listen",          NULL, 2, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 15,  "ntohs",           NULL, 1, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 16,  "recv",            NULL, 4, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 18,  "select",          NULL, 5, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 19,  "send",            NULL, 4, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 21,  "setsockopt",      NULL, 5, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 23,  "socket",          NULL, 3, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 52,  "gethostbyname",   NULL, 1, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 57,  "gethostname",     NULL, 2, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 111, "WSAGetLastError", NULL, 0, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 112, "WSASetLastError", NULL, 1, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 115, "WSAStartup",      NULL, 2, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 116, "WSACleanup",      NULL, 0, D2R_ORDINAL_PROOF_CATALOGUE},
    {"WS2_32.dll", 151, "__WSAFDIsSet",    NULL, 2, D2R_ORDINAL_PROOF_CATALOGUE},
    /* DSOUND.dll — catalogue-verified identities; bodies via the helper. */
    {"DSOUND.dll", 1, "DirectSoundCreate",     NULL, 3, D2R_ORDINAL_PROOF_CATALOGUE},
    {"DSOUND.dll", 2, "DirectSoundEnumerateA", NULL, 2, D2R_ORDINAL_PROOF_CATALOGUE},
    /* ijl11.dll — observed ordinals, unverified ABI: direct PENDING rows. */
    {"ijl11.dll", 2, NULL, ijl_unimplemented, 0, D2R_ORDINAL_PROOF_PENDING},
    {"ijl11.dll", 3, NULL, ijl_unimplemented, 0, D2R_ORDINAL_PROOF_PENDING},
    {"ijl11.dll", 5, NULL, ijl_unimplemented, 0, D2R_ORDINAL_PROOF_PENDING},
};

#define K_COUNT (sizeof k_rows / sizeof k_rows[0])

uint32_t d2r_ordinal_binding_count(void) {
    return (uint32_t)K_COUNT;
}

const d2r_ordinal_binding *d2r_ordinal_binding_at(uint32_t i) {
    return i < K_COUNT ? &k_rows[i] : NULL;
}

const d2r_ordinal_binding *d2r_ordinal_binding_find(const char *dll,
                                                    uint32_t ordinal) {
    if (!dll) return NULL;
    for (uint32_t i = 0; i < K_COUNT; i++)
        if (k_rows[i].ordinal == ordinal &&
            strcasecmp(k_rows[i].dll, dll) == 0)
            return &k_rows[i];
    return NULL;
}

/* WS2_32 rows are identity-only: produce the handler from the offline
 * socket-stub table, but only when that table independently agrees on the
 * name↔ordinal↔arity triple. A disagreement means one of the tables drifted
 * from the binary — fail loudly (-1), never guess. */
static int resolve_ws2(const d2r_ordinal_binding *b,
                       d2r_ordinal_resolve *out) {
    uint32_t n = 0;
    const d2r_socket_stub_adapter *t = d2r_socket_stub_table(&n);
    for (uint32_t i = 0; i < n; i++) {
        if (strcmp(t[i].name, b->name) != 0) continue;
        if (t[i].ordinal != b->ordinal || t[i].nargs != b->nargs ||
            t[i].proof == D2R_SOCKET_PROOF_PENDING)
            return -1;
        if (out) {
            out->fn = t[i].fn;
            out->nargs = t[i].nargs;
        }
        return 0;
    }
    return -1; /* no name-keyed row: the name-keyed path cannot resolve it */
}

int d2r_ordinal_binding_resolve(const char *dll, uint32_t ordinal,
                                d2r_ordinal_resolve *out) {
    if (out)
        *out = (d2r_ordinal_resolve){0};
    const d2r_ordinal_binding *b = d2r_ordinal_binding_find(dll, ordinal);
    if (!b) return -1;
    if (out) {
        out->name = b->name;
        out->fn = b->fn;
        out->nargs = b->nargs;
        out->proof = b->proof;
    }
    if (!b->fn && b->name && strcasecmp(b->dll, "WS2_32.dll") == 0)
        return resolve_ws2(b, out);
    return 0;
}

/* ---- registration --------------------------------------------------------- */

int d2r_ordinal_bindings_register_dsound(uint32_t create_ordinal,
                                         uint32_t enumerate_ordinal) {
    /* Same contract as d2r_register_audio_stub_dsound_ordinals, which stays
     * the single owner of the DirectSound bodies and their validation. */
    return d2r_register_audio_stub_dsound_ordinals(create_ordinal,
                                                   enumerate_ordinal);
}

int d2r_ordinal_bindings_init(void) {
    const d2r_ordinal_binding *c =
        d2r_ordinal_binding_find("DSOUND.dll", D2R_ORDINAL_DSOUND_CREATE);
    const d2r_ordinal_binding *e =
        d2r_ordinal_binding_find("DSOUND.dll", D2R_ORDINAL_DSOUND_ENUMERATE);
    if (!c || !e || !c->name || !e->name ||
        strcmp(c->name, "DirectSoundCreate") != 0 ||
        strcmp(e->name, "DirectSoundEnumerateA") != 0)
        return -1; /* the table drifted from the documented mapping */
    return d2r_ordinal_bindings_register_dsound(D2R_ORDINAL_DSOUND_CREATE,
                                                D2R_ORDINAL_DSOUND_ENUMERATE);
}
