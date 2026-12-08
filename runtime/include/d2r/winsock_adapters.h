/* Native IPv4 Winsock over POSIX/BSD sockets. See WINSOCK.md. */
#ifndef D2R_WINSOCK_ADAPTERS_H
#define D2R_WINSOCK_ADAPTERS_H
#include "d2r/socket_stub_adapters.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum d2r_winsock_mode {
    D2R_WINSOCK_FROM_ENV = -1,
    D2R_WINSOCK_OFFLINE = 0,
    D2R_WINSOCK_REAL = 1
} d2r_winsock_mode;

/* Setup only, with guest threads stopped. Explicit API overrides environment.
 * FROM_ENV reads D2R_WINSOCK_MODE=offline|real; absent means offline. Invalid
 * values fail registration rather than silently enabling networking. */
int d2r_winsock_set_mode(d2r_winsock_mode mode);
/* Primary name follows run_boot.py's d2r_register_<lane> discovery contract. */
int d2r_register_winsock(void);
#define d2r_register_winsock_adapters d2r_register_winsock
/* Close every native socket and invalidate TLS guest buffers. Quiescent only;
 * call BEFORE destroying/recreating the guest arena. Mode override persists. */
void d2r_winsock_reset(void);
/* Native table: 24 game imports plus getsockopt/htonl/ntohl/recvfrom/sendto/
 * shutdown. SDK arities are catalogue evidence, not binary caller proofs. */
const d2r_socket_stub_adapter *d2r_winsock_table(uint32_t *count);
uint32_t d2r_winsock_error_from_errno(int error);

/* Real-mode egress containment. spec lists IPv4 "a.b.c.d" or "a.b.c.d/n"
 * entries separated by commas/spaces (at most 16), or "none". NULL selects
 * D2R_WINSOCK_ALLOW at the next real registration, defaulting to 127.0.0.0/8;
 * an invalid environment value fails that registration. Setup only (same
 * quiescence as set_mode); an invalid spec returns -1 and keeps the list.
 * Blocked: connect and addressed sendto (WSAENETUNREACH), accepted peers
 * (closed, WSAECONNABORTED), and gethostbyname. The resolver answers dotted
 * literals and "localhost" itself, and this machine's own host name from its
 * allowed interface addresses (getifaddrs; loopback only when no other
 * allowed address exists, as on Windows); other names reach the system resolver
 * only when the list contains 0.0.0.0/0, else WSAHOST_NOT_FOUND. Answers
 * outside the list are dropped. Every block is counted, logged to stderr
 * and to the traffic log. */
int d2r_winsock_set_allowlist(const char *spec);
/* Active list as "a.b.c.d/n,..." ("none" when empty, "" before set). */
void d2r_winsock_allowlist_text(char *out, size_t size);
/* 1 when the four network-order IPv4 bytes are inside the active list. */
int d2r_winsock_address_allowed(const unsigned char address[4]);

/* Per-call traffic log: one JSON object per line on fd (borrowed; keep it
 * open until after d2r_winsock_reset). -1 disables. Lifecycle, option,
 * resolver, block and transfer calls are logged with guest SOCKET tokens,
 * host endpoints and hex payloads of the bytes actually transferred.
 * Nonblocking WSAEWOULDBLOCK results are counted, not logged, and appear
 * in the summary line that reset writes. Returns 0, or -1 for fd < -1. */
int d2r_winsock_set_traffic_log(int fd);

typedef struct d2r_winsock_stats {
    uint32_t startup_depth;
    uint32_t live_sockets;
    uint32_t blocked;      /* containment refusals since process start */
    uint32_t log_events;   /* traffic log lines written */
    uint32_t log_errors;   /* traffic log lines lost (write failure/OOM) */
} d2r_winsock_stats;
d2r_winsock_stats d2r_winsock_get_stats(void);

