/* Authored native transport; no game code or instruction bytes. */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1
#include "d2r/winsock_adapters.h"
#include "d2r/winshim.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <limits.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define SLOT_COUNT 1024u
#define BAD UINT32_MAX
/* A slot is pinned across host calls. Close invalidates the guest token and
 * shuts down pending I/O; the host descriptor closes only after the last pin.
 * No global mutex is held across blocking socket or resolver calls. */
typedef struct socket_slot {
    uint32_t token, refs;
    uint64_t epoch;
    int fd, live, type, nonblock, connecting, connect_error;
    unsigned shut;
    unsigned gate_read, gate_fault;  /* gate-hook facts (see hook block) */
} socket_slot;
static socket_slot slots[SLOT_COUNT];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t depth, next_token = 0x53000000u;
static uint64_t epoch = 1;
static _Atomic uint32_t generation = 1;
static _Atomic int mode = D2R_WINSOCK_FROM_ENV;
static _Thread_local struct { d2r_memory *mem; uint32_t gen, hostent; } tls;

uint32_t d2r_winsock_error_from_errno(int e) {
    switch (e) {
    case 0: return 0;
    case EINTR: return D2R_WSAEINTR;
    case EACCES: case EPERM: return D2R_WSAEACCES;
    case EFAULT: return D2R_WSAEFAULT;
    case EINVAL: return D2R_WSAEINVAL;
    case EMFILE: case ENFILE: return D2R_WSAEMFILE;
    case EAGAIN: return D2R_WSAEWOULDBLOCK;
#if EWOULDBLOCK != EAGAIN
    case EWOULDBLOCK: return D2R_WSAEWOULDBLOCK;
#endif
    case EINPROGRESS: return D2R_WSAEINPROGRESS;
    case EALREADY: return D2R_WSAEALREADY;
    case EBADF: case ENOTSOCK: return D2R_WSAENOTSOCK;
    case EDESTADDRREQ: return D2R_WSAEDESTADDRREQ;
    case EMSGSIZE: return D2R_WSAEMSGSIZE;
    case EPROTOTYPE: return D2R_WSAEPROTOTYPE;
    case ENOPROTOOPT: return D2R_WSAENOPROTOOPT;
    case EPROTONOSUPPORT: return D2R_WSAEPROTONOSUPPORT;
#ifdef ESOCKTNOSUPPORT
    case ESOCKTNOSUPPORT: return D2R_WSAESOCKTNOSUPPORT;
#endif
    case EOPNOTSUPP: return D2R_WSAEOPNOTSUPP;
#if defined(ENOTSUP) && ENOTSUP != EOPNOTSUPP
    case ENOTSUP: return D2R_WSAEOPNOTSUPP;
#endif
#ifdef EPFNOSUPPORT
    case EPFNOSUPPORT: return D2R_WSAEPFNOSUPPORT;
#endif
    case EAFNOSUPPORT: return D2R_WSAEAFNOSUPPORT;
    case EADDRINUSE: return D2R_WSAEADDRINUSE;
    case EADDRNOTAVAIL: return D2R_WSAEADDRNOTAVAIL;
    case ENETDOWN: return D2R_WSAENETDOWN;
    case ENETUNREACH: return D2R_WSAENETUNREACH;
    case ENETRESET: return D2R_WSAENETRESET;
    case ECONNABORTED: return D2R_WSAECONNABORTED;
    case ECONNRESET: case EPIPE: return D2R_WSAECONNRESET;
    case ENOMEM: case ENOBUFS: return D2R_WSAENOBUFS;
    case EISCONN: return D2R_WSAEISCONN;
    case ENOTCONN: return D2R_WSAENOTCONN;
#ifdef ESHUTDOWN
    case ESHUTDOWN: return D2R_WSAESHUTDOWN;
#endif
    case ETIMEDOUT: return D2R_WSAETIMEDOUT;
    case ECONNREFUSED: return D2R_WSAECONNREFUSED;
    case ELOOP: return D2R_WSAELOOP;
    case ENAMETOOLONG: return D2R_WSAENAMETOOLONG;
#ifdef EHOSTDOWN
    case EHOSTDOWN: return D2R_WSAEHOSTDOWN;
#endif
    case EHOSTUNREACH: return D2R_WSAEHOSTUNREACH;
#ifdef ECANCELED
    case ECANCELED: return D2R_WSAECONNABORTED;
#endif
    default: return D2R_WSAEINVAL; /* No host errno leaks into the guest ABI. */
    }
}
static uint32_t fail(uint32_t error) { d2r_SetLastError(error); return BAD; }
static uint32_t host_result(int rc, int error) {
    return rc < 0 ? fail(d2r_winsock_error_from_errno(error)) : (uint32_t)rc;
}

/* Egress containment. Rules change only during quiescent setup; their own
 * mutex keeps checks independent of the socket mutex held around connect. */
#define ALLOW_MAX 16u
#define ALLOW_TEXT (ALLOW_MAX * 19u + 8u)
typedef struct allow_rule { uint32_t net, mask; } allow_rule;
static pthread_mutex_t allow_lock = PTHREAD_MUTEX_INITIALIZER;
static allow_rule allow_rules[ALLOW_MAX] = {{0x7f000000u, 0xff000000u}};
static uint32_t allow_count = 1;
static int allow_explicit;
static _Atomic uint32_t blocked;

static int parse_allow(const char *spec, allow_rule *out, uint32_t *count) {
    char copy[1024];
    if (!spec || strlen(spec) >= sizeof copy) return -1;
    strcpy(copy, spec);
    *count = 0;
    char *save = NULL;
    for (char *tok = strtok_r(copy, ", \t", &save); tok; tok = strtok_r(NULL, ", \t", &save)) {
        if (!strcmp(tok, "none") && *count == 0 && !strtok_r(NULL, ", \t", &save)) return 0;
        if (*count == ALLOW_MAX) return -1;
        char *slash = strchr(tok, '/');
        unsigned prefix = 32;
        if (slash) {
            *slash = 0;
            const char *p = slash + 1;
            if (!*p || strlen(p) > 2 || strspn(p, "0123456789") != strlen(p)) return -1;
            prefix = (unsigned)atoi(p);
            if (prefix > 32) return -1;
        }
        unsigned char b[4];
        if (inet_pton(AF_INET, tok, b) != 1) return -1;
        uint32_t v = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
        uint32_t mask = prefix ? 0xffffffffu << (32 - prefix) : 0;
        out[*count].net = v & mask; out[*count].mask = mask; ++*count;
    }
    return *count ? 0 : -1;
}
int d2r_winsock_set_allowlist(const char *spec) {
    allow_rule rules[ALLOW_MAX]; uint32_t n = 0;
    if (spec && parse_allow(spec, rules, &n)) return -1;
    pthread_mutex_lock(&allow_lock);
    allow_explicit = spec != NULL;
    if (spec) { memcpy(allow_rules, rules, sizeof rules); allow_count = n; }
    pthread_mutex_unlock(&allow_lock);
    return 0;
}
void d2r_winsock_allowlist_text(char *out, size_t size) {
    if (!out || !size) return;
    size_t used = 0; out[0] = 0;
    pthread_mutex_lock(&allow_lock);
    if (!allow_count) snprintf(out, size, "none");
    for (uint32_t i = 0; i < allow_count && used < size; ++i) {
        uint32_t v = allow_rules[i].net, m = allow_rules[i].mask; unsigned prefix = 0;
        while (prefix < 32 && (m & (0x80000000u >> prefix))) ++prefix;
        int k = snprintf(out + used, size - used, "%s%u.%u.%u.%u/%u", i ? "," : "",
                         v >> 24, (v >> 16) & 255u, (v >> 8) & 255u, v & 255u, prefix);
        if (k < 0) break;
        used += (size_t)k;
    }
    pthread_mutex_unlock(&allow_lock);
}
int d2r_winsock_address_allowed(const unsigned char a[4]) {
    uint32_t v = (uint32_t)a[0] << 24 | (uint32_t)a[1] << 16 | (uint32_t)a[2] << 8 | a[3];
    int ok = 0;
    pthread_mutex_lock(&allow_lock);
    for (uint32_t i = 0; i < allow_count && !ok; ++i)
        ok = (v & allow_rules[i].mask) == allow_rules[i].net;
    pthread_mutex_unlock(&allow_lock);
    return ok;
}
static int allow_everything(void) {
    int open = 0;
    pthread_mutex_lock(&allow_lock);
    for (uint32_t i = 0; i < allow_count; ++i) open |= allow_rules[i].mask == 0;
    pthread_mutex_unlock(&allow_lock);
    return open;
}

/* Traffic log: JSON lines assembled off-lock, written whole under log_lock
 * so concurrent guest threads never interleave a line. Guest strings are
 * escaped; payloads are the exact bytes the host call transferred. */
