/* Synthetic/property tests; optional private-image differential mode.
 * No game bytes or translated implementation are embedded in this file. */
#include "d2r/crt_native.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef D2R_CRT_LIFTED_TEST
#include "d2r/dispatch.h"
#include "d2r/teb.h"
extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
static _Thread_local d2r_teb *test_teb;
d2r_teb *d2r_teb_current(void) { return test_teb; }
d2r_teb *d2r_teb_install(d2r_teb *t) { d2r_teb *old = test_teb; test_teb = t; return old; }
static uint32_t tls_thunk;
static uint32_t tls_get(d2r_cpu *c, const uint32_t *a) {
    (void)c; return a[0] == 0 ? tls_thunk : 0x1000e000u;
}
static uint32_t zero_shim(d2r_cpu *c, const uint32_t *a) { (void)c; (void)a; return 0; }
#endif
#define HEAP 0x10000000u
#define HEAP_SIZE 0x10000u
#define STACK 0x00208000u
#define SENTINEL 0xffffff00u
#define A (HEAP + 0x1000u)
#define B (HEAP + 0x3000u)
#define D (HEAP + 0x5000u)
#define FMT (HEAP + 0x8000u)
#define VA (HEAP + 0xa000u)
#define CMP 0xe0000000u
static d2r_memory *mem;
static d2r_cpu cpu;
static uint32_t checks, equivalent, callbacks, callback_at[64];
static uint32_t rng_state = 0x92c05719u;
static uint32_t random32(void) {
    rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5;
    return rng_state;
}
static uint32_t getreg(const d2r_cpu *c, uint32_t r) { return (uint32_t)d2r_le_get(c->reg + r, 4); }
static void setreg(d2r_cpu *c, uint32_t r, uint32_t v) { d2r_le_put(c->reg + r, 4, v); }
static void bytes(uint32_t p, const void *s, uint32_t n) {
    for (uint32_t i = 0; i < n; ++i) d2r_store8(mem, p + i, ((const uint8_t *)s)[i], 0);
}
static void string_at(uint32_t p, const char *s) { bytes(p, s, (uint32_t)strlen(s) + 1); }
static void fresh(const uint32_t *args, uint32_t n) {
    memset(&cpu, 0, sizeof cpu); cpu.mem = mem;
    setreg(&cpu, D2R_REG_ESP, STACK);
    setreg(&cpu, D2R_REG_EIP, 0x12345678);
    setreg(&cpu, D2R_REG_EBX, 0x81234567); setreg(&cpu, D2R_REG_EBP, 0x92345678);
    setreg(&cpu, D2R_REG_ESI, 0xa3456789); setreg(&cpu, D2R_REG_EDI, 0xb456789a);
    d2r_store32(mem, STACK, SENTINEL, 0);
    for (uint32_t i = 0; i < n; ++i) d2r_store32(mem, STACK + 4 + i * 4, args[i], 0);
    callbacks = 0;
}
static void abi(void) {
    assert(getreg(&cpu, D2R_REG_ESP) == STACK + 4);
    assert(getreg(&cpu, D2R_REG_EIP) == SENTINEL);
    assert(getreg(&cpu, D2R_REG_EBX) == 0x81234567);
    assert(getreg(&cpu, D2R_REG_EBP) == 0x92345678);
    assert(getreg(&cpu, D2R_REG_ESI) == 0xa3456789);
    assert(getreg(&cpu, D2R_REG_EDI) == 0xb456789a);
    assert(getreg(&cpu, D2R_REG_DF) % 256 == 0);
}
static uint32_t comparator(d2r_cpu *c, uint32_t target, const uint32_t *a, uint32_t n) {
    assert(target == CMP && n == 2 && callbacks < 64);
    callback_at[callbacks++] = a[1];
    int32_t x = (int32_t)d2r_load32(c->mem, a[0], 0), y = (int32_t)d2r_load32(c->mem, a[1], 0);
    return x < y ? UINT32_MAX : x > y ? 1 : 0;
}
static const d2r_crt_services svc = {comparator};
#ifdef D2R_CRT_LIFTED_TEST
static void comparator_entry(d2r_cpu *c) {
    uint32_t esp = getreg(c, D2R_REG_ESP);
    uint32_t args[2] = {d2r_load32(mem, esp + 4, 0), d2r_load32(mem, esp + 8, 0)};
    setreg(c, D2R_REG_EAX, comparator(c, CMP, args, 2));
    setreg(c, D2R_REG_EIP, d2r_load32(mem, esp, 0)); setreg(c, D2R_REG_ESP, esp + 4);
}
#endif
static uint32_t run(d2r_crt_op op, const uint32_t *args, uint32_t nargs) {
#ifdef D2R_CRT_LIFTED_TEST
    static uint8_t before[HEAP_SIZE], expected[HEAP_SIZE];
    uint8_t *heap = d2r_mem_host_ptr(mem, HEAP, HEAP_SIZE);
    memcpy(before, heap, HEAP_SIZE);
#endif
    fresh(args, nargs);
    int handled = d2r_crt_native_call(&cpu, op, &svc);
    if (!handled) { fprintf(stderr, "unexpected fallback op=%u case=%u\n", op, checks); abort(); }
    uint32_t ret = getreg(&cpu, D2R_REG_EAX);
    abi(); ++checks;
#ifdef D2R_CRT_LIFTED_TEST
    uint32_t count; const d2r_crt_override *table = d2r_crt_native_overrides(&count);
    for (uint32_t t = 0; t < count; ++t) {
        if (table[t].operation != op) continue;
        memcpy(expected, heap, HEAP_SIZE);
        uint32_t cb_count = callbacks, cb[64]; memcpy(cb, callback_at, sizeof cb);
        memcpy(heap, before, HEAP_SIZE); fresh(args, nargs);
        setreg(&cpu, D2R_REG_EIP, table[t].address);
        d2r_dispatch(&cpu, table[t].address, table[t].address);
        if (getreg(&cpu, D2R_REG_EAX) != ret || memcmp(expected, heap, HEAP_SIZE) ||
            cb_count != callbacks || memcmp(cb, callback_at, cb_count * sizeof *cb)) {
            fprintf(stderr, "DIFF %s case=%u native=%08x lifted=%08x callbacks=%u/%u\n",
                    table[t].name, checks, ret, getreg(&cpu, D2R_REG_EAX), cb_count, callbacks);
            for (uint32_t i = 0; i < HEAP_SIZE; ++i) if (expected[i] != heap[i]) {
                fprintf(stderr, "byte %08x native=%02x lifted=%02x\n", HEAP+i, expected[i], heap[i]); break;
            }
            abort();
        }
        abi(); ++equivalent;
        /* Restore native result before checking another alias. */
        memcpy(heap, expected, HEAP_SIZE);
    }
#endif
    return ret;
}
static void fallback(d2r_crt_op op, const uint32_t *args, uint32_t n) {
    uint8_t *heap = d2r_mem_host_ptr(mem, HEAP, HEAP_SIZE), before[HEAP_SIZE];
    memcpy(before, heap, sizeof before); fresh(args, n); d2r_cpu saved = cpu;
    assert(!d2r_crt_native_call(&cpu, op, &svc));
    assert(!memcmp(cpu.reg, saved.reg, sizeof cpu.reg));
    assert(!memcmp(before, heap, sizeof before)); ++checks;
}
static void test_memory(void) {
    uint8_t seed[1024], expected[1024];
    for (uint32_t i = 0; i < sizeof seed; ++i) seed[i] = (uint8_t)random32();
    for (uint32_t n = 0; n <= 257; ++n) for (uint32_t align = 0; align < 8; ++align) {
        bytes(A, seed, sizeof seed); memcpy(expected, seed, sizeof seed);
        uint32_t args[3] = {A + align, random32(), n};
        memset(expected + align, (int)(args[1] & 255), n);
        assert(run(D2R_CRT_MEMSET, args, 3) == args[0]);
        assert(!memcmp(expected, d2r_mem_host_ptr(mem, A, sizeof seed), sizeof seed));
        for (int delta = -9; delta <= 9; delta += 3) {
            bytes(A, seed, sizeof seed); memcpy(expected, seed, sizeof seed);
            args[0] = A + 128 + align + (uint32_t)delta; args[1] = A + 128 + align;
            memmove(expected + 128 + align + delta, expected + 128 + align, n);
            assert(run(D2R_CRT_MEMCPY, args, 3) == args[0]);
            assert(!memcmp(expected, d2r_mem_host_ptr(mem, A, sizeof seed), sizeof seed));
            bytes(A, seed, sizeof seed);
            assert(run(D2R_CRT_MEMMOVE, args, 3) == args[0]);
            assert(!memcmp(expected, d2r_mem_host_ptr(mem, A, sizeof seed), sizeof seed));
        }
    }
    uint32_t empty[3] = {0, 0, 0};
    assert(run(D2R_CRT_MEMCPY, empty, 3) == 0);
    assert(run(D2R_CRT_MEMSET, empty, 3) == 0);
}
static void test_strings(void) {
    char s[128], t[128];
    for (uint32_t k = 0; k < 1800; ++k) {
        uint32_t len = k % 100, n = random32() % 110;
        for (uint32_t i = 0; i < len; ++i) s[i] = (char)(1 + random32() % 255);
        s[len] = 0; memcpy(t, s, len + 1);
        if (len && (k & 1)) t[random32() % len] = (char)(1 + random32() % 255);
        bytes(A, s, len + 1); bytes(B, t, len + 1);
        uint32_t args[3] = {A, B, n};
        assert(run(D2R_CRT_STRLEN, args, 1) == len);
        uint32_t bounded[2] = {A, n};
        assert(run(D2R_CRT_STRNLEN, bounded, 2) == (len < n ? len : n));
        int cmp = strcmp(s, t);
        assert((int32_t)run(D2R_CRT_STRCMP, args, 2) == (cmp > 0 ? 1 : cmp < 0 ? -1 : 0));
        cmp = strncmp(s, t, n);
        int32_t got = (int32_t)run(D2R_CRT_STRNCMP, args, 3);
        assert((got < 0) == (cmp < 0) && (got > 0) == (cmp > 0));
        uint32_t copy[3] = {D, A, n};
        run(D2R_CRT_STRNCPY, copy, 3);
        for (uint32_t i = 0; i < n; ++i) assert(d2r_load8(mem, D + i, 0) == (i < len ? (uint8_t)s[i] : 0));
        string_at(D, "prefix"); run(D2R_CRT_STRNCAT, copy, 3);
        assert(d2r_load8(mem, D + 6 + (len < n ? len : n), 0) == 0);
        uint32_t chargs[2] = {A, k % 256};
        const char *found = strrchr(s, (int)chargs[1]);
        assert(run(D2R_CRT_STRRCHR, chargs, 2) == (found ? A + (uint32_t)(found - s) : 0));
        string_at(B, "aAZz09 !");
        assert(run(D2R_CRT_STRCSPN, args, 2) == strcspn(s, "aAZz09 !"));
        found = strpbrk(s, "aAZz09 !");
        assert(run(D2R_CRT_STRPBRK, args, 2) == (found ? A + (uint32_t)(found-s) : 0));
        run(D2R_CRT_STRREV, args, 1);
        for (uint32_t i = 0; i < len; ++i) assert(d2r_load8(mem,A+i,0) == (uint8_t)s[len-i-1]);
    }
    for (uint32_t ch = 1; ch <= 65535; ++ch) {
        d2r_store16(mem, A, (uint16_t)ch, 0); d2r_store16(mem, A + 2, 0, 0);
        uint32_t args[3] = {A, ch, 0};
        assert(run(D2R_CRT_WCSLEN, args, 1) == 1);
        assert(run(D2R_CRT_WCSCHR, args, 2) == A);
        args[1] = A; assert(run(D2R_CRT_WCSCMP, args, 2) == 0);
        args[0] = D; args[2] = 3; run(D2R_CRT_WCSNCPY, args, 3);
        assert(d2r_load16(mem, D, 0) == ch && d2r_load32(mem, D+2, 0) == 0);
    }
}
static void test_helpers_and_guards(void) {
    string_at(A, "abcabc"); string_at(B, "abc");
    uint32_t av[3] = {A, B, 3};
    assert(run(D2R_CRT_MEMCMP, av, 3) == 0);
    assert(run(D2R_CRT_STRSPN, av, 2) == 6);
    assert(run(D2R_CRT_STRSTR, av, 2) == A);
    av[1] = 'b'; assert(run(D2R_CRT_MEMCHR, av, 3) == A+1);
    assert(run(D2R_CRT_STRCHR, av, 2) == A+1);
    av[0] = D; av[1] = A; assert(run(D2R_CRT_STRCPY, av, 2) == D);
    assert(run(D2R_CRT_STRCAT, av, 2) == D);
    assert(!strcmp(d2r_mem_host_ptr(mem, D, 13), "abcabcabcabc"));
    d2r_store16(mem,A,0xd800,0); d2r_store16(mem,A+2,0,0);
    d2r_store16(mem,B,0xffff,0); d2r_store16(mem,B+2,0,0);
    av[0]=A;av[1]=B;av[2]=1;assert(run(D2R_CRT_WCSNCMP,av,3)==UINT32_MAX);
    av[0]=D;av[1]=A;assert(run(D2R_CRT_WCSCPY,av,2)==D);
    av[0]=A;av[1]=0;assert(run(D2R_CRT_WCSRCHR,av,2)==A+2);
    uint32_t end = HEAP + HEAP_SIZE - 1;
    d2r_store8(mem,end,0,0);av[0]=end;assert(run(D2R_CRT_STRLEN,av,1)==0);
    av[1]=1;assert(run(D2R_CRT_STRNLEN,av,2)==0);
    av[0]=HEAP+HEAP_SIZE;av[1]=0;assert(run(D2R_CRT_STRNLEN,av,2)==0);
    av[1]=A;av[2]=0;assert(run(D2R_CRT_STRNCPY,av,3)==av[0]);
}
static void test_secure(void) {
    for (uint32_t len=0;len<65;++len) {
        for(uint32_t j=0;j<len;++j)d2r_store8(mem,A+j,(uint8_t)('a'+j%26),0);
        d2r_store8(mem,A+len,0,0);
        for(uint32_t cap=1;cap<70;++cap) {
            uint32_t av[4]={D,cap,A,len};
            if(len<=cap) assert(run(D2R_CRT_MEMCPY_S,av,4)==0);
            else fallback(D2R_CRT_MEMCPY_S,av,4);
            if(len<cap) assert(run(D2R_CRT_STRCPY_S,av,3)==0);
            else fallback(D2R_CRT_STRCPY_S,av,3);
            string_at(D,"abc");
            if(len+3<cap) assert(run(D2R_CRT_STRCAT_S,av,3)==0);
            else fallback(D2R_CRT_STRCAT_S,av,3);
            av[3]=UINT32_MAX;
            assert(run(D2R_CRT_STRNCPY_S,av,4)==(len<cap?0:80));
            av[3]=cap-1;assert(run(D2R_CRT_STRNCPY_S,av,4)==0);
            av[3]=0;av[2]=0;assert(run(D2R_CRT_STRNCPY_S,av,4)==0);
        }
    }
    uint32_t av[4]={0,0,0,0};
    assert(run(D2R_CRT_MEMCPY_S,av,4)==0);assert(run(D2R_CRT_STRNCPY_S,av,4)==0);
    av[1]=1;fallback(D2R_CRT_STRCPY_S,av,3);fallback(D2R_CRT_STRNCPY_S,av,4);
}
static void test_ctype_parse(void) {
    for (uint32_t i = 0; i < 257; ++i) {
        uint32_t ch = i == 256 ? UINT32_MAX : i, a[1] = {ch};
        run(D2R_CRT_TOLOWER, a, 1); run(D2R_CRT_TOUPPER, a, 1);
        run(D2R_CRT_ISALPHA, a, 1); run(D2R_CRT_ISDIGIT, a, 1);
        run(D2R_CRT_ISSPACE, a, 1); run(D2R_CRT_ISALNUM, a, 1);
    }
    string_at(A, "aBcXYZ\200"); string_at(B, "AbcXyZ\201");
    uint32_t ci[3] = {A, B, 6};
    assert(run(D2R_CRT_STRICMP, ci, 2) == UINT32_MAX);
    assert(run(D2R_CRT_STRNICMP, ci, 3) == 0);
    static const char *cases[] = {"", " ", "-", "+", "0", "-0", "0x", "0xz", "0779", "0xFF!", "  -19z", "2147483647", "-2147483648", "123xyz", "zZ", "0b101"};
    for (uint32_t base = 0; base <= 36; ++base) if (base != 1)
        for (uint32_t i = 0; i < sizeof cases/sizeof *cases; ++i) {
            string_at(A, cases[i]); uint32_t av[3] = {A, D, base};
            /* Some text overflows in a high radix: native deliberately defers. */
            fresh(av, 3); if (!d2r_crt_native_call(&cpu, D2R_CRT_STRTOL, &svc)) continue;
            run(D2R_CRT_STRTOL, av, 3); run(D2R_CRT_STRTOUL, av, 3);
        }
    for (uint32_t i = 0; i < 1000; ++i) {
        int32_t value = (int32_t)random32(); char s[40]; snprintf(s, sizeof s, "%d", value);
        string_at(A, s); uint32_t av[3] = {A, D, 10};
        assert(run(D2R_CRT_STRTOL, av, 3) == (uint32_t)value);
        assert(run(D2R_CRT_ATOL, av, 1) == (uint32_t)value);
    }
    string_at(A, "2147483648"); uint32_t av[3] = {A, D, 10}; fallback(D2R_CRT_STRTOL, av, 3);
    string_at(A, "4294967296"); fallback(D2R_CRT_STRTOUL, av, 3);
    av[0] = 0; fallback(D2R_CRT_STRTOL, av, 3);
    av[0] = A; av[2] = 1; fallback(D2R_CRT_STRTOL, av, 3);
    ci[0] = 0; ci[2] = 0; fallback(D2R_CRT_STRNICMP, ci, 3);
}
static void test_format(void) {
    static const char *formats[] = {"%d", "%i", "%u", "%x", "%X", "%o", "%08x", "%#08x", "%+12d", "%-12d", "%.0d", "%#.0o", "%12.8u", "% d", "%hd", "%hu", "%ld", "%lld", "%llx", "%I32d", "%I64d", "%I64u", "%p", "x%%y", "%s", "%.3s", "%12s", "%-12s", "%c", "%*.*d"};
    for (uint32_t k = 0; k < sizeof formats/sizeof *formats; ++k) {
        string_at(FMT, formats[k]); string_at(B, "Hello");
        for (uint32_t seed = 0; seed < 18; ++seed) {
            uint32_t value = seed < 3 ? seed : seed == 3 ? 0x80000000u : random32();
            uint32_t av[6] = {D, FMT, value, random32(), 0x80000001, 0};
            if (strchr(formats[k], 's')) av[2] = seed == 0 ? 0 : B;
            if (strchr(formats[k], '*')) { av[2] = seed % 2 ? 12 : (uint32_t)-12; av[3] = seed % 4; }
            run(D2R_CRT_SPRINTF, av, 6);
            for (uint32_t j = 0; j < 4; ++j) d2r_store32(mem, VA+j*4, av[j+2], 0);
            uint32_t vv[3] = {D, FMT, VA}; run(D2R_CRT_VSPRINTF, vv, 3);
            for (uint32_t cap = 0; cap <= 20; ++cap) {
                uint32_t sn[7] = {D, cap, FMT, av[2], av[3], av[4], av[5]};
                fresh(sn, 7);
                if (d2r_crt_native_call(&cpu, D2R_CRT_SNPRINTF, &svc)) run(D2R_CRT_SNPRINTF, sn, 7);
                else fallback(D2R_CRT_SNPRINTF, sn, 7);
                uint32_t vs[4] = {D, cap, FMT, VA}; fresh(vs, 4);
                if (d2r_crt_native_call(&cpu, D2R_CRT_VSNPRINTF, &svc)) run(D2R_CRT_VSNPRINTF, vs, 4);
                else fallback(D2R_CRT_VSNPRINTF, vs, 4);
            }
        }
    }
    for (uint32_t i = 0; i < 8000; ++i) {
        char fmt[64], flags[8]; uint32_t m = random32() & 31, pos = 0;
        static const char chars[] = "-+ #0";
        for (uint32_t j = 0; j < 5; ++j) if (m & (1u << j)) flags[pos++] = chars[j];
        flags[pos] = 0;
        uint32_t width = random32() % 25, precision = random32() % 25;
        char conversion = "diuoxX"[random32() % 6];
        const char *modifier = i % 3 == 0 ? "I64" : i % 3 == 1 ? "h" : "";
        if (i & 1) snprintf(fmt, sizeof fmt, "a%%s|%%%s%u.%u%s%c|%%c", flags, width, precision, modifier, conversion);
        else snprintf(fmt, sizeof fmt, "a%%s|%%%s%u%s%c|%%c", flags, width, modifier, conversion);
        string_at(FMT, fmt); string_at(B, "test");
        uint32_t av[7] = {D, FMT, B, random32(), random32(), '!', 0};
        if (i % 3 != 0) av[4] = '!';
        run(D2R_CRT_SPRINTF, av, 7);
    }
    static const char *keep[] = {"prefix %f", "%g", "%a", "%e", "%n", "%ls", "%lc", "%S", "%10000d", "%q"};
    for (uint32_t i = 0; i < sizeof keep/sizeof *keep; ++i) {
        string_at(FMT, keep[i]); uint32_t av[4] = {D, FMT, B, 0}; fallback(D2R_CRT_SPRINTF, av, 4);
    }
}
static void test_bsearch(void) {
    for (uint32_t n = 0; n < 100; ++n) {
        for (uint32_t i = 0; i < n; ++i) d2r_store32(mem, B + i*4, i/3, 0);
        for (uint32_t key = 0; key < 36; ++key) {
            d2r_store32(mem, A, key, 0); uint32_t av[5] = {A, B, n, 4, CMP};
            uint32_t p = run(D2R_CRT_BSEARCH, av, 5);
            if (p) assert(d2r_load32(mem, p, 0) == key);
        }
    }
}
/* Boundary regressions use synthetic guest data, including count-only
 * formatting and a late unsupported field after otherwise valid output. */