#define D2R_WSAEINTR             10004u
#define D2R_WSAEACCES            10013u
#define D2R_WSAEINVAL            10022u
#define D2R_WSAEMFILE            10024u
#define D2R_WSAEWOULDBLOCK       10035u
#define D2R_WSAEINPROGRESS       10036u
#define D2R_WSAEALREADY          10037u
#define D2R_WSAEDESTADDRREQ      10039u
#define D2R_WSAEMSGSIZE          10040u
#define D2R_WSAEPROTOTYPE        10041u
#define D2R_WSAENOPROTOOPT       10042u
#define D2R_WSAEPROTONOSUPPORT   10043u
#define D2R_WSAESOCKTNOSUPPORT   10044u
#define D2R_WSAEOPNOTSUPP        10045u
#define D2R_WSAEPFNOSUPPORT     10046u
#define D2R_WSAEAFNOSUPPORT      10047u
#define D2R_WSAEADDRINUSE        10048u
#define D2R_WSAEADDRNOTAVAIL     10049u
#define D2R_WSAENETUNREACH       10051u
#define D2R_WSAENETRESET         10052u
#define D2R_WSAECONNABORTED      10053u
#define D2R_WSAECONNRESET        10054u
#define D2R_WSAENOBUFS           10055u
#define D2R_WSAEISCONN           10056u
#define D2R_WSAENOTCONN          10057u
#define D2R_WSAESHUTDOWN         10058u
#define D2R_WSAETIMEDOUT         10060u
#define D2R_WSAECONNREFUSED      10061u
#define D2R_WSAELOOP             10062u
#define D2R_WSAENAMETOOLONG      10063u
#define D2R_WSAEHOSTDOWN         10064u
#define D2R_WSAEHOSTUNREACH      10065u
#define D2R_WSAHOST_NOT_FOUND    11001u
#define D2R_WSATRY_AGAIN         11002u
#define D2R_WSANO_RECOVERY       11003u
#define D2R_WSANO_DATA           11004u
#define D2R_WSA_FIONBIO          0x8004667eu
#define D2R_WSA_FIONREAD         0x4004667fu
/* x86 guest layouts; NEVER cast guest pointers to host socket structs. */
#define D2R_WSA_SOCKADDR_IN_SIZE 16u
#define D2R_WSA_FD_CAPACITY      64u
#define D2R_WSA_TIMEVAL_SIZE     8u
#define D2R_WSA_HOSTENT_SIZE     16u

/* -- The C-side gate hook + teardown envelope emitter ------------------------
 * docs/realm/WINSOCK_GATE_HOOK.md; the harness contract is pinned by realm
 * slices 5-8 (adapter traffic schema, close vocabulary). Setup: install the
 * callback (or (NULL, NULL) to disable) while the guest is stopped; with
 * NO callback installed the adapters behave exactly as without one. */

/* The pinned teardown close codes (messages.py §1.7.4; D2NET_JOIN.md §5):
 * exactly this pair, nothing else is ever emitted or accepted. */
#define D2R_WINSOCK_CLOSE_SAVED 4005u /* saved up to the last moment */
#define D2R_WINSOCK_CLOSE_LOST  1006u /* connection lost under the session */

typedef enum d2r_winsock_gate_event_kind {
    D2R_WINSOCK_GATE_ADOPT = 1,     /* accept() adopted a stream connection */
    D2R_WINSOCK_GATE_FIRST_READ,    /* first bytes revealed on that token */
    D2R_WINSOCK_GATE_CLOSE          /* its closesocket(): the teardown point */
} d2r_winsock_gate_event_kind;

typedef struct d2r_winsock_gate_event {
    unsigned kind;         /* d2r_winsock_gate_event_kind value */
    unsigned stream;       /* the token is a SOCK_STREAM socket */
    uint32_t sock;         /* the connection's guest SOCKET token; ADOPT
                              carries the freshly accepted token */
    uint32_t listener;     /* ADOPT: token accepted on; else 0 */
    uint32_t rc;           /* ADOPT: the accept call's result; else 0 */
    uint32_t n;            /* FIRST_READ: revealed-byte count; else 0 */
    uint32_t code;         /* CLOSE: adapter-selected envelope code
                              (SAVED, or LOST after a link fault was
                              observed on this token). The callback may
                              overwrite it before requesting the send. */
    const void *bytes;     /* FIRST_READ: n revealed bytes, valid only
                              inside the callback call; else NULL */
    unsigned have_local, have_peer;      /* endpoint validity flags */
    unsigned char local[4], peer[4];     /* network-order IPv4 */
    unsigned local_port, peer_port;      /* host-order ports */
} d2r_winsock_gate_event;

typedef int (*d2r_winsock_gate_fn)(d2r_winsock_gate_event *event, void *user);

/* ADOPT/FIRST_READ return values are ignored (the callback is observational
 * there). CLOSE returns nonzero = the emitter writes the PINNED teardown
 * envelope -- a TEXT carrier frame {"t":"close","code":<code>} with the
 * pinned shim header (kind byte + u32 LE length) -- onto that connection
 * before the socket is torn down, best-effort (a send failure is swallowed),
 * and re-logs it as an adapter-schema send record; zero = no bytes, which is
 * how a session the gate never admitted keeps closing with nothing back
 * (D2NET_JOIN.md §5). The callback runs on the guest thread making the host
 * call with no socket mutex held; it must not re-enter winsock adapters on
 * the same token, and the records it persists elsewhere must stay token-free
 * (the gate-log contract). Returns 0 always; (NULL, NULL) disables. */
int d2r_winsock_set_gate(d2r_winsock_gate_fn gate, void *user);
#ifdef __cplusplus
}
#endif
#endif