static _Atomic int log_fd = -1;
static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;
static uint64_t log_seq;
static _Atomic uint32_t log_events, log_errors, next_log_tid = 1;
static _Atomic uint32_t would_block[3]; /* recv, send, accept */
static _Thread_local uint32_t log_tid;
typedef struct jbuf { char *p; size_t n, cap; int bad; } jbuf;
static void jb_reserve(jbuf *b, size_t extra) {
    if (b->bad || b->n + extra + 1 <= b->cap) return;
    size_t cap = b->cap ? b->cap : 256;
    while (cap < b->n + extra + 1) cap *= 2;
    char *p = realloc(b->p, cap);
    if (!p) { b->bad = 1; return; }
    b->p = p; b->cap = cap;
}
__attribute__((format(printf, 2, 3)))
static void jb_printf(jbuf *b, const char *fmt, ...) {
    va_list ap, again;
    va_start(ap, fmt); va_copy(again, ap);
    int k = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (k < 0) b->bad = 1;
    else jb_reserve(b, (size_t)k);
    if (!b->bad) { vsnprintf(b->p + b->n, b->cap - b->n, fmt, again); b->n += (size_t)k; }
    va_end(again);
}
static void jb_hex(jbuf *b, const unsigned char *d, size_t n) {
    static const char digits[] = "0123456789abcdef";
    jb_reserve(b, 2 * n);
    if (b->bad) return;
    for (size_t i = 0; i < n; ++i) {
        b->p[b->n++] = digits[d[i] >> 4]; b->p[b->n++] = digits[d[i] & 15];
    }
    b->p[b->n] = 0;
}
static void jb_str(jbuf *b, const char *key, const char *s) {
    jb_printf(b, ",\"%s\":\"", key);
    for (; *s; ++s) {
        unsigned char ch = (unsigned char)*s;
        if (ch == '"' || ch == '\\') jb_printf(b, "\\%c", ch);
        else if (ch < 0x20 || ch >= 0x7f) jb_printf(b, "\\u%04x", ch);
        else jb_printf(b, "%c", ch);
    }
    jb_printf(b, "\"");
}
static void jb_endpoint(jbuf *b, const char *key, const struct sockaddr_in *a) {
    const unsigned char *ip = (const unsigned char *)&a->sin_addr;
    jb_printf(b, ",\"%s\":\"%u.%u.%u.%u:%u\"", key, ip[0], ip[1], ip[2], ip[3],
              (unsigned)ntohs(a->sin_port));
}
static void jb_fd_endpoints(jbuf *b, int fd) {
    int saved = errno;
    struct sockaddr_in a; socklen_t len = sizeof a;
    if (!getsockname(fd, (struct sockaddr *)&a, &len) && a.sin_family == AF_INET)
        jb_endpoint(b, "local", &a);
    len = sizeof a;
    if (!getpeername(fd, (struct sockaddr *)&a, &len) && a.sin_family == AF_INET)
        jb_endpoint(b, "peer", &a);
    errno = saved;
}
static void jb_result(jbuf *b, uint32_t r) {
    if (r == BAD) jb_printf(b, ",\"rc\":-1,\"err\":%u", d2r_GetLastError());
    else jb_printf(b, ",\"rc\":%u", r);
}
static int log_begin(jbuf *b, const char *api, uint32_t token) {
    memset(b, 0, sizeof *b);
    if (atomic_load(&log_fd) < 0) return 0;
    if (!log_tid) log_tid = atomic_fetch_add(&next_log_tid, 1);
    struct timespec t; (void)clock_gettime(CLOCK_MONOTONIC, &t);
    jb_printf(b, "\"t\":%lld.%06ld,\"tid\":%u,\"api\":\"%s\"", (long long)t.tv_sec,
              (long)(t.tv_nsec / 1000), log_tid, api);
    if (token) jb_printf(b, ",\"sock\":\"%08x\"", token);
    return 1;
}
static int write_all(int fd, const char *p, size_t n) {
    while (n) {
        ssize_t w = write(fd, p, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return 0;
        p += w; n -= (size_t)w;
    }
    return 1;
}
static void log_end(jbuf *b) {
    int saved = errno, ok = 0, fd = atomic_load(&log_fd);
    if (!b->bad && fd >= 0) {
        char head[48];
        pthread_mutex_lock(&log_lock);
        int n = snprintf(head, sizeof head, "{\"seq\":%llu,", (unsigned long long)log_seq++);
        ok = write_all(fd, head, (size_t)n) && write_all(fd, b->p, b->n) && write_all(fd, "}\n", 2);
        pthread_mutex_unlock(&log_lock);
    }
    if (fd >= 0) atomic_fetch_add(ok ? &log_events : &log_errors, 1);
    free(b->p); b->p = NULL;
    errno = saved;
}
int d2r_winsock_set_traffic_log(int fd) {
    if (fd < -1) return -1;
    atomic_store(&log_fd, fd);
    return 0;
}

/* The C-side gate hook (docs/realm/WINSOCK_GATE_HOOK.md; realm slices 5-8
 * pinned the contract): one observational callback at the three points the
 * join boundary needs (adopt, first read, close) plus the teardown ENVELOPE
 * emitter the callback can request at close time. With no callback the
 * adapters behave exactly as without the hook -- every emit point returns
 * before touching any state, so the old path is byte-identical. */
static pthread_mutex_t gate_lock = PTHREAD_MUTEX_INITIALIZER;
static d2r_winsock_gate_fn gate_fn;
static void *gate_user;

int d2r_winsock_set_gate(d2r_winsock_gate_fn gate, void *user) {
    pthread_mutex_lock(&gate_lock);
    gate_fn = gate; gate_user = user;
    pthread_mutex_unlock(&gate_lock);
    return 0;
}
static void gate_snapshot(d2r_winsock_gate_fn *fn, void **user) {
    pthread_mutex_lock(&gate_lock);
    *fn = gate_fn; *user = gate_user;
    pthread_mutex_unlock(&gate_lock);
}
/* Link-fault errnos the pinned end-fact mapping calls "lost" (SLICE6's
 * reset fact; everything host-observable here, no timeout modeling). */
static int gate_lost_error(int e) {
    return e == ECONNRESET || e == EPIPE || e == ECONNABORTED ||
           e == ENETRESET || e == ETIMEDOUT;
}
static void gate_event_init(d2r_winsock_gate_event *ev, unsigned kind,
                            uint32_t sock) {
    memset(ev, 0, sizeof *ev);
    ev->kind = kind;
    ev->stream = 1;
    ev->sock = sock;
}
static void gate_endpoint(d2r_winsock_gate_event *ev, int fd,
                          const struct sockaddr_in *peer) {
    struct sockaddr_in a; socklen_t len = sizeof a;
    if (!getsockname(fd, (struct sockaddr *)&a, &len)) {
        const unsigned char *ip = (const unsigned char *)&a.sin_addr;
        ev->have_local = 1;
        memcpy(ev->local, ip, 4);
        ev->local_port = ntohs(a.sin_port);
    }
    if (peer) {
        ev->have_peer = 1;
        memcpy(ev->peer, (const unsigned char *)&peer->sin_addr, 4);
        ev->peer_port = ntohs(peer->sin_port);
    }
}
/* adopt-time: accept() handed the gate a fresh SERVER-side connection. */
static void gate_adopt_emit(uint32_t accepted, uint32_t listener, uint32_t rc,
                            int fd, const struct sockaddr_in *peer) {
    d2r_winsock_gate_fn fn; void *user;
    gate_snapshot(&fn, &user);
    if (!fn) return;
    d2r_winsock_gate_event ev;
    gate_event_init(&ev, D2R_WINSOCK_GATE_ADOPT, accepted);
    ev.listener = listener;
    ev.rc = rc;
    gate_endpoint(&ev, fd, peer);
    fn(&ev, user);
}
/* first-read-time: the first bytes a stream token reveals (a PEEK counts --
 * the presentation bytes are what the gate reads, moved or not). */
static void gate_read_emit(socket_slot *s, const unsigned char *p, uint32_t n) {
    if (s->type != SOCK_STREAM) return;
    int first;
    pthread_mutex_lock(&lock);
    first = !s->gate_read;
    s->gate_read = 1;
    pthread_mutex_unlock(&lock);
    if (!first) return;
    d2r_winsock_gate_fn fn; void *user;
    gate_snapshot(&fn, &user);
    if (!fn) return;
    d2r_winsock_gate_event ev;
    gate_event_init(&ev, D2R_WINSOCK_GATE_FIRST_READ, s->token);
    ev.n = n;
    ev.bytes = p;
    gate_endpoint(&ev, s->fd, NULL);
    fn(&ev, user);
}
static void gate_fault_mark(socket_slot *s, int error) {
    if (s->type != SOCK_STREAM || !gate_lost_error(error)) return;
    pthread_mutex_lock(&lock);
    s->gate_fault = 1;
    pthread_mutex_unlock(&lock);
}
/* close-time + envelope: the ONLY wire write the hook owns. The callback's
 * nonzero return requests the pinned TEXT {"t":"close","code":N} carrier
 * frame; anything it persisted stays token-free (its own contract). */
static void gate_close_emit(socket_slot *s) {
    if (s->type != SOCK_STREAM) return;
    int fault;
    pthread_mutex_lock(&lock);
    fault = s->gate_fault;
    pthread_mutex_unlock(&lock);
    d2r_winsock_gate_fn fn; void *user;
    gate_snapshot(&fn, &user);
    if (!fn) return;
    d2r_winsock_gate_event ev;
    gate_event_init(&ev, D2R_WINSOCK_GATE_CLOSE, s->token);
    ev.code = fault ? D2R_WINSOCK_CLOSE_LOST : D2R_WINSOCK_CLOSE_SAVED;
    gate_endpoint(&ev, s->fd, NULL);
    if (!fn(&ev, user)) return;
    char payload[48];
    int n = snprintf(payload, sizeof payload, "{\"t\":\"close\",\"code\":%u}",
                     ev.code & 0xffffu);
    if (n <= 0 || n >= (int)sizeof payload) return;
    unsigned char frame[5 + sizeof payload];
    frame[0] = 0x01;              /* TEXT control frame (messages.py §1.7.4) */
    frame[1] = (unsigned char)n; frame[2] = 0; frame[3] = 0; frame[4] = 0;
    memcpy(frame + 5, payload, (size_t)n);
    size_t len = 5 + (size_t)n;
    int saved = errno;
#ifdef MSG_NOSIGNAL
    ssize_t w = send(s->fd, frame, len, MSG_NOSIGNAL);
#else
    ssize_t w = send(s->fd, frame, len, 0);
#endif
    int send_error = errno;
    /* Best-effort on the wire (the peer may be long gone); the guest-visible
     * WSAGetLastError state is never touched. Either way the record keeps
     * the adapter schema (field order len,flags,rc,local,peer,n,hex; "err"
     * on failure), so the host half stays diffable against the replay
     * records (SLICE6's end-to-end sentence). */
    errno = saved;
    jbuf b;
    if (log_begin(&b, "send", s->token)) {
        jb_printf(&b, ",\"len\":%u,\"flags\":0", (unsigned)len);
        jb_fd_endpoints(&b, s->fd);
        if (w >= 0) {
            jb_printf(&b, ",\"rc\":%u,\"n\":%u,\"hex\":\"", (unsigned)w, (unsigned)w);
            jb_hex(&b, frame, len);
            jb_printf(&b, "\"");
        } else {
            jb_printf(&b, ",\"rc\":-1,\"err\":%u,\"n\":0,\"hex\":\"\"",
                      d2r_winsock_error_from_errno(send_error));
        }
        log_end(&b);
    }
    errno = saved;
}
/* Count, warn and log every containment refusal; the caller then fails. */
static void block_event(const char *call, uint32_t token, const struct sockaddr_in *dest,
                        const char *name) {
    atomic_fetch_add(&blocked, 1);
    char allow[ALLOW_TEXT], where[300];
    d2r_winsock_allowlist_text(allow, sizeof allow);
    if (dest) {
        const unsigned char *ip = (const unsigned char *)&dest->sin_addr;
        snprintf(where, sizeof where, "%u.%u.%u.%u:%u", ip[0], ip[1], ip[2], ip[3],
                 (unsigned)ntohs(dest->sin_port));
    } else {
        size_t k = 0;
        for (const char *s = name ? name : ""; *s && k < sizeof where - 1; ++s)
            where[k++] = (*s > 0x20 && *s < 0x7f) ? *s : '?';
        where[k] = 0;
    }
    fprintf(stderr, "d2r-winsock: BLOCK %s %s (allow %s)\n", call, where, allow);
    jbuf b;
    if (!log_begin(&b, "block", token)) return;
    jb_printf(&b, ",\"call\":\"%s\"", call);
    if (dest) jb_endpoint(&b, "dest", dest);
    else jb_str(&b, "name", name ? name : "");
    jb_printf(&b, ",\"allow\":\"%s\"", allow);
    log_end(&b);
}
static int dest_allowed(const char *call, uint32_t token, const struct sockaddr_in *a) {
    if (d2r_winsock_address_allowed((const unsigned char *)&a->sin_addr)) return 1;
    block_event(call, token, a, NULL);
    return 0;
}
/* The caller must keep mappings/protections stable through the host call
 * and guarded copy. Permission preflight does not pin the guest arena. */
static int span_access(d2r_memory *m, uint32_t p, uint32_t n, int prot) {
    return p && d2r_mem_can_access(m, p, n, prot);
}
static int span(d2r_memory *m, uint32_t p, uint32_t n) {
    return span_access(m, p, n, D2R_PROT_READ);
}
static int output_span(d2r_memory *m, uint32_t p, uint32_t n) {
    return span_access(m, p, n, D2R_PROT_WRITE);
}
static int inout_span(d2r_memory *m, uint32_t p, uint32_t n) {
    return span_access(m, p, n, D2R_PROT_READ | D2R_PROT_WRITE);
}
static void put_bytes(d2r_memory *m, uint32_t p, const void *src, uint32_t n) {
    const unsigned char *s = src;
    for (uint32_t i = 0; i < n; ++i) d2r_store8(m, p + i, s[i], 0);
}
static int read_string(d2r_memory *m, uint32_t p, char *out, uint32_t n) {
    for (uint32_t i = 0; i < n; ++i) {
        if ((uint64_t)p + i > UINT32_MAX || !span(m, p + i, 1)) return 0;
        out[i] = (char)d2r_load8(m, p + i, 0);
        if (!out[i]) return 1;
    }
    return 0;
}
static int initialized(uint64_t *e) {
    pthread_mutex_lock(&lock);
    int ok = depth != 0;
    if (e) *e = epoch;
    pthread_mutex_unlock(&lock);
    if (!ok) fail(D2R_WSANOTINITIALISED);
    return ok;
}
static socket_slot *acquire(uint32_t token) {
    socket_slot *s = NULL;
    uint32_t error = D2R_WSAENOTSOCK;
    pthread_mutex_lock(&lock);
    if (!depth) error = D2R_WSANOTINITIALISED;
    else for (uint32_t i = 0; i < SLOT_COUNT; ++i)
        if (slots[i].live && slots[i].token == token) {
            s = &slots[i]; ++s->refs; break;
        }
    pthread_mutex_unlock(&lock);
    if (!s) fail(error);
    return s;
}
static void release(socket_slot *s) {
    pthread_mutex_lock(&lock);
    if (--s->refs == 0 && !s->live) { close(s->fd); s->fd = -1; }
    pthread_mutex_unlock(&lock);
}
static int prepare_fd(int fd, int nonblock) {
    int f = fcntl(fd, F_GETFL, 0);
    if (f < 0 || fcntl(fd, F_SETFL, nonblock ? f | O_NONBLOCK : f & ~O_NONBLOCK) < 0 ||
        fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) return -1;
#ifdef SO_NOSIGPIPE
    int one = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one) < 0) return -1;
