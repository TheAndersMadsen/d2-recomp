/* d2r/socket_stub_adapters.c — WS2_32 by-ordinal import adapters (offline
 * Winsock stub). See socket_stub_adapters.h and
 * docs/reversing/adapters/SOCKETS.md for the model and the evidence behind
 * every ordinal -> API binding and stack size.
 *
 * No host sockets: this file includes no socket headers and calls no
 * network function. Guest output buffers are written only where the API
 * documents a result (WSADATA, the inet_ntoa string); failure paths never
 * touch them. */
#include "d2r/socket_stub_adapters.h"

#include <stdatomic.h>
#include <stddef.h>
#include <string.h>

#include "d2r/address_space.h"
#include "d2r/winshim.h"

static _Atomic uint32_t g_depth;       /* live WSAStartup nesting          */
static _Atomic int      g_policy;      /* d2r_socket_startup_policy        */
static _Atomic uint64_t g_failures;
static _Atomic uint32_t g_gen = 1;     /* invalidates cached ntoa buffers  */

/* One 16-byte guest buffer per native thread (Winsock's inet_ntoa buffer
 * is per thread). Keyed by arena and generation so a recreated arena never
 * sees a stale address. The block is never freed: one small allocation per
 * thread that ever calls inet_ntoa. */
static _Thread_local struct {
    d2r_memory *mem;
    uint32_t    gen;
    uint32_t    addr;
} t_ntoa;

/* ---- helpers ---------------------------------------------------------- */

static uint32_t net_fail(uint32_t ret) {
    atomic_fetch_add(&g_failures, 1);
    d2r_SetLastError(atomic_load(&g_depth) ? D2R_WSAENETDOWN
                                           : D2R_WSANOTINITIALISED);
    return ret;
}

static int guest_byte(d2r_memory *mem, uint32_t addr, uint8_t *out) {
    if (!mem || !d2r_mem_is_mapped(mem, addr, 1)) return 0;
    *out = d2r_load8(mem, addr, 0);
    return 1;
}

/* Read a NUL-terminated guest string (<= cap-1 chars). 0 if unmapped or too
 * long. */
static int guest_cstr(d2r_memory *mem, uint32_t addr, char *buf, size_t cap) {
    if (!addr) return 0;
    for (size_t i = 0; i < cap; i++) {
        uint8_t b;
        if (!guest_byte(mem, addr + (uint32_t)i, &b)) return 0;
        buf[i] = (char)b;
        if (!b) return 1;
    }
    return 0;
}

/* ---- pure helpers ------------------------------------------------------ */

static uint32_t sk_htons(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    uint32_t v = a[0] & 0xFFFFu;
    return ((v & 0xFFu) << 8) | (v >> 8);
}

/* inet_addr: 1-4 dotted parts, each decimal / 0octal / 0xhex; the last part
 * fills every remaining low-order byte. Invalid or empty -> INADDR_NONE.
 * Trailing whitespace after the address is tolerated; anything else is not. */
