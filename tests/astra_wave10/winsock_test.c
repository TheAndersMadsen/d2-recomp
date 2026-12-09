/* Authored PE fixture, independent ordinal/arity expectations, real loopback.
 * No game file required; every Winsock call crosses the dispatcher IAT path. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/winsock_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/winshim.h"
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL pid=%ld line=%d: %s (WSA=%u)\n", (long)getpid(), __LINE__, #x, d2r_GetLastError()); exit(1); } } while (0)
#define BAD UINT32_MAX
#define SCR 0x20000000u
#define ADDR (SCR + 0x400u)
#define LEN (SCR + 0x420u)
#define OPT (SCR + 0x440u)
#define OPTLEN (SCR + 0x450u)
#define READSET (SCR + 0x500u)
#define WRITESET (SCR + 0x700u)
#define EXCEPTSET (SCR + 0x900u)
#define TIMEOUT (SCR + 0xb00u)
#define BUF (SCR + 0x1000u)
#define BUF2 (SCR + 0x2000u)
#define IAT 0x00402200u
static const struct { unsigned ord, nargs; } expected[] = {
    {1,3},{2,3},{3,1},{4,3},{5,3},{6,3},{7,5},{8,1},{9,1},{10,3},
    {11,1},{12,1},{13,2},{14,1},{15,1},{16,4},{17,6},{18,5},{19,4},
    {20,6},{21,5},{22,2},{23,3},{52,1},{57,2},{111,0},{112,1},{115,2},{116,0},{151,2}
};
#define N (sizeof expected / sizeof expected[0])
static d2r_memory *mem;
static d2r_pe_image *img;
static _Thread_local d2r_cpu cpu;
static _Thread_local uint32_t stack = SCR + 0xf000u;
static unsigned char pe[0xa00];
static void p16(unsigned p, unsigned v) { pe[p] = (unsigned char)v; pe[p+1] = (unsigned char)(v>>8); }
static void p32(unsigned p, uint32_t v) { p16(p, v); p16(p+2, v>>16); }
static void put(uint32_t p, const void *s, size_t n) {
    const unsigned char *b = s;
    for (size_t i = 0; i < n; ++i) d2r_store8(mem, p+(uint32_t)i, b[i], 0);
}
static uint32_t u32(uint32_t p) { return d2r_load32(mem, p, 0); }
static void w32(uint32_t p, uint32_t v) { d2r_store32(mem, p, v, 0); }
static void trap(const char *what, uint32_t pc, void *user) {
    (void)user; fprintf(stderr, "dispatch trap %x: %s\n", pc, what); exit(1);
}
static uint32_t call(unsigned ord, const uint32_t *args) {
    size_t row = 0; while (row < N && expected[row].ord != ord) ++row;
    CHECK(row < N);
    uint32_t esp = stack;
    for (unsigned i = expected[row].nargs; i-- > 0;) { esp -= 4; w32(esp, args[i]); }
    esp -= 4; w32(esp, 0x00401006);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, esp);
    d2r_dispatch(&cpu, u32(IAT+4*(uint32_t)row), 0x00401000);
    CHECK(d2r_reg_get(&cpu, D2R_REG_ESP, 4) == stack);
    CHECK(d2r_reg_get(&cpu, D2R_REG_EIP, 4) == 0x00401006);
    return (uint32_t)d2r_reg_get(&cpu, D2R_REG_EAX, 4);
}
#define C(o, ...) call(o, (const uint32_t[]){__VA_ARGS__})
#define C0(o) C(o,0)
static void setup(const char *dll) {
    d2r_cpu_set_trap(trap, NULL); d2r_pe_reset_thunk_region();
    d2r_shim_reset(); d2r_winsock_reset();
    mem = d2r_mem_reserve(); CHECK(mem);
    memset(pe, 0, sizeof pe);
    pe[0]='M'; pe[1]='Z'; p32(0x3c,0x40); memcpy(pe+0x40,"PE\0\0",4);
    unsigned coff=0x44, opt=coff+20, sec=opt+224;
    p16(coff,0x14c); p16(coff+2,2); p16(coff+16,224); p16(coff+18,0x102);
    p16(opt,0x10b); p32(opt+16,0x1000); p32(opt+28,0x400000);
    p32(opt+32,0x1000); p32(opt+36,0x200); p32(opt+56,0x3000);
    p32(opt+60,0x400); p16(opt+68,3); p32(opt+92,16);
    p32(opt+104,0x2000); p32(opt+108,40);
    memcpy(pe+sec,".text",5); p32(sec+8,0x1000); p32(sec+12,0x1000);
    p32(sec+16,0x200); p32(sec+20,0x400); p32(sec+36,0x60000020);
    sec+=40; memcpy(pe+sec,".rdata",6); p32(sec+8,0x1000); p32(sec+12,0x2000);
    p32(sec+16,0x400); p32(sec+20,0x600); p32(sec+36,0x40000040);
    pe[0x400]=0xc3; p32(0x600,0x2100); p32(0x60c,0x2300); p32(0x610,0x2200);
    memcpy(pe+0x900,dll,strlen(dll)+1);
    for (unsigned i=0;i<N;++i) { p32(0x700+4*i,0x80000000u|expected[i].ord); p32(0x800+4*i,0x80000000u|expected[i].ord); }
    CHECK(d2r_pe_load(mem,pe,sizeof pe,0,&img)==0);
    static const d2r_target dummy[]={{0x401000,NULL}};
    d2r_dispatch_init(mem,dummy,1); CHECK(d2r_dispatch_add_image(img)==0);
    CHECK(d2r_mem_map(mem,SCR,0x20000,D2R_PROT_READ|D2R_PROT_WRITE)==0);
    cpu.mem=mem;
}
static void real_start(void) {
    CHECK(d2r_winsock_set_mode(D2R_WINSOCK_REAL)==0);
    CHECK(d2r_register_winsock_adapters()==30);
    CHECK(C(115,0x202,SCR)==0);
}
static void addr(unsigned port) {
    unsigned char b[16]={2,0,(unsigned char)(port>>8),(unsigned char)port,127,0,0,1};
    put(ADDR,b,sizeof b); w32(LEN,16);
}
static void set(uint32_t p,uint32_t s) { w32(p,1); w32(p+4,s); }
static void timeout(unsigned sec,unsigned usec) { w32(TIMEOUT,sec); w32(TIMEOUT+4,usec); }
static void wait_read(uint32_t s) {
    set(READSET,s); timeout(5,0);
    CHECK(C(18,0xffffffffu,READSET,0,0,TIMEOUT)==1);
    CHECK(C(151,s,READSET)==1);
    CHECK(u32(TIMEOUT)==5 && !u32(TIMEOUT+4));
}
static uint32_t socket_tcp(void) { uint32_t s=C(23,2,1,6); CHECK(s!=BAD); return s; }
static void nb(uint32_t s,int enable) { w32(OPT,(uint32_t)enable); CHECK(C(10,s,0x8004667eu,OPT)==0); }
static unsigned port_of(uint32_t s) {
    w32(LEN,16); CHECK(C(6,s,ADDR,LEN)==0); CHECK(u32(LEN)==16);
    CHECK(d2r_load16(mem,ADDR,0)==2);
    return ((unsigned)d2r_load8(mem,ADDR+2,0)<<8)|d2r_load8(mem,ADDR+3,0);
}
static void receive_bytes(uint32_t s,uint32_t p,unsigned n) {
    unsigned used=0;
    while (used<n) { wait_read(s); uint32_t got=C(16,s,p+used,n-used,0); CHECK(got>0 && got<=n-used); used+=got; }
}
static void eq(uint32_t p,const char *text) { CHECK(!memcmp(d2r_mem_host_ptr(mem,p,(uint32_t)strlen(text)),text,strlen(text))); }
static void expect_error(uint32_t result,uint32_t error) { CHECK(result==BAD); CHECK(C0(111)==error); }

static void client(int pipefd) {
    unsigned port; CHECK(read(pipefd,&port,sizeof port)==sizeof port); close(pipefd);
    setup("WSOCK32.dll");
    CHECK(setenv("D2R_WINSOCK_MODE","real",1)==0);
    CHECK(d2r_winsock_set_mode(D2R_WINSOCK_FROM_ENV)==0);
    CHECK(d2r_register_winsock_adapters()==30); CHECK(C(115,0x101,SCR)==0);
    uint32_t s=socket_tcp(); nb(s,1); addr(port);
    uint32_t result=C(4,s,ADDR,16);
    CHECK(result==0 || (result==BAD && C0(111)==D2R_WSAEWOULDBLOCK));
    set(WRITESET,s); set(EXCEPTSET,s); timeout(5,0);
    CHECK(C(18,0,0,WRITESET,EXCEPTSET,TIMEOUT)==1);
    CHECK(u32(WRITESET)==1 && u32(EXCEPTSET)==0);
    w32(OPTLEN,4); CHECK(C(7,s,0xffff,0x1007,OPT,OPTLEN)==0 && u32(OPT)==0);
    put(BUF,"native-guest-client",19); CHECK(C(19,s,BUF,19,0)==19);
    receive_bytes(s,BUF2,17); eq(BUF2,"native-guest-host");
    CHECK(C(22,s,1)==0);
    expect_error(C(19,s,BUF,1,0),D2R_WSAESHUTDOWN);
    wait_read(s); CHECK(C(16,s,BUF,1,0)==0);
    CHECK(C(3,s)==0); CHECK(C0(116)==0);
    CHECK(d2r_winsock_get_stats().live_sockets==0);
    d2r_winsock_reset();
    puts("winsock_test: join process exchanged bytes through WSOCK32 ordinal thunks");
}
static void host(int pipefd) {
    setup("WS2_32.dll"); real_start();
    uint32_t listener=socket_tcp(); nb(listener,1);
    w32(OPT,1); CHECK(C(21,listener,0xffff,4,OPT,4)==0);
    addr(0); CHECK(C(2,listener,ADDR,16)==0); CHECK(C(13,listener,8)==0);
    unsigned port=port_of(listener);
    CHECK(port>0); CHECK(write(pipefd,&port,sizeof port)==sizeof port); close(pipefd);
    wait_read(listener); w32(LEN,16); uint32_t s=C(1,listener,ADDR,LEN);
    CHECK(s!=BAD && u32(LEN)==16); CHECK(d2r_load8(mem,ADDR+4,0)==127);
    receive_bytes(s,BUF2,19); eq(BUF2,"native-guest-client");
    expect_error(C(16,s,BUF2,1,0),D2R_WSAEWOULDBLOCK); /* inherited FIONBIO */
    put(BUF,"native-guest-host",17); CHECK(C(19,s,BUF,17,0)==17);
    wait_read(s); CHECK(C(16,s,BUF2,1,0)==0);
    w32(LEN,16); CHECK(C(5,s,ADDR,LEN)==0);
    CHECK(C(22,s,1)==0); CHECK(C(3,s)==0); CHECK(C(3,listener)==0);
    expect_error(C(3,s),D2R_WSAENOTSOCK);
    puts("winsock_test: host process exchanged bytes through WS2_32 ordinal thunks");
}
static void udp_and_abi(void) {
    CHECK(C(8,0x12345678)==0x78563412); CHECK(C(14,0x78563412)==0x12345678);
    CHECK(C(9,0x1234)==0x3412); CHECK(C(15,0x3412)==0x1234);
    put(BUF,"127.0.0.1",10); CHECK(C(11,BUF)==0x0100007f);
    eq(C(12,0x0100007f),"127.0.0.1");
    uint32_t he=C(52,BUF); CHECK(he);
    CHECK(d2r_load16(mem,he+8,0)==2 && d2r_load16(mem,he+10,0)==4);
    CHECK(u32(u32(he+4))==0); CHECK(u32(u32(u32(he+12)))==0x0100007f);
    CHECK(C(57,BUF,256)==0 && d2r_load8(mem,BUF,0));
    uint32_t r=C(23,2,2,17), s=C(23,2,2,17); CHECK(r!=BAD && s!=BAD); nb(r,1);
    addr(0); CHECK(C(2,r,ADDR,16)==0); unsigned port=port_of(r); addr(port);
    w32(OPT,1); CHECK(C(21,s,0xffff,32,OPT,4)==0);
    w32(OPTLEN,4); CHECK(C(7,s,0xffff,32,OPT,OPTLEN)==0 && u32(OPT)==1);
    put(BUF,"datagram",8); CHECK(C(20,s,BUF,8,0,ADDR,16)==8);
    wait_read(r); w32(OPT,0); CHECK(C(10,r,0x4004667fu,OPT)==0 && u32(OPT)==8);
    /* Invalid output must fail before consuming the queued datagram. */
    expect_error(C(17,r,0xfffffffcu,8,0,ADDR,LEN),D2R_WSAEFAULT);
    w32(LEN,16); CHECK(C(17,r,BUF2,8,2,ADDR,LEN)==8); eq(BUF2,"datagram");
    w32(LEN,16); CHECK(C(17,r,BUF2,8,0,ADDR,LEN)==8); eq(BUF2,"datagram");
    expect_error(C(16,r,BUF2,1,0),D2R_WSAEWOULDBLOCK);
    addr(port); CHECK(C(20,s,BUF,8,0,ADDR,16)==8); wait_read(r);
    expect_error(C(16,r,BUF2,2,0),D2R_WSAEMSGSIZE); eq(BUF2,"da");
    expect_error(C(16,r,BUF2,1,0),D2R_WSAEWOULDBLOCK);
    /* Zero-length datagrams are delivered and consumed. */
    CHECK(C(20,s,0,0,0,ADDR,16)==0); wait_read(r); CHECK(C(16,r,0,0,0)==0);
    CHECK(C(3,r)==0 && C(3,s)==0);
    puts("winsock_test: UDP, truncation, peek, guest hostent/sockaddr and endian layouts passed");
}
static void errors_options_config(void) {
    expect_error(C(23,23,1,0),D2R_WSAEAFNOSUPPORT);
    expect_error(C(23,2,3,0),D2R_WSAESOCKTNOSUPPORT);
    uint32_t s=socket_tcp();
    w32(OPT,1500); CHECK(C(21,s,0xffff,0x1006,OPT,4)==0);
    w32(OPTLEN,4); CHECK(C(7,s,0xffff,0x1006,OPT,OPTLEN)==0);
    CHECK(u32(OPT)>=1500 && u32(OPT)<1600 && u32(OPTLEN)==4);
    d2r_store16(mem,OPT,1,0); d2r_store16(mem,OPT+2,3,0);
    CHECK(C(21,s,0xffff,128,OPT,4)==0);
    w32(OPTLEN,4); CHECK(C(7,s,0xffff,128,OPT,OPTLEN)==0);
    CHECK(d2r_load16(mem,OPT,0)==1 && d2r_load16(mem,OPT+2,0)==3);
    w32(OPT,1); CHECK(C(21,s,6,1,OPT,4)==0);
    expect_error(C(21,s,0xffff,0xfeed,OPT,4),D2R_WSAENOPROTOOPT);
    expect_error(C(18,0,0,0,0,0),D2R_WSAEINVAL);
    set(READSET,s); timeout(0,1000000);
    expect_error(C(18,0,READSET,0,0,TIMEOUT),D2R_WSAEINVAL); CHECK(u32(READSET)==1);
    timeout(0,0); w32(READSET,65);
    expect_error(C(18,0,READSET,0,0,TIMEOUT),D2R_WSAEINVAL);
    set(READSET,0x1234); expect_error(C(18,0,READSET,0,0,TIMEOUT),D2R_WSAENOTSOCK);
    expect_error(C(10,s,0x8004667e,0xfffffffcu),D2R_WSAEFAULT);
    CHECK(C(3,s)==0);
    CHECK(d2r_winsock_error_from_errno(ECONNREFUSED)==10061);
    CHECK(d2r_winsock_error_from_errno(EINPROGRESS)==10036);
    CHECK(d2r_winsock_error_from_errno(EAGAIN)==10035);
    CHECK(C(115,0x109,SCR)==0 && d2r_load16(mem,SCR,0)==0x202);
    CHECK(C0(116)==0 && d2r_winsock_get_stats().startup_depth==1);
    CHECK(C(115,0,SCR)==10092);
    C(112,0xabc); CHECK(C(115,0x202,0)==10014 && C0(111)==0xabc);
    CHECK(d2r_winsock_set_mode(D2R_WINSOCK_OFFLINE)==-1);
    /* Hold an unlistened bound socket: connect refusal cannot race port reuse. */
    s=socket_tcp(); addr(0); CHECK(C(2,s,ADDR,16)==0); unsigned port=port_of(s);
    uint32_t candidate=socket_tcp(); nb(candidate,1); addr(port);
    uint32_t rc=C(4,candidate,ADDR,16); CHECK(rc==BAD);
    CHECK(C0(111)==10035 || C0(111)==10061);
    if (C0(111)==10035) {
        set(WRITESET,candidate); set(EXCEPTSET,candidate); timeout(5,0);
        CHECK(C(18,0,0,WRITESET,EXCEPTSET,TIMEOUT)==1);
        CHECK(u32(WRITESET)==0 && u32(EXCEPTSET)==1);
        w32(OPTLEN,4); CHECK(C(7,candidate,0xffff,0x1007,OPT,OPTLEN)==0 && u32(OPT)==10061);
    }
    CHECK(C(3,candidate)==0 && C(3,s)==0);
    puts("winsock_test: nonblocking refusal/exceptfds, errors, options and startup nesting passed");
}
static void local_pair(uint32_t *server,uint32_t *client_socket) {
    uint32_t listener=socket_tcp(); addr(0); CHECK(C(2,listener,ADDR,16)==0);
    CHECK(C(13,listener,4)==0); unsigned port=port_of(listener);
    *client_socket=socket_tcp(); addr(port); CHECK(C(4,*client_socket,ADDR,16)==0);
    *server=C(1,listener,0,0); CHECK(*server!=BAD); CHECK(C(3,listener)==0);
}
/* Permission regressions execute against the fixed adapter. Scratch pages
 * are separate from stack/ABI fixtures; no mapping changes race an I/O call. */