static void test_boundary_contract(void) {
    string_at(FMT, "value=%d");
    uint32_t av[5] = {0, 0, FMT, 17, 0};
    assert(run(D2R_CRT_SNPRINTF, av, 4) == 8);
    d2r_store32(mem, VA, 17, 0);
    av[3] = VA;
    assert(run(D2R_CRT_VSNPRINTF, av, 4) == 8);
    av[0] = D; av[3] = 17;
    fallback(D2R_CRT_SNPRINTF, av, 4);
    av[1] = 8; fallback(D2R_CRT_SNPRINTF, av, 4);
    av[1] = 9; assert(run(D2R_CRT_SNPRINTF, av, 4) == 8);
    assert(!strcmp(d2r_mem_host_ptr(mem, D, 9), "value=17"));

    string_at(A, "abcd");
    uint32_t secure[4] = {D, 4, A, 4};
    fallback(D2R_CRT_STRNCPY_S, secure, 4);
    secure[3] = UINT32_MAX;
    assert(run(D2R_CRT_STRNCPY_S, secure, 4) == 80);
    assert(!strcmp(d2r_mem_host_ptr(mem, D, 4), "abc"));
    secure[1] = 1;
    assert(run(D2R_CRT_STRNCPY_S, secure, 4) == 80);
    assert(d2r_load8(mem, D, 0) == 0);

    /* Verify exported predicates, including no writes to caller arguments. */
    string_at(FMT, "prefix %d then %f");
    uint32_t fmtargs[5] = {D, FMT, 17, 0, 0};
    fresh(fmtargs, 5);
    d2r_cpu saved = cpu;
    uint8_t before[HEAP_SIZE], stack[32];
    memcpy(before, d2r_mem_host_ptr(mem, HEAP, HEAP_SIZE), sizeof before);
    memcpy(stack, d2r_mem_host_ptr(mem, STACK, sizeof stack), sizeof stack);
    assert(!d2r_crtn_sprintf(&cpu));
    assert(!memcmp(&cpu, &saved, sizeof cpu));
    assert(!memcmp(before, d2r_mem_host_ptr(mem, HEAP, HEAP_SIZE), sizeof before));
    assert(!memcmp(stack, d2r_mem_host_ptr(mem, STACK, sizeof stack), sizeof stack));
    ++checks;
    string_at(A, "2147483648");
    uint32_t parse[3] = {A, D, 10};
    fresh(parse, 3); saved = cpu;
    memcpy(before, d2r_mem_host_ptr(mem, HEAP, HEAP_SIZE), sizeof before);
    assert(!d2r_crtn_strtol(&cpu));
    assert(!memcmp(&cpu, &saved, sizeof cpu));
    assert(!memcmp(before, d2r_mem_host_ptr(mem, HEAP, HEAP_SIZE), sizeof before));
    ++checks;
    string_at(A, "2147483647"); fresh(parse, 3);
    assert(d2r_crtn_strtol(&cpu)); abi();
    assert(getreg(&cpu, D2R_REG_EAX) == 0x7fffffffu);
    assert(d2r_load32(mem, D, 0) == A + 10); ++checks;

    uint32_t at = HEAP + HEAP_SIZE - 1;
    d2r_store8(mem, at, 'x', 0);
    uint32_t bounded[2] = {at, 1};
    assert(run(D2R_CRT_STRNLEN, bounded, 2) == 1);
    bounded[0] = 0; bounded[1] = 0;
    assert(run(D2R_CRT_STRNLEN, bounded, 2) == 0);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    mem = d2r_mem_reserve(); assert(mem);
    assert(!d2r_mem_map(mem, HEAP, HEAP_SIZE, D2R_PROT_READ|D2R_PROT_WRITE));
    assert(!d2r_mem_map(mem, 0x200000, 0x10000, D2R_PROT_READ|D2R_PROT_WRITE));
#ifdef D2R_CRT_LIFTED_TEST
    assert(argc == 2 || argc == 3); FILE *file = fopen(argv[1], "rb"); assert(file);
    assert(!fseek(file, 0, SEEK_END)); long size = ftell(file); rewind(file); assert(size > 0);
    uint8_t *data = malloc((size_t)size); assert(data);
    assert(fread(data, 1, (size_t)size, file) == (size_t)size); fclose(file);
    d2r_pe_image *img; assert(!d2r_pe_load(mem, data, (uint32_t)size, 0, &img)); free(data);
    d2r_target *targets = malloc((g_d2r_target_count + 1) * sizeof *targets); assert(targets);
    memcpy(targets, g_d2r_targets, g_d2r_target_count * sizeof *targets);
    assert(targets[g_d2r_target_count-1].addr < CMP);
    targets[g_d2r_target_count] = (d2r_target){CMP, comparator_entry};
    d2r_dispatch_init(mem, targets, g_d2r_target_count + 1); assert(!d2r_dispatch_add_image(img));
    for (uint32_t i = 0; i < d2r_pe_thunk_count(img); ++i) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
        if (!strcmp(t->name, "TlsGetValue")) tls_thunk = d2r_load32(mem, t->iat_slot, 0);
    }
    assert(tls_thunk);
    assert(!d2r_register_shim("KERNEL32.dll", "TlsGetValue", tls_get, 1, D2R_CONV_STDCALL));
    assert(!d2r_register_shim("KERNEL32.dll", "GetLastError", zero_shim, 0, D2R_CONV_STDCALL));
    assert(!d2r_register_shim("KERNEL32.dll", "SetLastError", zero_shim, 1, D2R_CONV_STDCALL));
    d2r_store32(mem, 0x7457f4, 0, 0); d2r_store32(mem, 0x7457f0, 1, 0);
    d2r_store32(mem, HEAP + 0xe068, d2r_load32(mem, 0x746060, 0), 0);
    d2r_store32(mem, HEAP + 0xe06c, d2r_load32(mem, 0x746240, 0), 0);