#endif
    return 0;
}
static uint32_t adopt(int fd, int type, int nonblock, uint64_t e) {
    if (prepare_fd(fd, nonblock) < 0) {
        int error = errno; close(fd); return fail(d2r_winsock_error_from_errno(error));
    }
    uint32_t result = BAD, error = D2R_WSAEMFILE;
    pthread_mutex_lock(&lock);
    if (!depth || epoch != e) error = D2R_WSANOTINITIALISED;
    else if (next_token <= 0x53ffffffu) for (uint32_t i = 0; i < SLOT_COUNT; ++i) {
        socket_slot *s = &slots[i];
        if (!s->live && !s->refs) {
            memset(s, 0, sizeof *s);
            s->epoch = e; s->fd = fd; s->type = type; s->nonblock = nonblock; s->live = 1;
            result = s->token = next_token++;
            break;
        }
    }
    pthread_mutex_unlock(&lock);
    if (result == BAD) { close(fd); return fail(error); }
    return result;
}
/* Resolver is called while the IOCP engine holds its own submission lock.
 * The socket mutex must therefore never be held while calling that engine. */
static int native_fd(uint32_t token) {
    int fd = -1;
    pthread_mutex_lock(&lock);
    if (depth) for (uint32_t i = 0; i < SLOT_COUNT; ++i)
        if (slots[i].live && slots[i].token == token) { fd = slots[i].fd; break; }
    pthread_mutex_unlock(&lock);
    return fd;
}
static uint32_t invalidate_all_locked(socket_slot **pending) {
    uint32_t n = 0; ++epoch;
    for (uint32_t i = 0; i < SLOT_COUNT; ++i) if (slots[i].live) {
        slots[i].live = 0; ++slots[i].refs; pending[n++] = &slots[i];
    }
    return n;
}
static void cancel_close(socket_slot *s) {
    d2r_overlapped_cancel_handle(s->token);
    (void)shutdown(s->fd, SHUT_RDWR);
    release(s);
}
static void cancel_all(socket_slot **pending, uint32_t n) {
    /* Cancel the whole group before any shutdown: otherwise closing one peer
     * can complete another peer's pending read as EOF during WSACleanup. */
    for (uint32_t i = 0; i < n; ++i) d2r_overlapped_cancel_handle(pending[i]->token);
    for (uint32_t i = 0; i < n; ++i) {
        (void)shutdown(pending[i]->fd, SHUT_RDWR);
        release(pending[i]);
    }
}
void d2r_winsock_reset(void) {
    socket_slot *pending[SLOT_COUNT];
    pthread_mutex_lock(&lock);
    uint32_t old_depth = depth;
    depth = 0; uint32_t n = invalidate_all_locked(pending);
    pthread_mutex_unlock(&lock);
    cancel_all(pending, n);
    jbuf b;
    if (log_begin(&b, "reset", 0)) {
        jb_printf(&b, ",\"depth_before\":%u,\"closed\":%u,\"blocked\":%u,"
                  "\"wouldblock\":{\"recv\":%u,\"send\":%u,\"accept\":%u}", old_depth, n,
                  atomic_load(&blocked), atomic_load(&would_block[0]),
                  atomic_load(&would_block[1]), atomic_load(&would_block[2]));
        log_end(&b);
    }
    d2r_overlapped_set_socket_resolver(NULL);
    atomic_fetch_add(&generation, 1);
    d2r_socket_stub_reset();
}
d2r_winsock_stats d2r_winsock_get_stats(void) {
    d2r_winsock_stats r;
    memset(&r, 0, sizeof r);
    pthread_mutex_lock(&lock);
    r.startup_depth = depth;
    for (uint32_t i = 0; i < SLOT_COUNT; ++i) r.live_sockets += slots[i].live != 0;
    pthread_mutex_unlock(&lock);
    r.blocked = atomic_load(&blocked);
    r.log_events = atomic_load(&log_events);
    r.log_errors = atomic_load(&log_errors);
    return r;
}
static uint32_t ws_startup(d2r_cpu *c, const uint32_t *a) {
    unsigned major = a[0] & 255u, minor = (a[0] >> 8) & 255u;
    if (!major) return D2R_WSAVERNOTSUPPORTED;
    if (!output_span(c->mem, a[1], D2R_WSADATA_SIZE)) return D2R_WSAEFAULT;
    uint16_t ver = major == 1 ? (uint16_t)(minor ? 0x0101 : 1) :
                   (uint16_t)(major > 2 || minor > 2 ? 0x0202 : (minor << 8) | 2);
    unsigned char data[D2R_WSADATA_SIZE] = {0};
    data[0] = (unsigned char)ver; data[1] = (unsigned char)(ver >> 8);
    data[2] = 2; data[3] = 2;
    memcpy(data + 4, "d2r native BSD Winsock", sizeof "d2r native BSD Winsock");
    memcpy(data + 261, "Running", sizeof "Running");
    data[390] = 0; data[391] = 4; /* 1024 socket slots */
    data[392] = 0xe3; data[393] = 0xff; /* maximum IPv4 UDP payload: 65507 */
    pthread_mutex_lock(&lock);
    if (depth == UINT32_MAX) { pthread_mutex_unlock(&lock); return D2R_WSAENOBUFS; }
    uint32_t now = ++depth;
    pthread_mutex_unlock(&lock);
    put_bytes(c->mem, a[1], data, sizeof data);
    jbuf b;
    if (log_begin(&b, "WSAStartup", 0)) {
        jb_printf(&b, ",\"want\":\"0x%04x\",\"ver\":\"0x%04x\",\"rc\":0,\"depth\":%u",
                  a[0] & 0xffffu, ver, now);
        log_end(&b);
    }
    return 0;
}
static uint32_t ws_cleanup(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    pthread_mutex_lock(&lock);
    if (!depth) { pthread_mutex_unlock(&lock); return fail(D2R_WSANOTINITIALISED); }
    socket_slot *pending[SLOT_COUNT];
    uint32_t now = --depth, n = now == 0 ? invalidate_all_locked(pending) : 0;
    pthread_mutex_unlock(&lock);
    cancel_all(pending, n);
    jbuf b;
    if (log_begin(&b, "WSACleanup", 0)) {
        jb_printf(&b, ",\"rc\":0,\"depth\":%u,\"closed\":%u", now, n);
        log_end(&b);
    }
    return 0;
}
static uint32_t ws_socket(d2r_cpu *c, const uint32_t *a) {
    (void)c; uint64_t e;
    if (!initialized(&e)) return BAD;
    if (a[0] != 2) return fail(D2R_WSAEAFNOSUPPORT);
    int type = a[1] == 1 ? SOCK_STREAM : a[1] == 2 ? SOCK_DGRAM : 0;
    if (!type) return fail(D2R_WSAESOCKTNOSUPPORT);
    if (a[2] && a[2] != 6 && a[2] != 17) return fail(D2R_WSAEPROTONOSUPPORT);
    if ((a[2] == 6 && type != SOCK_STREAM) || (a[2] == 17 && type != SOCK_DGRAM))
        return fail(D2R_WSAEPROTOTYPE);
    int fd = socket(AF_INET, type, (int)a[2]);
    uint32_t r = fd < 0 ? fail(d2r_winsock_error_from_errno(errno)) : adopt(fd, type, 0, e);
    jbuf b;
    if (log_begin(&b, "socket", 0)) {
        jb_printf(&b, ",\"type\":\"%s\",\"proto\":%u", type == SOCK_STREAM ? "stream" : "dgram", a[2]);
        if (r != BAD) jb_printf(&b, ",\"new\":\"%08x\"", r);
        jb_result(&b, r);
        log_end(&b);
    }
    return r;
}
static uint32_t ws_close(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    socket_slot *s = acquire(a[0]);
    if (!s) return BAD;
    pthread_mutex_lock(&lock);
    int live = s->live;
    if (live) s->live = 0;
    pthread_mutex_unlock(&lock);
    if (live) {
        /* The close-time gate event (envelope when the gate asks for it)
         * fires while the slot is still pinned and the fd still open --
         * AFTER the C-side gate hook it must ride the real socket before
         * the teardown shuts it down (docs/realm/WINSOCK_GATE_HOOK.md). */
        gate_close_emit(s);
        cancel_close(s);
    } else release(s);
    uint32_t r = live ? 0 : fail(D2R_WSAENOTSOCK);
    jbuf b;
    if (log_begin(&b, "closesocket", a[0])) { jb_result(&b, r); log_end(&b); }
    return r;
}
static int address_in(d2r_memory *m, uint32_t p, uint32_t n, struct sockaddr_in *out) {
    if (n < 16 || n > INT_MAX || !span(m, p, 16)) { fail(D2R_WSAEFAULT); return 0; }
    if (d2r_load16(m, p, 0) != 2) { fail(D2R_WSAEAFNOSUPPORT); return 0; }
    memset(out, 0, sizeof *out);
    out->sin_family = AF_INET;
#ifdef __APPLE__
    out->sin_len = sizeof *out;
#endif
    /* Port and address are byte arrays on the wire, independent of host endian. */
    const void *p_port = d2r_mem_host_ptr(m, p + 2, 2);
    const void *p_addr = d2r_mem_host_ptr(m, p + 4, 4);
    if (!p_port || !p_addr) { fail(D2R_WSAEFAULT); return 0; }
    memcpy(&out->sin_port, p_port, 2);
    memcpy(&out->sin_addr, p_addr, 4);
    return 1;
}
static int address_output_ok(d2r_memory *m, uint32_t p, uint32_t len, int optional) {
    if (optional && !p) return 1;
    if (!inout_span(m, len, 4) || (int32_t)d2r_load32(m, len, 0) < 16 || !output_span(m, p, 16)) {
        fail(D2R_WSAEFAULT); return 0;
    }
    return 1;
}
static void address_out(d2r_memory *m, uint32_t p, uint32_t len, const struct sockaddr_in *in) {
    if (!p) return;
    unsigned char b[16] = {2, 0};
    memcpy(b + 2, &in->sin_port, 2); memcpy(b + 4, &in->sin_addr, 4);
    put_bytes(m, p, b, 16); d2r_store32(m, len, 16, 0);
}
static uint32_t address_call(d2r_cpu *c, const uint32_t *a, int connecting) {
    socket_slot *s = acquire(a[0]);
    if (!s) return BAD;
    struct sockaddr_in addr;
    if (!address_in(c->mem, a[1], a[2], &addr)) { release(s); return BAD; }
    if (connecting && !dest_allowed("connect", a[0], &addr)) {
        release(s); return fail(D2R_WSAENETUNREACH);
    }
    int rc, error;
    if (connecting) {
        /* State changes and nonblocking connect are serialized with select.
         * Blocking connect does not need its completion tracked. */
        pthread_mutex_lock(&lock);
        int fd = s->fd;
        int nb = s->nonblock;
        int orig_fl = -1;
        if (!nb) {
            orig_fl = fcntl(fd, F_GETFL, 0);
            if (orig_fl >= 0 && !(orig_fl & O_NONBLOCK))
                (void)fcntl(fd, F_SETFL, orig_fl | O_NONBLOCK);
        }
        pthread_mutex_unlock(&lock);
        do {
            rc = connect(fd, (struct sockaddr *)&addr, sizeof addr);
            error = errno;
        } while (!nb && rc < 0 && error == EINTR);
        if (!nb && rc < 0 && error == EINPROGRESS) {
            for (;;) {
                if (d2r_runtime_worker_checkpoint()) {
                    rc = -1; error = ECANCELED; break;
                }
                struct pollfd pfd = {fd, POLLOUT, 0};
                int pr = poll(&pfd, 1, 20);
                if (pr < 0) {
                    if (errno == EINTR) continue;
                    rc = -1; error = errno; break;
                }
                pthread_mutex_lock(&lock);
                int still_live = s->live && depth;
                pthread_mutex_unlock(&lock);
                if (!still_live) { rc = -1; error = ECANCELED; break; }
                if (pr > 0) {
                    int soerr = 0; socklen_t elen = sizeof soerr;
                    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &elen) < 0) soerr = errno;
                    if (soerr) { rc = -1; error = soerr; }
                    else { rc = 0; error = 0; }
                    break;
                }
            }
        }
        if (!nb && orig_fl >= 0 && !(orig_fl & O_NONBLOCK)) {
            pthread_mutex_lock(&lock);
            if (s->live && !s->nonblock) {
                int cur_fl = fcntl(s->fd, F_GETFL, 0);
                if (cur_fl >= 0) (void)fcntl(s->fd, F_SETFL, cur_fl & ~O_NONBLOCK);
            }
            pthread_mutex_unlock(&lock);
        }
        if (nb) {
            pthread_mutex_lock(&lock);
            s->connecting = rc < 0 && (error == EINPROGRESS || error == EALREADY);
            s->connect_error = 0;
            pthread_mutex_unlock(&lock);
        }
    } else { rc = bind(s->fd, (struct sockaddr *)&addr, sizeof addr); error = errno; }
    uint32_t r = connecting && rc < 0 && error == EINPROGRESS ? fail(D2R_WSAEWOULDBLOCK)
                                                              : host_result(rc, error);
    jbuf b;
    if (log_begin(&b, connecting ? "connect" : "bind", a[0])) {
        jb_endpoint(&b, "addr", &addr);
        jb_result(&b, r);
        if (r != BAD) jb_fd_endpoints(&b, s->fd);
        log_end(&b);
    }
    release(s);
    if (connecting && error == ECANCELED && d2r_runtime_is_stopping())
        d2r_runtime_worker_exit_if_stopping();
    return r;
}
static uint32_t ws_bind(d2r_cpu *c, const uint32_t *a) { return address_call(c, a, 0); }
static uint32_t ws_connect(d2r_cpu *c, const uint32_t *a) { return address_call(c, a, 1); }
static uint32_t ws_listen(d2r_cpu *c, const uint32_t *a) {
    (void)c; socket_slot *s = acquire(a[0]); if (!s) return BAD;
    int rc = listen(s->fd, (int32_t)a[1]), error = errno;
    uint32_t r = host_result(rc, error);
    jbuf b;
    if (log_begin(&b, "listen", a[0])) {
        jb_printf(&b, ",\"backlog\":%d", (int32_t)a[1]);
        jb_result(&b, r);
        jb_fd_endpoints(&b, s->fd);
        log_end(&b);
    }
    release(s); return r;
}
static uint32_t ws_accept(d2r_cpu *c, const uint32_t *a) {
    socket_slot *s = acquire(a[0]); if (!s) return BAD;
    if (!address_output_ok(c->mem, a[1], a[2], 1)) { release(s); return BAD; }
    pthread_mutex_lock(&lock);
    int nonblock = s->nonblock; uint64_t e = s->epoch;
    pthread_mutex_unlock(&lock);
    struct sockaddr_in addr; socklen_t len = sizeof addr;
    int fd, error;
    do {
        fd = accept(s->fd, (struct sockaddr *)&addr, &len);
        error = errno;
    } while (fd < 0 && error == EINTR);
    release(s);
    if (fd < 0) {
        uint32_t r = fail(d2r_winsock_error_from_errno(error));
        jbuf b;
        if (r == BAD && d2r_GetLastError() == D2R_WSAEWOULDBLOCK) atomic_fetch_add(&would_block[2], 1);
        else if (log_begin(&b, "accept", a[0])) { jb_result(&b, r); log_end(&b); }
        return r;
    }
    if (!d2r_winsock_address_allowed((const unsigned char *)&addr.sin_addr)) {
        close(fd); block_event("accept", a[0], &addr, NULL);
        return fail(D2R_WSAECONNABORTED);
    }
    jbuf b;
    int logging = log_begin(&b, "accept", a[0]);
    if (logging) jb_fd_endpoints(&b, fd);
    uint32_t token = adopt(fd, SOCK_STREAM, nonblock, e);
    if (token != BAD) address_out(c->mem, a[1], a[2], &addr);
    if (logging) {
        if (token != BAD) jb_printf(&b, ",\"new\":\"%08x\"", token);
        jb_result(&b, token);
        log_end(&b);
    }
    if (token != BAD) /* adopt-time gate event: a server-side connection */
        gate_adopt_emit(token, a[0], token, fd, &addr);
    return token;
}
static uint32_t name_call(d2r_cpu *c, const uint32_t *a, int peer) {
    socket_slot *s = acquire(a[0]); if (!s) return BAD;
    if (!address_output_ok(c->mem, a[1], a[2], 0)) { release(s); return BAD; }
    struct sockaddr_in addr; socklen_t len = sizeof addr;
    int rc = peer ? getpeername(s->fd, (struct sockaddr *)&addr, &len) :
                    getsockname(s->fd, (struct sockaddr *)&addr, &len);
    int error = errno;
    release(s);
    if (!rc) address_out(c->mem, a[1], a[2], &addr);
    uint32_t r = host_result(rc, error);
    jbuf b;
    if (log_begin(&b, peer ? "getpeername" : "getsockname", a[0])) {
        if (!rc) jb_endpoint(&b, "addr", &addr);
        jb_result(&b, r);
        log_end(&b);
    }
    return r;
}
static uint32_t ws_getpeername(d2r_cpu *c, const uint32_t *a) { return name_call(c, a, 1); }
static uint32_t ws_getsockname(d2r_cpu *c, const uint32_t *a) { return name_call(c, a, 0); }
static uint32_t ws_shutdown(d2r_cpu *c, const uint32_t *a) {
    (void)c; socket_slot *s = acquire(a[0]); if (!s) return BAD;
    if (a[1] > 2) { release(s); return fail(D2R_WSAEINVAL); }
    int how = a[1] == 0 ? SHUT_RD : a[1] == 1 ? SHUT_WR : SHUT_RDWR;
    int rc = shutdown(s->fd, how), error = errno;
    if (!rc) { pthread_mutex_lock(&lock); s->shut |= a[1] == 2 ? 3u : 1u << a[1]; pthread_mutex_unlock(&lock); }
    uint32_t r = host_result(rc, error);
    jbuf b;
    if (log_begin(&b, "shutdown", a[0])) { jb_printf(&b, ",\"how\":%u", a[1]); jb_result(&b, r); log_end(&b); }
    release(s); return r;
}
static uint32_t ws_ioctl(d2r_cpu *c, const uint32_t *a) {
    socket_slot *s = acquire(a[0]); if (!s) return BAD;
    if (!span_access(c->mem, a[2], 4,
                     a[1] == D2R_WSA_FIONREAD ? D2R_PROT_WRITE : D2R_PROT_READ)) { release(s); return fail(D2R_WSAEFAULT); }
    int rc, error;
    if (a[1] == D2R_WSA_FIONBIO) {
        int nb = d2r_load32(c->mem, a[2], 0) != 0;
        pthread_mutex_lock(&lock);
        int f = fcntl(s->fd, F_GETFL, 0);
        rc = f < 0 ? -1 : fcntl(s->fd, F_SETFL, nb ? f | O_NONBLOCK : f & ~O_NONBLOCK);
        error = errno;
        if (!rc) s->nonblock = nb;
        pthread_mutex_unlock(&lock);
    } else if (a[1] == D2R_WSA_FIONREAD) {
        int value = 0; rc = ioctl(s->fd, FIONREAD, &value); error = errno;
        if (!rc) d2r_store32(c->mem, a[2], (uint32_t)value, 0);
    } else { release(s); return fail(D2R_WSAEINVAL); }
    uint32_t r = host_result(rc, error);
    jbuf b;
    if (a[1] == D2R_WSA_FIONBIO && log_begin(&b, "ioctlsocket", a[0])) {
        jb_printf(&b, ",\"cmd\":\"FIONBIO\",\"value\":%u", d2r_load32(c->mem, a[2], 0));
        jb_result(&b, r);
        log_end(&b);
    }
    release(s); return r;
}
/* Translate option namespaces and payloads: Windows SOL_SOCKET=0xffff,
 * DWORD millisecond timeouts and two 16-bit linger members differ on BSD. */
