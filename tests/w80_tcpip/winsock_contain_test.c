/* w80-tcpip: egress containment, resolver containment and per-call traffic
 * logging of the native Winsock backend (runtime/src/winsock_adapters.c).
 * Authored fixture; no game bytes. Real loopback sockets only: every
 * refused destination is refused before any host syscall could reach it.
 * Calls go straight through d2r_winsock_table() rows with guest-memory
 * arguments (the import-thunk path is covered by tests/astra_wave10). */
#define _POSIX_C_SOURCE 200809L
#include "d2r/winsock_adapters.h"
#include "d2r/winshim.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s (WSA=%u)\n", \
    __LINE__, #x, d2r_GetLastError()); exit(1); } } while (0)
#define BAD UINT32_MAX
#define SCR 0x20000000u
#define ADDR (SCR + 0x400u)
#define LEN (SCR + 0x420u)
#define OPT (SCR + 0x440u)
#define NAME (SCR + 0x600u)
#define BUF (SCR + 0x1000u)
#define BUF2 (SCR + 0x2000u)

static d2r_memory *mem;
static d2r_cpu cpu;
static char logpath[256];
static int logfd = -1;

static uint32_t call(unsigned ord, const uint32_t *a) {
    uint32_t n;
    const d2r_socket_stub_adapter *t = d2r_winsock_table(&n);
    for (uint32_t i = 0; i < n; ++i)
        if (t[i].ordinal == ord) return t[i].fn(&cpu, a);
    fprintf(stderr, "FAIL no ordinal %u\n", ord);
    exit(1);
}
#define C(o, ...) call(o, (const uint32_t[]){__VA_ARGS__, 0})
static void put(uint32_t p, const void *s, size_t n) {
    const unsigned char *b = s;
    for (size_t i = 0; i < n; ++i) d2r_store8(mem, p + (uint32_t)i, b[i], 0);
}
static uint32_t u32(uint32_t p) { return d2r_load32(mem, p, 0); }
static void w32(uint32_t p, uint32_t v) { d2r_store32(mem, p, v, 0); }
static void addr(const char *ip, unsigned port) {
    unsigned char b[16] = {2, 0, (unsigned char)(port >> 8), (unsigned char)port};
    CHECK(inet_pton(AF_INET, ip, b + 4) == 1);
    put(ADDR, b, sizeof b); w32(LEN, 16);
}
static unsigned port_of(uint32_t s) {
    w32(LEN, 16); CHECK(C(6, s, ADDR, LEN) == 0);
    return (unsigned)d2r_load8(mem, ADDR + 2, 0) << 8 | d2r_load8(mem, ADDR + 3, 0);
}
/* The first IPv4 address of a guest hostent equals want. */
static int first_addr_is(uint32_t he, const unsigned char want[4]) {
    uint32_t a = u32(u32(he + 12));
    for (int i = 0; i < 4; ++i) if (d2r_load8(mem, a + (uint32_t)i, 0) != want[i]) return 0;
    return 1;
}
static void expect(uint32_t r, uint32_t err) {
    CHECK(r == BAD); CHECK(d2r_GetLastError() == err);
}
static char *read_log(void) {
    static char text[1 << 20];
    int fd = open(logpath, O_RDONLY);
    CHECK(fd >= 0);
    ssize_t n = read(fd, text, sizeof text - 1);
    close(fd);
    CHECK(n >= 0);
    text[n] = 0;
    return text;
}
static unsigned count(const char *hay, const char *needle) {
    unsigned k = 0;
    for (const char *p = hay; (p = strstr(p, needle)); p += strlen(needle)) ++k;
    return k;
}