#else
    assert(!d2r_mem_map(mem, 0x966000, 0x1000, D2R_PROT_READ|D2R_PROT_WRITE));
    assert(!d2r_mem_map(mem, 0x746000, 0x1000, D2R_PROT_READ|D2R_PROT_WRITE));
    d2r_store32(mem, 0x746230, HEAP+0xc002, 0);
    for (uint32_t ch = 0; ch < 256; ++ch) {
        uint32_t mask = (ch >= 'A' && ch <= 'Z' ? 1 : 0) | (ch >= 'a' && ch <= 'z' ? 2 : 0) |
                        (ch >= '0' && ch <= '9' ? 4 : 0) | (ch == ' ' || (ch >= 9 && ch <= 13) ? 8 : 0);
        d2r_store16(mem, HEAP+0xc002+ch*2, (uint16_t)mask, 0);
    }
#endif
#ifdef D2R_CRT_LIFTED_TEST
    if (argc == 3 && !strcmp(argv[2], "--bench")) {
        static const struct {d2r_crt_op op; uint32_t address; const char *name;} bench[] = {
            {D2R_CRT_MEMSET,0x684ef0,"memset"}, {D2R_CRT_MEMCPY,0x685530,"memcpy"},
            {D2R_CRT_STRLEN,0x694c30,"strlen"}, {D2R_CRT_SPRINTF,0x684f6a,"sprintf integer"}};
        for (uint32_t i=0;i<sizeof bench/sizeof *bench;++i) {
            uint32_t av[4]={D,A,1024,0};
            for(uint32_t j=0;j<1024;++j)d2r_store8(mem,A+j,'a',0);
            d2r_store8(mem,A+1024,0,0);
            if(bench[i].op==D2R_CRT_MEMSET)av[1]=0x5a;
            if(bench[i].op==D2R_CRT_STRLEN)av[0]=A;
            if(bench[i].op==D2R_CRT_SPRINTF){string_at(FMT,"value=%08x count=%u");av[1]=FMT;av[2]=0x87654321;av[3]=42;}
            fresh(av,4); clock_t start=clock();
            for(uint32_t j=0;j<10000;++j){setreg(&cpu,D2R_REG_ESP,STACK);assert(d2r_crt_native_call(&cpu,bench[i].op,&svc));}
            double native=(double)(clock()-start)/CLOCKS_PER_SEC;
            fresh(av,4);start=clock();
            for(uint32_t j=0;j<10000;++j){setreg(&cpu,D2R_REG_ESP,STACK);d2r_dispatch(&cpu,bench[i].address,bench[i].address);}
            double lifted=(double)(clock()-start)/CLOCKS_PER_SEC;
            printf("BENCH %s 10000 calls native=%.6f lifted=%.6f ratio=%.2f\n",bench[i].name,native,lifted,lifted/native);
        }
        d2r_dispatch_shutdown();free(targets);memset(&cpu,0,sizeof cpu);assert(!d2r_mem_destroy(mem));return 0;
    }
#endif
    test_memory(); test_strings(); test_helpers_and_guards(); test_secure(); test_ctype_parse(); test_format(); test_bsearch(); test_boundary_contract();
    d2r_store32(mem, 0x966024, 1, 0);
    uint32_t args[2] = {'A', 0}; fallback(D2R_CRT_TOLOWER, args, 1);
    fresh(args, 1); d2r_cpu saved = cpu;
    assert(!d2r_crt_native_try(&cpu, 0x00689a94, &svc)); /* rand stays lifted */
    assert(!memcmp(saved.reg, cpu.reg, sizeof cpu.reg));
    uint32_t count; const d2r_crt_override *table = d2r_crt_native_overrides(&count);
    for (uint32_t i = 1; i < count; ++i) assert(table[i-1].address < table[i].address);
#ifdef D2R_CRT_LIFTED_TEST
    d2r_dispatch_shutdown(); free(targets);
#endif
    memset(&cpu, 0, sizeof cpu); assert(!d2r_mem_destroy(mem));
    printf("crt_native: %u property/ABI cases, %u lifted comparisons, %u proposed overrides PASS\n", checks, equivalent, count);
    return 0;
}