static int option(uint32_t level, uint32_t name, int *hl, int *hn, int *kind) {
    *kind = 0;
    if (level == 6 && name == 1) { *hl = IPPROTO_TCP; *hn = TCP_NODELAY; return 1; }
    if (level != 0xffffu) return 0;
    *hl = SOL_SOCKET;
    switch (name) {
    case 1: *hn = SO_DEBUG; break;
    case 2: *hn = SO_ACCEPTCONN; break;
    case 4: *hn = SO_REUSEADDR; break;
    case 8: *hn = SO_KEEPALIVE; break;
    case 16: *hn = SO_DONTROUTE; break;
    case 32: *hn = SO_BROADCAST; break;
    case 128: *hn = SO_LINGER; *kind = 1; break;
    case 0xffffff7fu: *hn = SO_LINGER; *kind = 3; break;
    case 256: *hn = SO_OOBINLINE; break;
    case 0x1001: *hn = SO_SNDBUF; break;
    case 0x1002: *hn = SO_RCVBUF; break;
    case 0x1003: *hn = SO_SNDLOWAT; break;
    case 0x1004: *hn = SO_RCVLOWAT; break;
    case 0x1005: *hn = SO_SNDTIMEO; *kind = 2; break;
    case 0x1006: *hn = SO_RCVTIMEO; *kind = 2; break;
    case 0x1007: *hn = SO_ERROR; break;
    case 0x1008: *hn = SO_TYPE; break;
    default: return 0;
    }
    return 1;
}
static uint32_t option_call(d2r_cpu *c, const uint32_t *a, int get) {
    socket_slot *s = acquire(a[0]); if (!s) return BAD;
    int hl, hn, kind;
    if (!option(a[1], a[2], &hl, &hn, &kind)) { release(s); return fail(D2R_WSAENOPROTOOPT); }
    uint32_t size = a[4];
    if (get) {
        if (!inout_span(c->mem, a[4], 4)) { release(s); return fail(D2R_WSAEFAULT); }
        size = d2r_load32(c->mem, a[4], 0);
    }
    int short_bool = !get && kind == 0 && (int32_t)size >= 1 && (int32_t)size < 4;
    uint32_t check_sz = short_bool ? size : 4u;
    if ((int32_t)size < (short_bool ? 1 : 4) ||
        !span_access(c->mem, a[3], check_sz,
                     get ? D2R_PROT_WRITE : D2R_PROT_READ)) {
        release(s); return fail(D2R_WSAEFAULT);
    }
    union { int value; struct linger linger; struct timeval time; } v;
    memset(&v, 0, sizeof v);
    socklen_t len = kind == 1 || kind == 3 ? sizeof v.linger : kind == 2 ? sizeof v.time : sizeof v.value;
    uint32_t value = 0;
    if (!get) {
        value = short_bool ? (d2r_load8(c->mem, a[3], 0) != 0) : d2r_load32(c->mem, a[3], 0);
        if (kind == 1) {
            v.linger.l_onoff = d2r_load16(c->mem, a[3], 0) != 0;
            v.linger.l_linger = d2r_load16(c->mem, a[3] + 2, 0);
        } else if (kind == 2) {
            uint64_t sec = value / 1000u;
#ifdef __APPLE__
            if (sec > 32767u) {
                v.time.tv_sec = 32767;
                v.time.tv_usec = 0;
            } else {
                v.time.tv_sec = (time_t)sec;
                v.time.tv_usec = (suseconds_t)((value % 1000u) * 1000u);
            }
#else
            v.time.tv_sec = (time_t)sec;
            v.time.tv_usec = (suseconds_t)((value % 1000u) * 1000u);
#endif
        } else if (kind == 3) {
            if (getsockopt(s->fd, hl, hn, &v.linger, &len) < 0) {
                int e = errno; release(s); return fail(d2r_winsock_error_from_errno(e));
            }
            v.linger.l_onoff = !value;
        } else v.value = (int32_t)value;
    }
    int rc, error;
    /* select preserves a consumed SO_ERROR here until the guest reads it. */
    if (get && hl == SOL_SOCKET && hn == SO_ERROR) {
        pthread_mutex_lock(&lock);
        if (s->connect_error) { v.value = s->connect_error; s->connect_error = 0; rc = 0; }
        else rc = getsockopt(s->fd, hl, hn, &v, &len);
        error = errno;
        pthread_mutex_unlock(&lock);
    } else {
        rc = get ? getsockopt(s->fd, hl, hn, &v, &len) : setsockopt(s->fd, hl, hn, &v, len);
        error = errno;
    }
    if (!rc && get) {
        if (kind == 1) {
            d2r_store16(c->mem, a[3], (uint16_t)v.linger.l_onoff, 0);
            d2r_store16(c->mem, a[3] + 2, (uint16_t)v.linger.l_linger, 0);
        } else {
            if (kind == 2) {
                if (v.time.tv_sec < 0 || v.time.tv_usec < 0 || v.time.tv_usec >= 1000000 ||
                    (uint64_t)v.time.tv_sec > UINT32_MAX / 1000u) {
                    release(s); return fail(D2R_WSAEINVAL);
                }
                uint64_t millis = (uint64_t)v.time.tv_sec * 1000u +
                                  ((uint64_t)v.time.tv_usec + 999u) / 1000u;
                if (millis > UINT32_MAX) { release(s); return fail(D2R_WSAEINVAL); }
                value = (uint32_t)millis;
            }
            else if (kind == 3) value = !v.linger.l_onoff;
            else if (hl == SOL_SOCKET && hn == SO_ERROR) value = d2r_winsock_error_from_errno(v.value);
            else if (hl == SOL_SOCKET && hn == SO_TYPE) value = v.value == SOCK_STREAM ? 1u : 2u;
            else value = (uint32_t)v.value;
            d2r_store32(c->mem, a[3], value, 0);
        }
        d2r_store32(c->mem, a[4], 4, 0);
    }
    uint32_t r = host_result(rc, error);
    jbuf b;
    if (!get && log_begin(&b, "setsockopt", a[0])) {
        jb_printf(&b, ",\"level\":\"0x%x\",\"name\":\"0x%x\",\"value\":%u", a[1], a[2], value);
        jb_result(&b, r);
        log_end(&b);
    }
    release(s); return r;
}
static uint32_t ws_setsockopt(d2r_cpu *c, const uint32_t *a) { return option_call(c, a, 0); }
static uint32_t ws_getsockopt(d2r_cpu *c, const uint32_t *a) { return option_call(c, a, 1); }
static uint32_t transfer(d2r_cpu *c, const uint32_t *a, int sending, int addressed) {
    socket_slot *s = acquire(a[0]); if (!s) return BAD;
    if ((int32_t)a[2] < 0) { release(s); return fail(D2R_WSAEINVAL); }
    if (a[2] && !span_access(c->mem, a[1], a[2],
                                sending ? D2R_PROT_READ : D2R_PROT_WRITE)) { release(s); return fail(D2R_WSAEFAULT); }
    uint32_t valid_flags = sending ? 5u : 11u;
    if (a[3] & ~valid_flags) { release(s); return fail(D2R_WSAEOPNOTSUPP); }
    int flags = 0;
    if (a[3] & 1) flags |= MSG_OOB;
    if (a[3] & 2) flags |= MSG_PEEK;
    if (a[3] & 4) flags |= MSG_DONTROUTE;
    if (a[3] & 8) flags |= MSG_WAITALL;
#ifdef MSG_NOSIGNAL
    if (sending) flags |= MSG_NOSIGNAL;
#endif
    pthread_mutex_lock(&lock);
    unsigned shut = s->shut; int nb = s->nonblock;
    pthread_mutex_unlock(&lock);
    if (shut & (sending ? 2u : 1u)) { release(s); return fail(D2R_WSAESHUTDOWN); }
    struct sockaddr_in addr;
    int has_addr = addressed && a[4];
    if (sending && has_addr && !address_in(c->mem, a[4], a[5], &addr)) { release(s); return BAD; }
    if (sending && has_addr && !dest_allowed("sendto", a[0], &addr)) {
        release(s); return fail(D2R_WSAENETUNREACH);
    }
    if (!sending && addressed && !address_output_ok(c->mem, a[4], a[5], 1)) { release(s); return BAD; }
    /* Host buffers keep kernel writes out of the guest arena's guarded pages.
     * Validate the complete guest range before consuming any network data. */
    void *buf = a[2] ? malloc(a[2]) : NULL;
    if (a[2] && !buf) { release(s); return fail(D2R_WSAENOBUFS); }
    unsigned char zero = 0;
    void *data = a[2] ? buf : &zero;
    if (sending && a[2]) {
        const void *p = d2r_mem_host_ptr(c->mem, a[1], a[2]);
        if (!p) { free(buf); release(s); return fail(D2R_WSAEFAULT); }
        memcpy(data, p, a[2]);
    }
    ssize_t rc; int truncated = 0, error = 0;
    do {
        if (sending) {
            rc = sendto(s->fd, data, a[2], flags,
                        has_addr ? (struct sockaddr *)&addr : NULL,
                        has_addr ? sizeof addr : 0);
        } else {
            struct iovec iov = {data, a[2]}; struct msghdr msg;
            memset(&msg, 0, sizeof msg);
            msg.msg_iov = &iov; msg.msg_iovlen = 1;
            if (has_addr) { msg.msg_name = &addr; msg.msg_namelen = sizeof addr; }
            rc = recvmsg(s->fd, &msg, flags);
            truncated = (msg.msg_flags & MSG_TRUNC) != 0;
        }
        error = errno;
    } while (rc < 0 && error == EINTR);
    uint32_t copied = rc < 0 ? 0 : (uint64_t)rc > a[2] ? a[2] : (uint32_t)rc;
    if (rc >= 0 && !sending) {
        put_bytes(c->mem, a[1], data, copied);
        if (has_addr) address_out(c->mem, a[4], a[5], &addr);
    }
    uint32_t r;
    if (rc >= 0 && truncated) r = fail(D2R_WSAEMSGSIZE);
    /* BSD uses EAGAIN for a blocking receive/send timeout too; Winsock
     * distinguishes it from an operation on a nonblocking socket. */
    else if (rc < 0 && (error == EAGAIN || error == EWOULDBLOCK) && !nb)
        r = fail(D2R_WSAETIMEDOUT);
    else r = host_result((int)rc, error);
    if (!sending) {
        if (rc < 0) gate_fault_mark(s, error);   /* the link-died fact */
        else if (copied) gate_read_emit(s, data, copied); /* first-read-time */
    }
    jbuf b;
    if (r == BAD && d2r_GetLastError() == D2R_WSAEWOULDBLOCK)
        atomic_fetch_add(&would_block[sending ? 1 : 0], 1);
    else if (log_begin(&b, sending ? (addressed ? "sendto" : "send")
                                   : (addressed ? "recvfrom" : "recv"), a[0])) {
        jb_printf(&b, ",\"len\":%u,\"flags\":%u", a[2], a[3]);
        if (a[3] & 2) jb_printf(&b, ",\"peek\":1");
        jb_result(&b, r);
        jb_fd_endpoints(&b, s->fd);
        if (has_addr) jb_endpoint(&b, sending ? "dest" : "from", &addr);
        jb_printf(&b, ",\"n\":%u,\"hex\":\"", copied);
        jb_hex(&b, data, copied);
        jb_printf(&b, "\"");
        log_end(&b);
    }
    free(buf); release(s);
    return r;
}
static uint32_t ws_send(d2r_cpu *c, const uint32_t *a) { return transfer(c, a, 1, 0); }
static uint32_t ws_recv(d2r_cpu *c, const uint32_t *a) { return transfer(c, a, 0, 0); }
static uint32_t ws_sendto(d2r_cpu *c, const uint32_t *a) { return transfer(c, a, 1, 1); }
static uint32_t ws_recvfrom(d2r_cpu *c, const uint32_t *a) { return transfer(c, a, 0, 1); }