static void allowlist_parsing(void) {
    char text[400];
    CHECK(d2r_winsock_set_allowlist("127.0.0.0/8") == 0);
    d2r_winsock_allowlist_text(text, sizeof text); CHECK(!strcmp(text, "127.0.0.0/8"));
    CHECK(d2r_winsock_set_allowlist(" 10.1.2.3 , 192.168.7.9/16\t127.0.0.1/32 ") == 0);
    d2r_winsock_allowlist_text(text, sizeof text);
    CHECK(!strcmp(text, "10.1.2.3/32,192.168.0.0/16,127.0.0.1/32"));
    const unsigned char in1[4] = {192, 168, 200, 1}, out1[4] = {192, 169, 0, 1};
    const unsigned char lo2[4] = {127, 0, 0, 2};
    CHECK(d2r_winsock_address_allowed(in1) && !d2r_winsock_address_allowed(out1));
    CHECK(!d2r_winsock_address_allowed(lo2));
    CHECK(d2r_winsock_set_allowlist("none") == 0);
    d2r_winsock_allowlist_text(text, sizeof text); CHECK(!strcmp(text, "none"));
    CHECK(!d2r_winsock_address_allowed(lo2));
    CHECK(d2r_winsock_set_allowlist("0.0.0.0/0") == 0);
    CHECK(d2r_winsock_address_allowed(out1));
    static const char *bad[] = {"", " , ", "1.2.3", "1.2.3.4/33", "1.2.3.4/", "abc",
                                "1.2.3.4/8x", "1.2.3.4/-1", "none,127.0.0.1",
                                "256.1.1.1", "1.1.1.1/008"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        CHECK(d2r_winsock_set_allowlist(bad[i]) == -1);
    char many[512] = "";
    for (int i = 0; i < 17; ++i) {
        char one[24]; snprintf(one, sizeof one, "%s10.0.0.%d", i ? "," : "", i);
        strcat(many, one);
    }
    CHECK(d2r_winsock_set_allowlist(many) == -1);              /* > 16 rules */
    d2r_winsock_allowlist_text(text, sizeof text); CHECK(!strcmp(text, "0.0.0.0/0"));
    puts("w80 contain: allowlist parsing, canonical text and matching passed");
}

static void registration(void) {
    /* Real registration reads D2R_WINSOCK_ALLOW unless a list was set. */
    CHECK(d2r_winsock_set_allowlist(NULL) == 0);
    CHECK(d2r_winsock_set_mode(D2R_WINSOCK_REAL) == 0);
    CHECK(setenv("D2R_WINSOCK_ALLOW", "1.2.3", 1) == 0);
    CHECK(d2r_register_winsock() == -1);                        /* pre-guest failure */
    CHECK(setenv("D2R_WINSOCK_ALLOW", "127.0.0.1/32", 1) == 0);
    CHECK(d2r_register_winsock() == 30);
    char text[400];
    d2r_winsock_allowlist_text(text, sizeof text); CHECK(!strcmp(text, "127.0.0.1/32"));
    CHECK(unsetenv("D2R_WINSOCK_ALLOW") == 0);
    CHECK(d2r_register_winsock() == 30);                        /* default: loopback /8 */
    d2r_winsock_allowlist_text(text, sizeof text); CHECK(!strcmp(text, "127.0.0.0/8"));
    CHECK(setenv("D2R_WINSOCK_ALLOW", "1.2.3", 1) == 0);
    CHECK(d2r_winsock_set_allowlist("127.0.0.0/8") == 0);       /* explicit beats env */
    CHECK(d2r_register_winsock() == 30);
    CHECK(unsetenv("D2R_WINSOCK_ALLOW") == 0);
    CHECK(d2r_winsock_set_traffic_log(-2) == -1);
    puts("w80 contain: registration env/explicit allowlist and invalid-env failure passed");
}

static void containment(void) {
    d2r_winsock_stats before = d2r_winsock_get_stats();
    CHECK(C(115, 0x101, SCR + 0x3000u) == 0);
    /* Fog's diagnostic shape: UDP connect to a third-party echo port. */
    uint32_t u = C(23, 2, 2, 0); CHECK(u != BAD);
    addr("24.105.29.30", 7); expect(C(4, u, ADDR, 16), D2R_WSAENETUNREACH);
    put(BUF, "probe", 5);
    addr("192.0.2.1", 9); expect(C(20, u, BUF, 5, 0, ADDR, 16), D2R_WSAENETUNREACH);
    /* Allowed loopback datagram still flows. */
    uint32_t r = C(23, 2, 2, 17); CHECK(r != BAD);
    addr("127.0.0.1", 0); CHECK(C(2, r, ADDR, 16) == 0);
    unsigned rport = port_of(r);
    addr("127.0.0.1", rport); CHECK(C(20, u, BUF, 5, 0, ADDR, 16) == 5);
    CHECK(C(16, r, BUF2, 64, 0) == 5);
    CHECK(C(3, u) == 0 && C(3, r) == 0);
    /* TCP connect outside the list never leaves the host. */
    uint32_t t = C(23, 2, 1, 6); CHECK(t != BAD);
    addr("10.255.255.1", 4000); expect(C(4, t, ADDR, 16), D2R_WSAENETUNREACH);
    CHECK(C(3, t) == 0);
    /* Accepted peers outside the list are closed: list = 127.0.0.2 only,
     * native client connects from 127.0.0.1 around the adapter. */
    CHECK(C(116, 0) == 0);
    CHECK(d2r_winsock_set_allowlist("127.0.0.2/32") == 0);
    CHECK(C(115, 0x101, SCR + 0x3000u) == 0);
    uint32_t l = C(23, 2, 1, 0); CHECK(l != BAD);
    addr("127.0.0.1", 0); CHECK(C(2, l, ADDR, 16) == 0); CHECK(C(13, l, 4) == 0);
    unsigned lport = port_of(l);
    int native = socket(AF_INET, SOCK_STREAM, 0); CHECK(native >= 0);
    struct sockaddr_in sa; memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET; sa.sin_port = htons((uint16_t)lport);
    sa.sin_addr.s_addr = htonl(0x7f000001u);
    CHECK(connect(native, (struct sockaddr *)&sa, sizeof sa) == 0);
    w32(LEN, 16); expect(C(1, l, ADDR, LEN), D2R_WSAECONNABORTED);
    char byte; CHECK(read(native, &byte, 1) == 0);              /* closed, not adopted */
    close(native);
    CHECK(d2r_winsock_get_stats().live_sockets == 1);
    CHECK(C(3, l) == 0 && C(116, 0) == 0);
    CHECK(d2r_winsock_set_allowlist("127.0.0.0/8") == 0);
    d2r_winsock_stats after = d2r_winsock_get_stats();
    CHECK(after.blocked == before.blocked + 4);
    puts("w80 contain: connect/sendto/accept refusals before host egress passed");
}

static void resolver(void) {
    CHECK(C(115, 0x101, SCR + 0x3000u) == 0);
    put(NAME, "localhost", 10);
    uint32_t he = C(52, NAME); CHECK(he);
    CHECK(u32(u32(u32(he + 12))) == 0x0100007fu && u32(u32(he + 12) + 4) == 0);
    put(NAME, "127.0.0.9", 10);
    he = C(52, NAME); CHECK(he && u32(u32(u32(he + 12))) == 0x0900007fu);
    uint32_t blocked = d2r_winsock_get_stats().blocked;
    put(NAME, "10.1.2.3", 9);                                   /* literal outside list */
    CHECK(C(52, NAME) == 0 && d2r_GetLastError() == D2R_WSAHOST_NOT_FOUND);
    put(NAME, "updates.example.invalid", 24);                   /* never resolved */
    CHECK(C(52, NAME) == 0 && d2r_GetLastError() == D2R_WSAHOST_NOT_FOUND);
    put(NAME, "evil\"na\\me\x01", 12);                          /* escaped in the log */
    CHECK(C(52, NAME) == 0 && d2r_GetLastError() == D2R_WSAHOST_NOT_FOUND);
    CHECK(d2r_winsock_get_stats().blocked == blocked + 3);
    /* Own host name: allowed interface addresses only; loopback list keeps
     * 127.0.0.1 (the only allowed interface address on any host). */
    CHECK(C(57, NAME, 256) == 0);
    he = C(52, NAME); CHECK(he);
    CHECK(d2r_load8(mem, u32(u32(he + 12)), 0) == 127);
    put(NAME, "", 1);                                           /* "" = local host */
    he = C(52, NAME); CHECK(he && d2r_load8(mem, u32(u32(he + 12)), 0) == 127);
    /* Own host name under the all-address opt-in list (w95-bncs): still the
     * machine's interface addresses, non-loopback first, exactly as under a
     * contained list — never the system resolver's answer. (A Debian-style
     * /etc/hosts maps the own name to 127.0.1.1, which is not an interface
     * address.) The wanted first address is read from the interfaces here,
     * so the check holds on a loopback-only host too. */
    CHECK(d2r_winsock_set_allowlist("0.0.0.0/0") == 0);
    unsigned char want[4] = {127, 0, 0, 1};
    struct ifaddrs *ifs = NULL;
    if (getifaddrs(&ifs) == 0) {
        for (struct ifaddrs *it = ifs; it; it = it->ifa_next) {
            if (!it->ifa_addr || it->ifa_addr->sa_family != AF_INET) continue;
            const unsigned char *ip = (const unsigned char *)
                &((const struct sockaddr_in *)it->ifa_addr)->sin_addr;
            if (ip[0] == 127) continue;
            memcpy(want, ip, 4);
            break;
        }
        freeifaddrs(ifs);
    }
    CHECK(C(57, NAME, 256) == 0);
    he = C(52, NAME);
    CHECK(he && first_addr_is(he, want));
    put(NAME, "", 1);
    he = C(52, NAME);
    CHECK(he && first_addr_is(he, want));
    CHECK(d2r_winsock_get_stats().blocked == blocked + 3);       /* nothing new refused */
    CHECK(d2r_winsock_set_allowlist("127.0.0.0/8") == 0);        /* the default list again */
    CHECK(C(116, 0) == 0);
    puts("w80 contain: literal/localhost/own-name answers and refused lookups passed");
}

static void traffic_log(void) {
    CHECK(C(115, 0x101, SCR + 0x3000u) == 0);
    uint32_t l = C(23, 2, 1, 0); CHECK(l != BAD);
    addr("127.0.0.1", 0); CHECK(C(2, l, ADDR, 16) == 0); CHECK(C(13, l, 2) == 0);
    unsigned port = port_of(l);
    uint32_t c = C(23, 2, 1, 0); CHECK(c != BAD);
    w32(OPT, 1); CHECK(C(21, c, 6, 1, OPT, 4) == 0);
    addr("127.0.0.1", port); CHECK(C(4, c, ADDR, 16) == 0);
    w32(LEN, 16); uint32_t s = C(1, l, ADDR, LEN); CHECK(s != BAD);
    static const unsigned char greeting[] = {0xaf, 0x01};
    put(BUF, greeting, 2); CHECK(C(19, s, BUF, 2, 0) == 2);
    CHECK(C(16, c, BUF2, 16, 2) == 2);                          /* MSG_PEEK */
    CHECK(C(16, c, BUF2, 16, 0) == 2);
    w32(OPT, 1); CHECK(C(10, c, D2R_WSA_FIONBIO, OPT) == 0);
    expect(C(16, c, BUF2, 16, 0), D2R_WSAEWOULDBLOCK);          /* counted only */
    CHECK(C(3, c) == 0);
    d2r_winsock_reset();
    char *text = read_log();
    unsigned lines = count(text, "\n");
    CHECK(lines > 10);
    char want[32];
    for (unsigned i = 0; i < lines; ++i) {                      /* contiguous seq */
        snprintf(want, sizeof want, "{\"seq\":%u,", i);
        CHECK(strstr(text, want));
    }
    for (const char *p = text; *p; p = strchr(p, '\n') + 1)     /* whole lines */
        CHECK(p[0] == '{' && strchr(p, '\n')[-1] == '}');
    CHECK(count(text, "\"api\":\"block\"") == 7);   /* 4 above + 3 resolver */
    CHECK(strstr(text, "\"call\":\"connect\",\"dest\":\"24.105.29.30:7\""));
    CHECK(strstr(text, "\"call\":\"sendto\",\"dest\":\"192.0.2.1:9\""));
    CHECK(strstr(text, "\"call\":\"accept\",\"dest\":\"127.0.0.1:"));
    CHECK(strstr(text, "\"name\":\"evil\\\"na\\\\me\\u0001\""));
    CHECK(strstr(text, "\"name\":\"updates.example.invalid\""));
    CHECK(strstr(text, "\"api\":\"bind\"") && strstr(text, "\"api\":\"listen\""));
    CHECK(strstr(text, "\"api\":\"setsockopt\"") && strstr(text, "\"level\":\"0x6\""));
    CHECK(strstr(text, "\"api\":\"connect\"") && strstr(text, "\"api\":\"accept\""));
    CHECK(strstr(text, "\"api\":\"send\"") && strstr(text, "\"hex\":\"af01\""));
    CHECK(strstr(text, "\"peek\":1"));
    CHECK(count(text, "\"api\":\"recv\"") == 3);                /* udp + peek + read */
    CHECK(strstr(text, "\"api\":\"ioctlsocket\",\"sock\""));
    CHECK(strstr(text, "\"api\":\"reset\"") &&
          strstr(text, "\"wouldblock\":{\"recv\":1,\"send\":0,\"accept\":0}"));
    CHECK(strstr(text, "\"api\":\"gethostbyname\",\"local\":1"));
    d2r_winsock_stats st = d2r_winsock_get_stats();
    CHECK(st.log_events == lines && st.log_errors == 0 && st.live_sockets == 0);
    puts("w80 contain: JSON-lines traffic log (lifecycle, payload hex, peek, blocks, reset summary) passed");
}

int main(void) {
    mem = d2r_mem_reserve(); CHECK(mem);
    CHECK(d2r_mem_map(mem, SCR, 0x20000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    cpu.mem = mem;
    const char *dir = getenv("W80_TEST_DIR");
    snprintf(logpath, sizeof logpath, "%s/winsock-%ld.jsonl", dir ? dir : "/tmp", (long)getpid());
    logfd = open(logpath, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0600);
    CHECK(logfd >= 0);
    allowlist_parsing();
    registration();
    CHECK(d2r_winsock_set_traffic_log(logfd) == 0);
    containment();
    resolver();
    traffic_log();
    CHECK(d2r_winsock_set_traffic_log(-1) == 0);
    close(logfd);
    unlink(logpath);
    d2r_iocp_reset();
    puts("winsock_contain_test: all checks passed");
    return 0;
}