#define PERM 0x30000000u
#define RW (D2R_PROT_READ | D2R_PROT_WRITE)
static void permission_outputs(void) {
    CHECK(d2r_mem_map(mem,PERM,0x4000,RW)==0);
    put(PERM,"keep",4); w32(PERM+0x1000,16);
    CHECK(d2r_mem_protect(mem,PERM+0x1000,0x1000,D2R_PROT_READ)==0);
    CHECK(d2r_mem_protect(mem,PERM+0x2000,0x1000,D2R_PROT_EXEC)==0);
    CHECK(d2r_mem_protect(mem,PERM+0x3000,0x1000,D2R_PROT_WRITE)==0);
    uint32_t server, peer; local_pair(&server,&peer); nb(server,1);
    const uint32_t bad_dest[]={PERM+0x1000,PERM+0xffe,PERM+0x2000,
                               PERM+0x4000,0xfffffffdu,0};
    for (unsigned i=0;i<sizeof bad_dest/sizeof bad_dest[0];++i) {
        put(BUF,"keep",4); put(PERM+0xffe,"XY",2);
        CHECK(C(19,peer,BUF,4,0)==4); wait_read(server);
        expect_error(C(16,server,bad_dest[i],4,0),D2R_WSAEFAULT);
        eq(PERM+0xffe,"XY");
        receive_bytes(server,BUF2,4); eq(BUF2,"keep");
        expect_error(C(16,server,BUF2,1,0),D2R_WSAEWOULDBLOCK);
    }
    /* READ is sufficient for send; WRITE is sufficient for receive. */
    CHECK(C(19,peer,PERM+0x1000,4,0)==4); wait_read(server);
    CHECK(C(16,server,PERM+0x3000,4,0)==4);
    CHECK(d2r_mem_protect(mem,PERM+0x3000,0x1000,RW)==0);
    CHECK(u32(PERM+0x3000)==16);
    CHECK(d2r_mem_protect(mem,PERM+0x3000,0x1000,D2R_PROT_WRITE)==0);
    expect_error(C(19,peer,PERM+0x3000,4,0),D2R_WSAEFAULT);
    expect_error(C(16,server,BUF2,1,0),D2R_WSAEWOULDBLOCK);

    uint32_t before=d2r_winsock_get_stats().startup_depth;
    C(112,0xabc);
    CHECK(C(115,0x202,PERM+0x1000)==D2R_WSAEFAULT && C0(111)==0xabc);
    CHECK(d2r_winsock_get_stats().startup_depth==before);
    CHECK(C(115,0x202,PERM+0x3000)==0); CHECK(C0(116)==0);
    expect_error(C(10,server,D2R_WSA_FIONREAD,PERM+0x1000),D2R_WSAEFAULT);
    CHECK(C(10,server,D2R_WSA_FIONREAD,PERM+0x3000)==0);
    expect_error(C(57,PERM+0x1000,256),D2R_WSAEFAULT);
    CHECK(C(57,PERM+0x3000,256)==0);
    w32(LEN,16);
    expect_error(C(6,server,PERM+0x1000,LEN),D2R_WSAEFAULT);
    expect_error(C(5,server,ADDR,PERM+0x1000),D2R_WSAEFAULT);
    expect_error(C(5,server,ADDR,PERM+0x3000),D2R_WSAEFAULT);
    CHECK(C(6,server,PERM+0x3000,LEN)==0 && u32(LEN)==16);
    w32(OPTLEN,4);
    expect_error(C(7,server,0xffff,0x1008,PERM+0x1000,OPTLEN),D2R_WSAEFAULT);
    expect_error(C(7,server,0xffff,0x1008,OPT,PERM+0x1000),D2R_WSAEFAULT);
    expect_error(C(7,server,0xffff,0x1008,OPT,PERM+0x3000),D2R_WSAEFAULT);
    CHECK(C(7,server,0xffff,0x1008,PERM+0x3000,OPTLEN)==0);
    set(PERM,server); timeout(0,0);
    CHECK(d2r_mem_protect(mem,PERM,0x1000,D2R_PROT_READ)==0);
    expect_error(C(18,0,PERM,0,0,TIMEOUT),D2R_WSAEFAULT);
    CHECK(u32(PERM)==1 && u32(PERM+4)==server);
    CHECK(d2r_mem_protect(mem,PERM,0x1000,RW)==0);
    CHECK(d2r_mem_protect(mem,PERM+0x1000,0x1000,RW)==0);
    set(PERM+0xffc,server);
    CHECK(d2r_mem_protect(mem,PERM+0x1000,0x1000,D2R_PROT_READ)==0);
    expect_error(C(18,0,PERM+0xffc,0,0,TIMEOUT),D2R_WSAEFAULT);
    CHECK(u32(PERM+0xffc)==1);
    CHECK(C(3,server)==0 && C(3,peer)==0);

    /* Rejected accept must leave the connection available for valid accept. */
    uint32_t listener=socket_tcp(); addr(0); CHECK(C(2,listener,ADDR,16)==0);
    CHECK(C(13,listener,4)==0); unsigned port=port_of(listener); nb(listener,1);
    peer=socket_tcp(); addr(port); CHECK(C(4,peer,ADDR,16)==0); wait_read(listener);
    w32(LEN,16);
    expect_error(C(1,listener,PERM+0x1000,LEN),D2R_WSAEFAULT);
    server=C(1,listener,ADDR,LEN); CHECK(server!=BAD);
    CHECK(C(3,server)==0 && C(3,peer)==0 && C(3,listener)==0);

    uint32_t r=C(23,2,2,17), sender=C(23,2,2,17); CHECK(r!=BAD && sender!=BAD);
    nb(r,1); addr(0); CHECK(C(2,r,ADDR,16)==0); port=port_of(r);
    const uint32_t bad_addr[]={PERM+0x1000,PERM+0xff8,ADDR,ADDR};
    const uint32_t bad_len[]={LEN,LEN,PERM+0x1000,PERM+0x3000};
    for (unsigned i=0;i<4;++i) {
        addr(port); put(BUF,"keep",4); CHECK(C(20,sender,BUF,4,0,ADDR,16)==4);
        wait_read(r); put(BUF2,"safe",4);
        expect_error(C(17,r,BUF2,4,0,bad_addr[i],bad_len[i]),D2R_WSAEFAULT);
        eq(BUF2,"safe");
        w32(LEN,16); CHECK(C(17,r,BUF2,4,0,ADDR,LEN)==4); eq(BUF2,"keep");
        expect_error(C(16,r,BUF2,1,0),D2R_WSAEWOULDBLOCK);
    }
    /* NULL optional sockaddr ignores even an invalid length pointer. */
    addr(port); CHECK(C(20,sender,0,0,0,ADDR,16)==0); wait_read(r);
    CHECK(C(17,r,0,0,0,0,0xffffffffu)==0);
    CHECK(C(3,r)==0 && C(3,sender)==0);
    CHECK(d2r_mem_unmap(mem,PERM,0x4000)==0);
    puts("winsock_test: permission preflight, non-consuming TCP/UDP receive, accept and write-only outputs passed");
}
static void iocp_bridge(void) {
    uint32_t server, peer; local_pair(&server,&peer);
    uint32_t port=d2r_CreateIoCompletionPort(BAD,0,0,0); CHECK(port);
    CHECK(d2r_CreateIoCompletionPort(server,port,0xcafe,0)==port);
    uint32_t ov=SCR+0x3000, bytes=0,key=0,completed=0;
    for (unsigned i=0;i<20;i+=4) w32(ov+i,0);
    CHECK(d2r_overlapped_start(mem,server,0,BUF2,4,ov)==997);
    put(BUF,"iocp",4); CHECK(C(19,peer,BUF,4,0)==4);
    CHECK(d2r_GetQueuedCompletionStatus(port,&bytes,&key,&completed,5000)==1);
    CHECK(bytes==4 && key==0xcafe && completed==ov && u32(ov+4)==4); eq(BUF2,"iocp");
    CHECK(d2r_overlapped_start(mem,server,1,BUF,4,ov)==997);
    CHECK(d2r_GetQueuedCompletionStatus(port,&bytes,&key,&completed,5000)==1 && bytes==4);
    receive_bytes(peer,BUF2,4); eq(BUF2,"iocp");
    CHECK(d2r_overlapped_start(mem,server,0,BUF2,4,ov)==997);
    CHECK(C(3,server)==0);
    CHECK(d2r_GetQueuedCompletionStatus(port,&bytes,&key,&completed,5000)==0);
    CHECK(d2r_GetLastError()==995 && completed==ov && key==0xcafe);
    CHECK(d2r_overlapped_pending()==0); CHECK(C(3,peer)==0);
    d2r_iocp_reset();
    puts("winsock_test: overlapped socket read/write, IOCP completion and close cancellation passed");
}
typedef struct worker_arg { unsigned id; uint32_t name_addr, ntoa_addr; } worker_arg;
static void *worker(void *ptr) {
    worker_arg *a=ptr; stack=SCR+0x11000+a->id*0x1000; cpu.mem=mem;
    uint32_t p=SCR+0x15000+a->id*0x1000;
    put(p,"127.0.0.1",10);
    a->name_addr=C(52,p); CHECK(a->name_addr);
    a->ntoa_addr=C(12,0x0100007f); CHECK(a->ntoa_addr);
    for (unsigned i=0;i<100;++i) {
        C(112,0xbeef0000+a->id);
        uint32_t s=C(23,2,2,17); CHECK(s!=BAD);
        CHECK(C0(111)==0xbeef0000+a->id); CHECK(C(3,s)==0);
    }
    return NULL;
}
static void threads(void) {
    pthread_t a,b; worker_arg wa={0,0,0},wb={1,0,0};
    CHECK(pthread_create(&a,NULL,worker,&wa)==0); CHECK(pthread_create(&b,NULL,worker,&wb)==0);
    CHECK(pthread_join(a,NULL)==0 && pthread_join(b,NULL)==0);
    CHECK(wa.name_addr!=wb.name_addr && wa.ntoa_addr!=wb.ntoa_addr);
    CHECK(d2r_winsock_get_stats().live_sockets==0);
    puts("winsock_test: concurrent socket lifetimes, TLS resolver buffers and WSA errors passed");
}
static _Atomic int blocked_entered;
static uint32_t blocked_socket;
static void *blocked_receive(void *unused) {
    (void)unused; cpu.mem=mem; stack=SCR+0x18000;
    atomic_store(&blocked_entered,1);
    uint32_t result=C(16,blocked_socket,SCR+0x19000,1,0);
    CHECK(result==0 || (result==BAD && (C0(111)==D2R_WSAENOTSOCK || C0(111)==D2R_WSAESHUTDOWN)));
    return NULL;
}
static void timeout_and_close(void) {
    uint32_t r=C(23,2,2,17); CHECK(r!=BAD); addr(0); CHECK(C(2,r,ADDR,16)==0);
    w32(OPT,30); CHECK(C(21,r,0xffff,0x1006,OPT,4)==0);
    put(BUF2,"unchanged",9); expect_error(C(16,r,BUF2,9,0),D2R_WSAETIMEDOUT); eq(BUF2,"unchanged");
    set(READSET,r); timeout(0,20000); CHECK(C(18,0,READSET,0,0,TIMEOUT)==0);
    CHECK(u32(READSET)==0 && u32(TIMEOUT+4)==20000); CHECK(C(3,r)==0);
    uint32_t peer; local_pair(&blocked_socket,&peer);
    pthread_t thread; atomic_store(&blocked_entered,0);
    CHECK(pthread_create(&thread,NULL,blocked_receive,NULL)==0);
    struct timespec brief={0,1000000}, settle={0,30000000};
    while (!atomic_load(&blocked_entered)) nanosleep(&brief,NULL);
    nanosleep(&settle,NULL); CHECK(C(3,blocked_socket)==0);
    CHECK(pthread_join(thread,NULL)==0); CHECK(C(3,peer)==0);
    puts("winsock_test: blocking timeout and concurrent close wakeup passed");
}
static void cleanup_order(void) {
    /* Empty connected peers: no data/EOF may legitimately finish these reads.
     * local_pair allocates peer before server; cleanup visits that slot first.
     * Interleave submissions to verify FIFO within each cancelled handle too.
     * This is our native cleanup order, not a Windows cross-socket guarantee. */
    for (unsigned reset=0; reset<2; ++reset) for (unsigned run=0; run<32; ++run) {
        uint32_t server,peer; local_pair(&server,&peer);
        uint32_t port=d2r_CreateIoCompletionPort(BAD,0,0,0); CHECK(port);
        CHECK(d2r_CreateIoCompletionPort(peer,port,0xface,0)==port);
        CHECK(d2r_CreateIoCompletionPort(server,port,0xcafe,0)==port);
        const uint32_t handles[]={server,peer,server,peer};
        const unsigned order[]={1,3,0,2};
        uint32_t ov=SCR+0x3000;
        for (unsigned i=0;i<4;++i) {
            for (unsigned j=0;j<20;j+=4) w32(ov+32*i+j,0);
            CHECK(d2r_overlapped_start(mem,handles[i],0,BUF2+16*i,4,ov+32*i)==997);
        }
        CHECK(d2r_overlapped_pending()==4);
        /* A non-final cleanup must leave every socket and operation alive. */
        CHECK(C(115,0x202,SCR)==0); CHECK(C0(116)==0);
        CHECK(d2r_overlapped_pending()==4 && d2r_winsock_get_stats().live_sockets==2);
        if (reset) d2r_winsock_reset(); else CHECK(C0(116)==0);
        CHECK(d2r_winsock_get_stats().live_sockets==0);
        CHECK(d2r_winsock_get_stats().startup_depth==0 && d2r_overlapped_pending()==0);
        for (unsigned i=0;i<4;++i) {
            uint32_t bytes=99,key=0,completed=0,expected_ov=ov+32*order[i];
            CHECK(d2r_GetQueuedCompletionStatus(port,&bytes,&key,&completed,0)==0);
            CHECK(d2r_GetLastError()==995 && bytes==0 && completed==expected_ov);
            CHECK(key==(i<2 ? 0xfaceu : 0xcafeu));
            CHECK(u32(expected_ov)==D2R_STATUS_CANCELLED && u32(expected_ov+4)==0);
        }
        uint32_t bytes=99,key=0,completed=99;
        CHECK(d2r_GetQueuedCompletionStatus(port,&bytes,&key,&completed,0)==0);
        CHECK(d2r_GetLastError()==258 && completed==0); /* no duplicate completions */
        d2r_iocp_reset();
        if (reset) CHECK(d2r_register_winsock()==30);
        CHECK(C(115,0x202,SCR)==0);
        expect_error(C(3,peer),D2R_WSAENOTSOCK);
        expect_error(C(3,server),D2R_WSAENOTSOCK);
    }
    puts("winsock_test: 64 cleanup/reset rounds, 256 ordered cancellations, no EOF/duplicates passed");
}