/* poll avoids imposing host FD_SETSIZE on guest handles. Windows exceptfds
 * includes failed nonblocking connects (POSIX select exceptfds does not). */
#define POLL_CAP (3u * D2R_WSA_FD_CAPACITY)
static int64_t now_ms(void) {
    struct timespec t; (void)clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static uint32_t ws_select(d2r_cpu *c, const uint32_t *a) {
    if (!initialized(NULL)) return BAD;
    int64_t duration = -1;
    if (a[4]) {
        if (!span(c->mem, a[4], 8)) return fail(D2R_WSAEFAULT);
        int32_t sec = (int32_t)d2r_load32(c->mem, a[4], 0);
        int32_t usec = (int32_t)d2r_load32(c->mem, a[4] + 4, 0);
        if (sec < 0 || usec < 0 || usec >= 1000000) return fail(D2R_WSAEINVAL);
        duration = (int64_t)sec * 1000 + (usec + 999) / 1000;
    }
    struct pollfd pf[POLL_CAP]; socket_slot *urefs[POLL_CAP];
    uint32_t utokens[POLL_CAP], tokens[POLL_CAP], umap[POLL_CAP];
    uint32_t counts[3] = {0}, starts[3] = {0};
    unsigned char umask[POLL_CAP], uready[POLL_CAP];
    uint32_t n = 0, un = 0, result = BAD;
    for (uint32_t set = 0; set < 3; ++set) {
        uint32_t p = a[set + 1]; starts[set] = n;
        if (!p) continue;
        if (!inout_span(c->mem, p, 4)) { fail(D2R_WSAEFAULT); goto finish; }
        uint32_t count = d2r_load32(c->mem, p, 0);
        if (count > D2R_WSA_FD_CAPACITY) { fail(D2R_WSAEINVAL); goto finish; }
        if (!inout_span(c->mem, p, 4 + count * 4)) { fail(D2R_WSAEFAULT); goto finish; }
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t token = d2r_load32(c->mem, p + 4 + i * 4, 0);
            int duplicate = 0;
            for (uint32_t j = starts[set]; j < n; ++j) if (tokens[j] == token) duplicate = 1;
            if (duplicate) continue;
            uint32_t u = un;
            for (uint32_t k = 0; k < un; ++k) if (utokens[k] == token) { u = k; break; }
            if (u == un) {
                socket_slot *s = acquire(token); if (!s) goto finish;
                urefs[u] = s; utokens[u] = token; umask[u] = 0;
                pf[u].fd = s->fd; pf[u].events = 0; pf[u].revents = 0;
                ++un;
            }
            umask[u] |= (unsigned char)(1u << set);
            tokens[n] = token; umap[n] = u; ++n; ++counts[set];
        }
    }
    if (!n) { fail(D2R_WSAEINVAL); goto finish; }
    /* One pollfd per host fd: Darwin maps POLLIN and POLLPRI to the same kevent,
     * so a duplicate {fd, POLLPRI} entry silently clobbers an earlier POLLIN. */
    pthread_mutex_lock(&lock);
    for (uint32_t u = 0; u < un; ++u) {
        short ev = 0;
        if (umask[u] & 1u) ev |= POLLIN;
        if ((umask[u] & 2u) || ((umask[u] & 4u) && urefs[u]->connecting)) ev |= POLLOUT;
        if (umask[u] & 4u) ev |= POLLPRI;
        pf[u].events = ev;
    }
    pthread_mutex_unlock(&lock);
    int64_t due = duration < 0 ? -1 : now_ms() + duration;
    for (;;) {
        if (d2r_runtime_is_stopping()) { result = fail(D2R_WSAEINTR); goto finish; }
        int64_t left = due < 0 ? 20 : due - now_ms();
        int wait = left > 20 ? 20 : left > 0 ? (int)left : 0;
        int rc = poll(pf, un, wait);
        if (rc < 0) {
            if (errno == EINTR) continue;
            fail(d2r_winsock_error_from_errno(errno));
            goto finish;
        }
        memset(uready, 0, un); result = 0;
        pthread_mutex_lock(&lock);
        for (uint32_t u = 0; u < un; ++u) {
            socket_slot *s = urefs[u];
            if (!s->live || !depth) {
                uint32_t e = depth ? D2R_WSAENOTSOCK : D2R_WSANOTINITIALISED;
                pthread_mutex_unlock(&lock); result = fail(e); goto finish;
            }
            short events = pf[u].revents;
            if (s->connecting && (events & (POLLOUT | POLLERR | POLLHUP))) {
                int e = 0; socklen_t elen = sizeof e;
                if (getsockopt(s->fd, SOL_SOCKET, SO_ERROR, &e, &elen) < 0) e = errno;
                s->connect_error = e; s->connecting = 0;
            }
            if ((umask[u] & 1u) && (events & (POLLIN | POLLHUP | POLLERR))) { uready[u] |= 1u; ++result; }
            if ((umask[u] & 2u) && !s->connect_error &&
                (events & (s->connecting ? POLLOUT : (POLLOUT | POLLHUP | POLLERR)))) {
                uready[u] |= 2u; ++result;
            }
            if ((umask[u] & 4u) && (s->connect_error || (events & POLLPRI))) { uready[u] |= 4u; ++result; }
            if ((!s->connecting && !(umask[u] & 2u)) || s->connect_error) pf[u].events &= (short)~POLLOUT;
            /* poll repeatedly reports a failed connect as writable; suppress
             * that irrelevant event when the caller omitted exceptfds. */
            if (pf[u].events == 0 ||
                (!uready[u] && (events & (POLLERR | POLLHUP)) && pf[u].events == POLLPRI))
                pf[u].fd = -1;
        }
        pthread_mutex_unlock(&lock);
        if (result || (due >= 0 && now_ms() >= due)) break;
        if (d2r_runtime_worker_checkpoint()) { result = fail(D2R_WSAEINTR); goto finish; }
    }
    for (uint32_t set = 0; set < 3; ++set) if (a[set + 1]) {
        uint32_t count = 0;
        for (uint32_t i = starts[set]; i < starts[set] + counts[set]; ++i)
            if (uready[umap[i]] & (1u << set)) d2r_store32(c->mem, a[set + 1] + 4 + 4 * count++, tokens[i], 0);
        d2r_store32(c->mem, a[set + 1], count, 0);
    }
finish:
    for (uint32_t u = 0; u < un; ++u) release(urefs[u]);
    if (d2r_runtime_is_stopping()) d2r_runtime_worker_exit_if_stopping();
    return result;
}