static uint32_t sk_inet_addr(d2r_cpu *c, const uint32_t *a) {
    char s[64];
    if (!guest_cstr(c->mem, a[0], s, sizeof s)) return D2R_INADDR_NONE;
    uint64_t part[4];
    int n = 0;
    const char *p = s;
    for (;;) {
        uint32_t base = 10;
        uint64_t v = 0;
        int digits = 0;
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
            base = 16;
            p += 2;
        } else if (p[0] == '0') {
            base = 8;
        }
        for (;; p++) {
            int d;
            if (*p >= '0' && *p <= '9') d = *p - '0';
            else if (base == 16 && *p >= 'a' && *p <= 'f') d = *p - 'a' + 10;
            else if (base == 16 && *p >= 'A' && *p <= 'F') d = *p - 'A' + 10;
            else break;
            if ((uint32_t)d >= base) return D2R_INADDR_NONE;
            v = v * base + (uint64_t)d;
            if (v > 0xFFFFFFFFull) return D2R_INADDR_NONE;
            digits++;
        }
        if (!digits) return D2R_INADDR_NONE;
        part[n++] = v;
        if (*p == '.') {
            if (n == 4) return D2R_INADDR_NONE;
            p++;
            continue;
        }
        break;
    }
    for (; *p; p++)
        if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
            return D2R_INADDR_NONE;
    uint64_t host;
    switch (n) {
    case 1: host = part[0]; break;
    case 2:
        if (part[0] > 0xFF || part[1] > 0xFFFFFF) return D2R_INADDR_NONE;
        host = (part[0] << 24) | part[1];
        break;
    case 3:
        if (part[0] > 0xFF || part[1] > 0xFF || part[2] > 0xFFFF)
            return D2R_INADDR_NONE;
        host = (part[0] << 24) | (part[1] << 16) | part[2];
        break;
    default:
        if (part[0] > 0xFF || part[1] > 0xFF || part[2] > 0xFF ||
            part[3] > 0xFF)
            return D2R_INADDR_NONE;
        host = (part[0] << 24) | (part[1] << 16) | (part[2] << 8) | part[3];
        break;
    }
    /* network byte order, read back as a little-endian dword */
    return (uint32_t)(((host & 0xFFu) << 24) | ((host & 0xFF00u) << 8) |
                      ((host >> 8) & 0xFF00u) | (host >> 24));
}

/* inet_ntoa(struct in_addr by value): "a.b.c.d" in a per-thread guest
 * buffer; the first octet is the low byte of the dword. NULL on failure. */
static uint32_t sk_inet_ntoa(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t gen = atomic_load(&g_gen);
    if (t_ntoa.mem != mem || t_ntoa.gen != gen || !t_ntoa.addr) {
        uint32_t heap = d2r_GetProcessHeap(mem);
        uint32_t blk = heap ? d2r_HeapAlloc(mem, heap, D2R_HEAP_ZERO_MEMORY, 16)
                            : 0;
        if (!blk) return 0;
        t_ntoa.mem = mem;
        t_ntoa.gen = gen;
        t_ntoa.addr = blk;
    }
    char text[16];
    size_t n = 0;
    for (int i = 0; i < 4; i++) {
        unsigned v = (a[0] >> (8 * i)) & 0xFFu;
        char d[3];
        int k = 0;
        do {
            d[k++] = (char)('0' + v % 10);
            v /= 10;
        } while (v);
        while (k) text[n++] = d[--k];
        if (i < 3) text[n++] = '.';
    }
    text[n++] = 0;
    for (size_t i = 0; i < n; i++)
        d2r_store8(mem, t_ntoa.addr + (uint32_t)i, (uint8_t)text[i], 0);
    return t_ntoa.addr;
}

/* __WSAFDIsSet(SOCKET, fd_set*): membership test over the guest fd_set
 * { u_int fd_count; SOCKET fd_array[64]; }. Never sets an error. */
static uint32_t sk_fdisset(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t set = a[1];
    if (!set || !d2r_mem_is_mapped(mem, set, 4)) return 0;
    uint32_t count = d2r_load32(mem, set, 0);
    if (count > 64u) count = 64u;
    if (!count || !d2r_mem_is_mapped(mem, set + 4u, count * 4u)) return 0;
    for (uint32_t i = 0; i < count; i++)
        if (d2r_load32(mem, set + 4u + 4u * i, 0) == a[0]) return 1;
    return 0;
}

static uint32_t sk_wsagetlasterror(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return d2r_GetLastError();
}

static uint32_t sk_wsasetlasterror(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    d2r_SetLastError(a[0]);
    return 0; /* void API */
}

/* ---- startup / cleanup ------------------------------------------------- */

static void put_str(d2r_memory *mem, uint32_t addr, const char *s) {
    for (; *s; s++, addr++) d2r_store8(mem, addr, (uint8_t)*s, 0);
}