static void peer_disconnect(void) {
    /* Keep SIGPIPE at its default disposition: either native send path must
     * report an error without killing this process after a peer disconnect. */
    CHECK(signal(SIGPIPE,SIG_DFL)!=SIG_ERR);
    uint32_t server,peer; local_pair(&server,&peer);
    d2r_store16(mem,OPT,1,0); d2r_store16(mem,OPT+2,0,0);
    CHECK(C(21,server,0xffff,128,OPT,4)==0); CHECK(C(3,server)==0);
    wait_read(peer); uint32_t got=C(16,peer,BUF2,1,0);
    CHECK(got==0 || (got==BAD && C0(111)==D2R_WSAECONNRESET));
    put(BUF,"x",1); uint32_t sent=1; struct timespec pause={0,10000000};
    for (unsigned i=0;i<50 && sent!=BAD;++i) { sent=C(19,peer,BUF,1,0); if (sent!=BAD) nanosleep(&pause,NULL); }
    CHECK(sent==BAD && (C0(111)==D2R_WSAECONNRESET || C0(111)==D2R_WSAENOTCONN));
    uint32_t port=d2r_CreateIoCompletionPort(BAD,0,0,0); CHECK(port);
    CHECK(d2r_CreateIoCompletionPort(peer,port,0xdead,0)==port);
    uint32_t ov=SCR+0x3000,bytes=0,key=0,completed=0;
    CHECK(d2r_overlapped_start(mem,peer,1,BUF,1,ov)==997);
    CHECK(d2r_GetQueuedCompletionStatus(port,&bytes,&key,&completed,5000)==0);
    CHECK(d2r_GetLastError()==64 && completed==ov && key==0xdead);
    CHECK(C(3,peer)==0); d2r_iocp_reset();
    puts("winsock_test: peer disconnect returns direct/overlapped errors without SIGPIPE");
}
static void select_read_and_except(void) {
    uint32_t server, peer;
    local_pair(&server, &peer);
    put(BUF, "bnet", 4);
    CHECK(C(19, server, BUF, 4, 0) == 4);
    set(READSET, peer);
    set(EXCEPTSET, peer);
    timeout(0, 100000);
    CHECK(C(18, 0, READSET, 0, EXCEPTSET, TIMEOUT) == 1);
    CHECK(u32(READSET) == 1 && C(151, peer, READSET) == 1);
    CHECK(u32(EXCEPTSET) == 0);
    receive_bytes(peer, BUF2, 4);
    eq(BUF2, "bnet");
    CHECK(C(3, server) == 0 && C(3, peer) == 0);
    puts("winsock_test: select with same socket in readfds and exceptfds passed");
}
static void ios_bnet_regressions(void) {
    /* 1-byte BOOL setsockopt (SO_REUSEADDR / TCP_NODELAY): non-zero -> 1, zero -> 0. */
    uint32_t s = socket_tcp();
    d2r_store8(mem, OPT, 0xffu, 0);
    CHECK(C(21, s, 0xffffu, 4, OPT, 1) == 0);
    w32(OPTLEN, 4); w32(OPT, 99);
    CHECK(C(7, s, 0xffffu, 4, OPT, OPTLEN) == 0 && u32(OPT) != 0);
    d2r_store8(mem, OPT, 0u, 0);
    CHECK(C(21, s, 0xffffu, 4, OPT, 1) == 0);
    w32(OPTLEN, 4); w32(OPT, 99);
    CHECK(C(7, s, 0xffffu, 4, OPT, OPTLEN) == 0 && u32(OPT) == 0);
    d2r_store8(mem, OPT, 2u, 0);
    CHECK(C(21, s, 6, 1, OPT, 1) == 0);
    w32(OPTLEN, 4); w32(OPT, 99);
    CHECK(C(7, s, 6, 1, OPT, OPTLEN) == 0 && u32(OPT) != 0);
    CHECK(C(3, s) == 0);

    /* gethostbyname(NULL) behaves like gethostbyname("") and returns local interface addresses. */
    uint32_t he = C(52, 0);
    CHECK(he != 0);
    CHECK(d2r_load16(mem, he + 8, 0) == 2 && d2r_load16(mem, he + 10, 0) == 4);
    CHECK(u32(u32(he + 12)) != 0);

    /* select() with writefds-only on a peer-reset loopback socket returns ready immediately
     * instead of spinning inside poll() until timeout. */
    uint32_t server, peer;
    local_pair(&server, &peer);
    d2r_store16(mem, OPT, 1, 0); d2r_store16(mem, OPT + 2, 0, 0);
    CHECK(C(21, server, 0xffffu, 128, OPT, 4) == 0);
    CHECK(C(3, server) == 0);
    struct timespec brief = {0, 20000000};
    nanosleep(&brief, NULL);
    set(WRITESET, peer);
    timeout(1, 0);
    CHECK(C(18, 0, 0, WRITESET, 0, TIMEOUT) == 1);
    CHECK(u32(WRITESET) == 1 && C(151, peer, WRITESET) == 1);
    CHECK(C(3, peer) == 0);
    puts("winsock_test: 1-byte BOOL setsockopt, gethostbyname(NULL), writefds reset non-spin passed");
}
static void modes_cleanup(void) {
    uint32_t s=socket_tcp(); CHECK(C0(116)==0);
    CHECK(d2r_winsock_get_stats().live_sockets==0);
    expect_error(C(23,2,1,0),10093);
    CHECK(C(115,0x202,SCR)==0);
    expect_error(C(3,s),10038); uint32_t newer=socket_tcp(); CHECK(newer!=s);
    CHECK(C0(116)==0 && d2r_winsock_get_stats().live_sockets==0);
    d2r_winsock_reset(); d2r_shim_reset();
    CHECK(setenv("D2R_WINSOCK_MODE","invalid",1)==0);
    CHECK(d2r_winsock_set_mode(D2R_WINSOCK_FROM_ENV)==0);
    CHECK(d2r_register_winsock_adapters()==-1);
    CHECK(unsetenv("D2R_WINSOCK_MODE")==0);
    CHECK(d2r_register_winsock_adapters()==30);
    expect_error(C(23,2,1,0),10093); CHECK(C(115,0x202,SCR)==0);
    expect_error(C(23,2,1,0),10050); expect_error(C(20,1,BUF,1,0,ADDR,16),10050);
    CHECK(C0(116)==0);
    CHECK(setenv("D2R_WINSOCK_MODE","offline",1)==0);
    CHECK(d2r_winsock_set_mode(D2R_WINSOCK_REAL)==0);
    CHECK(d2r_register_winsock_adapters()==30); CHECK(C(115,0x202,SCR)==0);
    s=socket_tcp(); CHECK(C(3,s)==0); CHECK(C0(116)==0);
    d2r_winsock_reset();
    puts("winsock_test: cleanup closes live sockets; offline default/env/API precedence passed");
}
/* Exercise the host's quiescent restart contract with a fresh guest arena.
 * Deliberately bind/cache offline imports before the final native registrar. */