static int local_hostname(char *name, size_t cap) {
    if (!cap) return -1;
    if (gethostname(name, cap) < 0) return -1;
    name[cap - 1] = 0;
#if defined(__APPLE__) && TARGET_OS_IPHONE
    /* iOS frequently reports "localhost" as gethostname(); return a distinct
     * local computer name so gethostname()+gethostbyname() still resolves the
     * device's active interface IP instead of colliding with literal "localhost". */
    if (!name[0] || !strcasecmp(name, "localhost") ||
        !strcasecmp(name, "localhost.localdomain"))
        snprintf(name, cap, "%s", "iphone.local");
#endif
    return 0;
}
static uint32_t ws_hostname(d2r_cpu *c, const uint32_t *a) {
    if (!initialized(NULL)) return BAD;
    if ((int32_t)a[1] <= 0 || !output_span(c->mem, a[0], a[1])) return fail(D2R_WSAEFAULT);
    char name[256];
    if (local_hostname(name, sizeof name) < 0) return fail(d2r_winsock_error_from_errno(errno));
    size_t len = strlen(name) + 1;
    if (len > a[1]) return fail(D2R_WSAEFAULT);
    put_bytes(c->mem, a[0], name, (uint32_t)len);
    jbuf b;
    if (log_begin(&b, "gethostname", 0)) { jb_printf(&b, ",\"rc\":0"); log_end(&b); }
    return 0;
}
static uint32_t resolver_error(int error) {
    switch (error) {
    case EAI_AGAIN: return D2R_WSATRY_AGAIN;
    case EAI_NONAME: return D2R_WSAHOST_NOT_FOUND;
#ifdef EAI_NODATA
#if EAI_NODATA != EAI_NONAME
    case EAI_NODATA: return D2R_WSANO_DATA;
#endif
#endif
    case EAI_MEMORY: return D2R_WSAENOBUFS;
    case EAI_SYSTEM: return d2r_winsock_error_from_errno(errno);
    default: return D2R_WSANO_RECOVERY;
    }
}
static int is_virtual_ifname(const char *name) {
    return name &&
           (!strncmp(name, "awdl", 4) || !strncmp(name, "llw", 3) ||
            !strncmp(name, "anpi", 4) || !strncmp(name, "utun", 4) ||
            !strncmp(name, "bridge", 6) || !strncmp(name, "ap", 2));
}
/* This machine's allowed IPv4 interface addresses (no resolver traffic).
 * Like Windows, loopback answers only when no other address qualifies. */