/* WSAStartup returns its error code directly; last-error is not touched. */
static uint32_t sk_wsastartup(d2r_cpu *c, const uint32_t *a) {
    d2r_memory *mem = c->mem;
    uint32_t req = a[0] & 0xFFFFu, data = a[1];
    if (atomic_load(&g_policy) == D2R_SOCKET_STARTUP_REFUSE) {
        atomic_fetch_add(&g_failures, 1);
        return D2R_WSASYSNOTREADY;
    }
    if (!data || !d2r_mem_is_mapped(mem, data, D2R_WSADATA_SIZE)) {
        atomic_fetch_add(&g_failures, 1);
        return D2R_WSAEFAULT;
    }
    uint32_t major = req & 0xFFu, minor = req >> 8;
    if (major == 0) {
        atomic_fetch_add(&g_failures, 1);
        return D2R_WSAVERNOTSUPPORTED;
    }
    uint32_t ver = req;
    if (major > 2 || (major == 2 && minor > 2)) ver = D2R_WSA_VERSION_HIGH;
    for (uint32_t i = 0; i < D2R_WSADATA_SIZE; i += 4)
        d2r_store32(mem, data + i, 0, 0);
    d2r_store16(mem, data + D2R_WSADATA_OFF_VERSION, (uint16_t)ver, 0);
    d2r_store16(mem, data + D2R_WSADATA_OFF_HIGHVERSION,
                (uint16_t)D2R_WSA_VERSION_HIGH, 0);
    put_str(mem, data + D2R_WSADATA_OFF_DESCRIPTION,
            "d2r offline Winsock stub");
    put_str(mem, data + D2R_WSADATA_OFF_STATUS,
            "No network: every operation fails with WSAENETDOWN");
    /* iMaxSockets / iMaxUdpDg stay 0: no socket can ever be created. */
    atomic_fetch_add(&g_depth, 1);
    return 0;
}

static uint32_t sk_wsacleanup(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    uint32_t d = atomic_load(&g_depth);
    while (d) {
        if (atomic_compare_exchange_weak(&g_depth, &d, d - 1)) return 0;
    }
    return net_fail((uint32_t)D2R_SOCKET_ERROR);
}

/* ---- network operations: all fail -------------------------------------- */

/* SOCKET_ERROR family: bind connect listen closesocket ioctlsocket recv
 * send select setsockopt getsockname getpeername gethostname. */
static uint32_t sk_error(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return net_fail((uint32_t)D2R_SOCKET_ERROR);
}

/* INVALID_SOCKET family: socket accept. */
static uint32_t sk_invalid_socket(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return net_fail(D2R_INVALID_SOCKET);
}

/* NULL-hostent family: gethostbyname. No lookup of any kind is made. */
static uint32_t sk_null(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    (void)a;
    return net_fail(0);
}

/* ---- table ------------------------------------------------------------- */

/* Ordinal -> name and stack dwords, with the evidence tier of every row.
 *
 * DUAL (7 rows): catalogue-backed arities with retained caller-side
 *   corroboration from the bounded conservative review; see SOCKETS.md
 *   for proof sites, assumptions and rejected historical solver claims.
 * CATALOGUE (17 rows): verified SDK signatures and public export evidence;
 *   no accepted caller-side proof is claimed for these rows.
 * PENDING: none today; such a row would NOT be registered and a guest
 *   reaching it would trap instead of getting a guessed stack cleanup. */