static void session_restart(void) {
    for (unsigned run=0; run<2; ++run) {
        setup(run ? "WSOCK32.dll" : "WS2_32.dll");
        CHECK(d2r_winsock_get_stats().startup_depth==0);
        CHECK(d2r_winsock_get_stats().live_sockets==0);
        CHECK(d2r_winsock_set_mode(D2R_WINSOCK_OFFLINE)==0);
        CHECK(d2r_register_winsock()==30);
        CHECK(C(115,0x101,SCR)==0);
        expect_error(C(23,2,1,0),10050);
        CHECK(d2r_register_winsock()==-1);
        CHECK(C0(116)==0);
        CHECK(d2r_register_socket_stubs()==24);
        CHECK(d2r_winsock_set_mode(D2R_WINSOCK_REAL)==0);
        CHECK(d2r_register_winsock()==30);
        CHECK(C(115,0x101,SCR)==0);
        CHECK(d2r_register_winsock()==-1);
        iocp_bridge();
        (void)socket_tcp(); /* Reset must reclaim this unclosed socket. */
        d2r_winsock_reset();
        CHECK(d2r_winsock_get_stats().startup_depth==0);
        CHECK(d2r_winsock_get_stats().live_sockets==0);
        CHECK(d2r_overlapped_pending()==0);
        d2r_iocp_reset();
        d2r_registry_reset();
        d2r_dispatch_remove_image(img); d2r_pe_destroy(img);
        d2r_dispatch_init(NULL,NULL,0); cpu.mem=NULL;
        CHECK(d2r_mem_destroy(mem)==0); mem=NULL;
    }
    puts("winsock_test: two fresh-arena restarts, offline/native rebinding and IOCP resolver registration passed");
}
int main(void) {
    alarm(45);
    int ready_pipe[2]; CHECK(pipe(ready_pipe)==0);
    fflush(NULL); pid_t child=fork(); CHECK(child>=0);
    if (!child) { close(ready_pipe[1]); client(ready_pipe[0]); return 0; }
    close(ready_pipe[0]); host(ready_pipe[1]);
    int status=0; CHECK(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
    udp_and_abi(); errors_options_config(); permission_outputs(); iocp_bridge(); threads(); timeout_and_close(); cleanup_order(); peer_disconnect(); select_read_and_except(); ios_bnet_regressions(); modes_cleanup();
    d2r_registry_reset(); d2r_dispatch_remove_image(img); d2r_pe_destroy(img);
    d2r_dispatch_init(NULL,NULL,0); cpu.mem=NULL; CHECK(d2r_mem_destroy(mem)==0);
    session_restart();
    puts("winsock_test: all checks passed (two processes, 30 ordinals, exact guest stdcall frames)");
    return 0;
}