static void interface_addresses(unsigned char (*addresses)[4], uint32_t *count) {
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list)) return;
    for (int pass = 0; pass < 3 && !*count; ++pass)
    for (struct ifaddrs *it = list; it && *count < 32; it = it->ifa_next) {
        if (!it->ifa_addr || it->ifa_addr->sa_family != AF_INET) continue;
        if (!(it->ifa_flags & IFF_UP)) continue;
        if (!(it->ifa_flags & IFF_LOOPBACK) && !(it->ifa_flags & IFF_RUNNING)) continue;
        struct sockaddr_in a;
        memcpy(&a, it->ifa_addr, sizeof a);
        const unsigned char *ip = (const unsigned char *)&a.sin_addr;
        int is_lo = (ip[0] == 127) || (it->ifa_flags & IFF_LOOPBACK);
        int is_ll = (ip[0] == 169 && ip[1] == 254);
        int is_virt = is_virtual_ifname(it->ifa_name);
        if (pass == 0 && (is_lo || is_ll || is_virt)) continue;
        if (pass == 1 && is_lo) continue;
        if (pass == 2 && !is_lo) continue;
        if (!d2r_winsock_address_allowed(ip)) continue;
        int duplicate = 0;
        for (uint32_t i = 0; i < *count; ++i) if (!memcmp(&a.sin_addr, addresses[i], 4)) duplicate = 1;
        if (!duplicate) memcpy(addresses[(*count)++], &a.sin_addr, 4);
    }
    freeifaddrs(list);
}
/* Contained lookup: dotted literals and "localhost" never reach a resolver;
 * this machine's own name answers from its interface addresses under every
 * allowlist; other names use the system resolver only under an all-address
 * allowlist. Results outside the allowlist are dropped; none left is a
 * refusal. */
static int is_own_name(const char *name) {
    char self[256] = "";
    if (local_hostname(self, sizeof self) < 0) self[0] = 0;
    return self[0] != 0 && !strcasecmp(name, self);
}
static uint32_t lookup(const char *name, int local, unsigned char (*addresses)[4],
                       uint32_t *count, char *canonical) {
    unsigned char literal[4];
    *count = 0;
    if (local) {
        interface_addresses(addresses, count);
        strcpy(canonical, name);
        if (!*count) return D2R_WSANO_DATA;
    } else if (inet_pton(AF_INET, name, literal) == 1) {
        memcpy(addresses[(*count)++], literal, 4); strcpy(canonical, name);
    } else if (!strcasecmp(name, "localhost")) {
        static const unsigned char loopback[4] = {127, 0, 0, 1};
        memcpy(addresses[(*count)++], loopback, 4); strcpy(canonical, "localhost");
    } else if (is_own_name(name)) {
        /* The own name keeps its interface-address answer under the
         * all-address allowlist too (w95-bncs, live-01): the system resolver
         * may answer it with a hosts-file loopback alias (127.0.1.1 on
         * Debian-style hosts), which is neither an interface address nor
         * what Windows answers for the local computer name. No resolver
         * traffic for it either way. */
        interface_addresses(addresses, count);
        strcpy(canonical, name);
        if (!*count) return D2R_WSANO_DATA;
    } else if (!allow_everything()) {
        block_event("gethostbyname", 0, NULL, name);
        return D2R_WSAHOST_NOT_FOUND;
    } else {
        struct addrinfo hints, *res = NULL;
        memset(&hints, 0, sizeof hints);
        hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM; hints.ai_flags = AI_CANONNAME;
        int rc = getaddrinfo(name, NULL, &hints, &res);
        if (rc) return resolver_error(rc);
        for (struct addrinfo *it = res; it && *count < 32; it = it->ai_next) {
            if (it->ai_family != AF_INET || it->ai_addrlen < sizeof(struct sockaddr_in)) continue;
            struct sockaddr_in resolved;
            memcpy(&resolved, it->ai_addr, sizeof resolved);
            const void *addr = &resolved.sin_addr;
            int duplicate = 0;
            for (uint32_t i = 0; i < *count; ++i) if (!memcmp(addr, addresses[i], 4)) duplicate = 1;
            if (!duplicate) memcpy(addresses[(*count)++], addr, 4);
        }
        const char *cn = res->ai_canonname ? res->ai_canonname : name;
        size_t len = strlen(cn) + 1;
        if (len > 256) { freeaddrinfo(res); return D2R_WSAENAMETOOLONG; }
        memcpy(canonical, cn, len);
        freeaddrinfo(res);
        if (!*count) return D2R_WSANO_DATA;
    }
    uint32_t kept = 0;
    for (uint32_t i = 0; i < *count; ++i)
        if (d2r_winsock_address_allowed(addresses[i])) memmove(addresses[kept++], addresses[i], 4);
    if (*count && !kept) { block_event("gethostbyname", 0, NULL, name); *count = 0; return D2R_WSAHOST_NOT_FOUND; }
    *count = kept;
    return 0;
}
static uint32_t hostbyname(d2r_cpu *c, const char *name, int local,
                           unsigned char (*addresses)[4], uint32_t *count) {
    char canonical[256];
    uint32_t error = lookup(name, local, addresses, count, canonical);
    if (error) { fail(error); return 0; }
    size_t len = strlen(canonical) + 1;
    uint32_t gen = atomic_load(&generation);
    if (tls.mem != c->mem || tls.gen != gen || !tls.hostent) {
        uint32_t heap = d2r_GetProcessHeap(c->mem);
        uint32_t p = heap ? d2r_HeapAlloc(c->mem, heap, D2R_HEAP_ZERO_MEMORY, 544) : 0;
        if (!p) { fail(D2R_WSAENOBUFS); return 0; }
        tls.mem = c->mem; tls.gen = gen; tls.hostent = p;
    }
    uint32_t p = tls.hostent;
    if (!output_span(c->mem, p, 544)) { fail(D2R_WSAEFAULT); return 0; }
    /* hostent: name +0, aliases +4, i16 family +8, i16 length +10,
     * address-list +12. aliases is an empty NULL-terminated pointer list. */
    d2r_store32(c->mem, p, p + 288, 0); d2r_store32(c->mem, p + 4, p + 16, 0);
    d2r_store16(c->mem, p + 8, 2, 0); d2r_store16(c->mem, p + 10, 4, 0);
    d2r_store32(c->mem, p + 12, p + 20, 0); d2r_store32(c->mem, p + 16, 0, 0);
    for (uint32_t i = 0; i < *count; ++i) {
        d2r_store32(c->mem, p + 20 + 4 * i, p + 156 + 4 * i, 0);
        put_bytes(c->mem, p + 156 + 4 * i, addresses[i], 4);
    }
    d2r_store32(c->mem, p + 20 + 4 * *count, 0, 0);
    put_bytes(c->mem, p + 288, canonical, (uint32_t)len);
    return p;
}
static uint32_t ws_hostbyname(d2r_cpu *c, const uint32_t *a) {
    if (!initialized(NULL)) return 0;
    char name[256];
    int local = 0;
    if (!a[0]) {
        local = 1;
        name[0] = 0;
    } else {
        if (!read_string(c->mem, a[0], name, sizeof name)) { fail(D2R_WSAEFAULT); return 0; }
        local = !name[0];
    }
    if (local) {
        if (local_hostname(name, sizeof name) < 0) {
            fail(d2r_winsock_error_from_errno(errno));
            return 0;
        }
    }
    unsigned char addresses[32][4]; uint32_t count = 0;
    uint32_t r = hostbyname(c, name, local, addresses, &count);
    jbuf b;
    if (log_begin(&b, "gethostbyname", 0)) {
        if (local) jb_printf(&b, ",\"local\":1");
        else jb_str(&b, "name", name);
        if (r) jb_printf(&b, ",\"rc\":%u", r);
        else jb_printf(&b, ",\"rc\":0,\"err\":%u", d2r_GetLastError());
        jb_printf(&b, ",\"addrs\":[");
        for (uint32_t i = 0; r && i < count; ++i)
            jb_printf(&b, "%s\"%u.%u.%u.%u\"", i ? "," : "", addresses[i][0], addresses[i][1],
                      addresses[i][2], addresses[i][3]);
        jb_printf(&b, "]");
        log_end(&b);
    }
    return r;
}
/* Reuse the independently tested offline pure helpers without opening a
 * socket or changing offline startup state. */