static const d2r_socket_stub_adapter k_table[] = {
    {1,   "accept",          sk_invalid_socket, 3, D2R_SOCKET_PROOF_CATALOGUE},
    {2,   "bind",            sk_error,          3, D2R_SOCKET_PROOF_CATALOGUE},
    {3,   "closesocket",     sk_error,          1, D2R_SOCKET_PROOF_DUAL},
    {4,   "connect",         sk_error,          3, D2R_SOCKET_PROOF_CATALOGUE},
    {5,   "getpeername",     sk_error,          3, D2R_SOCKET_PROOF_CATALOGUE},
    {6,   "getsockname",     sk_error,          3, D2R_SOCKET_PROOF_DUAL},
    {9,   "htons",           sk_htons,          1, D2R_SOCKET_PROOF_CATALOGUE},
    {10,  "ioctlsocket",     sk_error,          3, D2R_SOCKET_PROOF_DUAL},
    {11,  "inet_addr",       sk_inet_addr,      1, D2R_SOCKET_PROOF_CATALOGUE},
    {12,  "inet_ntoa",       sk_inet_ntoa,      1, D2R_SOCKET_PROOF_DUAL},
    {13,  "listen",          sk_error,          2, D2R_SOCKET_PROOF_CATALOGUE},
    {15,  "ntohs",           sk_htons,          1, D2R_SOCKET_PROOF_CATALOGUE},
    {16,  "recv",            sk_error,          4, D2R_SOCKET_PROOF_CATALOGUE},
    {18,  "select",          sk_error,          5, D2R_SOCKET_PROOF_CATALOGUE},
    {19,  "send",            sk_error,          4, D2R_SOCKET_PROOF_DUAL},
    {21,  "setsockopt",      sk_error,          5, D2R_SOCKET_PROOF_CATALOGUE},
    {23,  "socket",          sk_invalid_socket, 3, D2R_SOCKET_PROOF_CATALOGUE},
    {52,  "gethostbyname",   sk_null,           1, D2R_SOCKET_PROOF_CATALOGUE},
    {57,  "gethostname",     sk_error,          2, D2R_SOCKET_PROOF_CATALOGUE},
    {111, "WSAGetLastError", sk_wsagetlasterror, 0, D2R_SOCKET_PROOF_DUAL},
    {112, "WSASetLastError", sk_wsasetlasterror, 1, D2R_SOCKET_PROOF_CATALOGUE},
    {115, "WSAStartup",      sk_wsastartup,     2, D2R_SOCKET_PROOF_DUAL},
    {116, "WSACleanup",      sk_wsacleanup,     0, D2R_SOCKET_PROOF_CATALOGUE},
    {151, "__WSAFDIsSet",    sk_fdisset,        2, D2R_SOCKET_PROOF_CATALOGUE},
};

#define K_COUNT (sizeof k_table / sizeof k_table[0])

const d2r_socket_stub_adapter *d2r_socket_stub_table(uint32_t *count) {
    if (count) *count = (uint32_t)K_COUNT;
    return k_table;
}

int d2r_register_socket_stubs(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < K_COUNT; i++) {
        const d2r_socket_stub_adapter *r = &k_table[i];
        if (r->proof == D2R_SOCKET_PROOF_PENDING)
            continue; /* unverified: never bind a guessed stack cleanup */
        if (d2r_register_shim_ordinal_ex("WS2_32.dll", r->ordinal, r->fn,
                                         r->nargs, D2R_CONV_STDCALL,
                                         "socket_stub",
                                         "offline sockets: documented failure "
                                         "values (WSANOTINITIALISED/"
                                         "WSAENETDOWN), no host socket API "
                                         "call, outputs untouched on failure",
                                         D2R_SHIM_STUB) != 0)
            return -1;
        n++;
    }
    return (int)n;
}

void d2r_socket_stub_set_startup_policy(d2r_socket_startup_policy policy) {
    atomic_store(&g_policy, (int)policy);
}

d2r_socket_stub_stats d2r_socket_stub_get_stats(void) {
    d2r_socket_stub_stats s;
    s.failures = atomic_load(&g_failures);
    s.startup_depth = atomic_load(&g_depth);
    return s;
}

void d2r_socket_stub_reset(void) {
    atomic_store(&g_depth, 0);
    atomic_store(&g_policy, D2R_SOCKET_STARTUP_ACCEPT);
    atomic_store(&g_failures, 0);
    atomic_fetch_add(&g_gen, 1);
}