static uint32_t pure(uint16_t ordinal, d2r_cpu *c, const uint32_t *a) {
    uint32_t n; const d2r_socket_stub_adapter *t = d2r_socket_stub_table(&n);
    for (uint32_t i = 0; i < n; ++i) if (t[i].ordinal == ordinal) return t[i].fn(c, a);
    return fail(D2R_WSAEOPNOTSUPP);
}
static uint32_t ws_swap16(d2r_cpu *c, const uint32_t *a) { return pure(9, c, a); }
static uint32_t ws_swap32(d2r_cpu *c, const uint32_t *a) {
    (void)c; uint32_t v = a[0];
    return (v << 24) | ((v << 8) & 0xff0000u) | ((v >> 8) & 0xff00u) | (v >> 24);
}
static uint32_t ws_addr(d2r_cpu *c, const uint32_t *a) { return pure(11, c, a); }
static uint32_t ws_ntoa(d2r_cpu *c, const uint32_t *a) { return pure(12, c, a); }
static uint32_t ws_fdisset(d2r_cpu *c, const uint32_t *a) { return pure(151, c, a); }
static uint32_t ws_geterror(d2r_cpu *c, const uint32_t *a) { return pure(111, c, a); }
static uint32_t ws_seterror(d2r_cpu *c, const uint32_t *a) { return pure(112, c, a); }
#define ROW(o, n, f, a) {o, n, f, a, D2R_SOCKET_PROOF_CATALOGUE}
static const d2r_socket_stub_adapter table[] = {
    ROW(1, "accept", ws_accept, 3), ROW(2, "bind", ws_bind, 3),
    ROW(3, "closesocket", ws_close, 1), ROW(4, "connect", ws_connect, 3),
    ROW(5, "getpeername", ws_getpeername, 3), ROW(6, "getsockname", ws_getsockname, 3),
    ROW(7, "getsockopt", ws_getsockopt, 5), ROW(8, "htonl", ws_swap32, 1),
    ROW(9, "htons", ws_swap16, 1), ROW(10, "ioctlsocket", ws_ioctl, 3),
    ROW(11, "inet_addr", ws_addr, 1), ROW(12, "inet_ntoa", ws_ntoa, 1),
    ROW(13, "listen", ws_listen, 2), ROW(14, "ntohl", ws_swap32, 1),
    ROW(15, "ntohs", ws_swap16, 1), ROW(16, "recv", ws_recv, 4),
    ROW(17, "recvfrom", ws_recvfrom, 6), ROW(18, "select", ws_select, 5),
    ROW(19, "send", ws_send, 4), ROW(20, "sendto", ws_sendto, 6),
    ROW(21, "setsockopt", ws_setsockopt, 5), ROW(22, "shutdown", ws_shutdown, 2),
    ROW(23, "socket", ws_socket, 3), ROW(52, "gethostbyname", ws_hostbyname, 1),
    ROW(57, "gethostname", ws_hostname, 2), ROW(111, "WSAGetLastError", ws_geterror, 0),
    ROW(112, "WSASetLastError", ws_seterror, 1), ROW(115, "WSAStartup", ws_startup, 2),
    ROW(116, "WSACleanup", ws_cleanup, 0), ROW(151, "__WSAFDIsSet", ws_fdisset, 2)
};
#undef ROW
const d2r_socket_stub_adapter *d2r_winsock_table(uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof table / sizeof table[0]);
    return table;
}
int d2r_winsock_set_mode(d2r_winsock_mode value) {
    if (value < D2R_WINSOCK_FROM_ENV || value > D2R_WINSOCK_REAL) return -1;
    pthread_mutex_lock(&lock);
    if (depth || d2r_socket_stub_get_stats().startup_depth) { pthread_mutex_unlock(&lock); return -1; }
    atomic_store(&mode, value);
    pthread_mutex_unlock(&lock); return 0;
}
int d2r_register_winsock(void) {
    int selected = atomic_load(&mode);
    if (selected == D2R_WINSOCK_FROM_ENV) {
        const char *env = getenv("D2R_WINSOCK_MODE");
        if (!env || !strcmp(env, "offline")) selected = D2R_WINSOCK_OFFLINE;
        else if (!strcmp(env, "real")) selected = D2R_WINSOCK_REAL;
        else return -1;
    }
    if (d2r_winsock_get_stats().startup_depth || d2r_socket_stub_get_stats().startup_depth) return -1;
    if (selected == D2R_WINSOCK_REAL) {
        pthread_mutex_lock(&allow_lock);
        int explicit_list = allow_explicit;
        pthread_mutex_unlock(&allow_lock);
        if (!explicit_list) {
            const char *env = getenv("D2R_WINSOCK_ALLOW");
            allow_rule rules[ALLOW_MAX]; uint32_t n = 0;
            if (parse_allow(env ? env : "127.0.0.0/8", rules, &n)) return -1;
            pthread_mutex_lock(&allow_lock);
            memcpy(allow_rules, rules, sizeof rules); allow_count = n;
            pthread_mutex_unlock(&allow_lock);
        }
    }
    d2r_overlapped_set_socket_resolver(selected == D2R_WINSOCK_REAL ? native_fd : NULL);
    /* one provenance trail for both spellings and both modes (HLE_AUDIT
     * rule 1): the lane owns the takeover; the mode picks the bodies. */
    const char *winsock_reason =
        selected == D2R_WINSOCK_REAL
        ? "real IPv4 winsock over POSIX sockets (WINSOCK.md egress "
          "allowlist); replaces the socket_stub rows per the documented "
          "registration order"
        : "offline mode rebinds every network API to the socket_stub "
          "failure bodies (byte swaps stay pure; mode changes never leave "
          "a native registration behind)";
    uint32_t n, offline_n;
    const d2r_socket_stub_adapter *t = d2r_winsock_table(&n);
    const d2r_socket_stub_adapter *offline = d2r_socket_stub_table(&offline_n);
    const char *dlls[] = {"WS2_32.dll", "WSOCK32.dll"};
    for (uint32_t d = 0; d < 2; ++d) for (uint32_t i = 0; i < n; ++i) {
        d2r_shim_fn fn = t[i].fn;
        if (selected == D2R_WINSOCK_OFFLINE) {
            /* Additional network APIs share bind's offline error; byte swaps
             * remain pure. Every alias is rebound, so mode changes during a
             * quiescent setup cannot leave a native registration behind. */
            fn = offline[1].fn;
            if (t[i].ordinal == 8 || t[i].ordinal == 14) fn = ws_swap32;
            for (uint32_t j = 0; j < offline_n; ++j)
                if (t[i].ordinal == offline[j].ordinal) { fn = offline[j].fn; break; }
        }
        if (d2r_register_shim_ordinal_ex(dlls[d], t[i].ordinal, fn, t[i].nargs,
                                         D2R_CONV_STDCALL, "winsock",
                                         winsock_reason, D2R_SHIM_FULL) ||
            d2r_register_shim_ex(dlls[d], t[i].name, fn, t[i].nargs,
                                 D2R_CONV_STDCALL, "winsock",
                                 winsock_reason, D2R_SHIM_FULL)) return -1;
    }
    return (int)n; /* API count, independent of named/ordinal aliases. */
}
