/* Synthetic exact dyadic oracle vectors for the bounded lifted fp80 bridge.
 * Expected fields are literals; no host floating-point oracle is used. */
#include "d2r/fp80.h"
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
static d2r_cpu cpu, before;
#define J UINT64_C(0x8000000000000000)
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; \
    printf("FAIL line %d: %s\n", __LINE__, #expr); } } while (0)
static d2r_u128 raw(unsigned se, uint64_t sig) {
    return ((d2r_u128)se << 64) | sig;
}
static void init(unsigned cw) {
    memset(&cpu, 0xA5, sizeof cpu);
    d2r_le_put(&cpu.reg[D2R_X87_REG_CW], 2, cw);
    cpu.reg[D2R_X87_REG_EXC] = D2R_FP80_ZE;
    cpu.reg[D2R_X87_REG_C1] = 1;
    memcpy(&before, &cpu, sizeof cpu);
}
static void flags(unsigned expected, unsigned c1) {
    CHECK(cpu.reg[D2R_X87_REG_EXC] == (D2R_FP80_ZE | expected));
    CHECK(cpu.reg[D2R_X87_REG_C1] == c1);
    before.reg[D2R_X87_REG_EXC] = cpu.reg[D2R_X87_REG_EXC];
    before.reg[D2R_X87_REG_C1] = cpu.reg[D2R_X87_REG_C1];
    CHECK(memcmp(&cpu, &before, sizeof cpu) == 0);
}
static void gaps(void) {
    init(0x027F);
    CHECK(d2r_x87_add_x(&cpu, raw(0x43FF, J), 0) == raw(0x43FF, J));
    flags(0, 0);
    init(0x027F);
    CHECK(d2r_x87_sub_x(&cpu, raw(0x3FFF, J | 1), raw(0x3FFF, J)) == raw(0x3FC0, J));
    flags(0, 0);
    init(0x0A7F);
    CHECK(d2r_x87_add_x(&cpu, raw(0x3FFF, J), raw(0x3FCA, J)) == raw(0x3FFF, J | 0x800));
    flags(D2R_FP80_PE, 1);
    init(0x027F);
    CHECK(!d2r_x87_eq(raw(0x3FFF, J | 1), raw(0x3FFF, J)));
    flags(0, 1); /* inherited value-only comparison does not write flags */
    init(0x027F);
    CHECK(d2r_x87_to_f32_x(&cpu, raw(0x3FFF, UINT64_C(0x8000008000000001))) == 0x3F800001);
    flags(D2R_FP80_PE, 1);
    init(0x027F);
    CHECK(d2r_x87_from_int(INT64_C(9007199254740993)) == raw(0x4034, J | 0x400));
    flags(0, 1); /* inherited integer construction has no CPU argument */
    init(0x027F);
    CHECK(d2r_x87_rndint_x(&cpu, raw(0x4000, UINT64_C(0xA000000000000001))) == raw(0x4000, UINT64_C(0xC000000000000000)));
    flags(D2R_FP80_PE, 1);
    init(0x027F);
    CHECK(d2r_x87_fscale(&cpu, raw(0x3FFF, J), d2r_x87_from_int(-1075)) == raw(0x3BCC, J));
    flags(0, 0);
}
static void arithmetic(void) {
    const unsigned pc[] = {0x0000, 0x0200, 0x0300};
    const unsigned half_exp[] = {0x3FE7, 0x3FCA, 0x3FBF};
    const uint64_t ulp[] = {UINT64_C(1) << 40, UINT64_C(1) << 11, 1};
    for (unsigned p = 0; p < 3; ++p) for (unsigned rc = 0; rc < 4; ++rc) {
        init(0x7F | pc[p] | (rc << 10));
        CHECK(d2r_x87_add_x(&cpu, raw(0x3FFF, J), raw(half_exp[p], J)) ==
              raw(0x3FFF, J | (rc == 2 ? ulp[p] : 0)));
        flags(D2R_FP80_PE, rc == 2);
    }
    init(0x037F);
    CHECK(d2r_x87_mul_x(&cpu, raw(0x43FF, J), raw(0x4000, J)) == raw(0x4400, J));
    flags(0, 0);
    init(0x037F);
    CHECK(d2r_x87_div_x(&cpu, raw(0x3FFF, J), raw(0x4000, UINT64_C(0xC000000000000000))) == raw(0x3FFD, UINT64_C(0xAAAAAAAAAAAAAAAB)));
    flags(D2R_FP80_PE, 1);
    init(0x037F);
    CHECK(d2r_x87_sqrt_x(&cpu, raw(0x4000, J)) == raw(0x3FFF, UINT64_C(0xB504F333F9DE6484)));
    flags(D2R_FP80_PE, 0);
    init(0x037F);
    cpu.reg[D2R_X87_REG_EXC] = 0;
    CHECK(d2r_x87_div_x(&cpu, raw(0x3FFF, J), 0) == raw(0x7FFF, J));
    flags(0, 0); /* proves newly generated ZE */
    init(0x0300); /* unmasked invalid still gives this API's masked response */
    CHECK(d2r_x87_div_x(&cpu, 0, 0) == raw(0xFFFF, UINT64_C(0xC000000000000000)));
    flags(D2R_FP80_IE, 0);
}
static void conversions(void) {
    init(0x037F);
    CHECK(d2r_x87_from_f32_x(&cpu, 1) == raw(0x3F6A, J));
    flags(D2R_FP80_DE, 0);
    init(0x037F);
    CHECK(d2r_x87_from_f64_x(&cpu, 1) == raw(0x3BCD, J));
    flags(D2R_FP80_DE, 0);
    init(0x037F);
    CHECK(d2r_x87_from_f32_x(&cpu, 0x7F800001) == raw(0x7FFF, UINT64_C(0xC000010000000000)));
    flags(D2R_FP80_IE, 0);
    init(0x037F);
    CHECK(d2r_x87_from_f64_x(&cpu, UINT64_C(0xFFF0000000000001)) == raw(0xFFFF, UINT64_C(0xC000000000000800)));
    flags(D2R_FP80_IE, 0);
    for (unsigned rc = 0; rc < 4; ++rc) {
        init(0x7F | (rc << 10)); /* PC24 must not affect narrow store */
        CHECK(d2r_x87_to_f64_x(&cpu, raw(0x3FFF, J | 0x400)) ==
              (UINT64_C(0x3FF0000000000000) | (rc == 2)));
        flags(D2R_FP80_PE, rc == 2);
        init(0x037F | (rc << 10));
        CHECK(d2r_x87_to_f32_x(&cpu, raw(0xBFFF, J | UINT64_C(0x8000000000))) ==
              (UINT32_C(0xBF800000) | (rc == 1)));
        flags(D2R_FP80_PE, rc == 1);
    }
    init(0x037F);
    CHECK(d2r_x87_to_f64_x(&cpu, raw(0, 1)) == 0);
    flags(D2R_FP80_UE | D2R_FP80_PE, 0); /* stores add no DE */
    init(0x037F);
    CHECK(d2r_x87_to_f32_x(&cpu, raw(0x8000, 0)) == 0x80000000);
    flags(0, 0);
    for (unsigned bytes = 2; bytes <= 8; bytes *= 2) {
        uint64_t mask = bytes == 8 ? UINT64_MAX : (UINT64_C(1) << (bytes * 8)) - 1;
        uint64_t indef = UINT64_C(1) << (bytes * 8 - 1);
        for (unsigned rc = 0; rc < 4; ++rc) {
            init(0x037F | (rc << 10));
            CHECK(d2r_x87_fist_x(&cpu, raw(0xC000, UINT64_C(0xA000000000000000)), bytes) ==
                  ((rc == 1 ? UINT64_MAX - 2 : UINT64_MAX - 1) & mask));
            flags(D2R_FP80_PE, rc == 1);
            init(0x037F | (rc << 10));
            CHECK(d2r_x87_trunc_x(&cpu, raw(0xC000, UINT64_C(0xA000000000000000)), bytes) == ((UINT64_MAX - 1) & mask));
            flags(D2R_FP80_PE, 1); /* TRUNC preserves prior C1 */
        }
        init(0x037F);
        CHECK(d2r_x87_fist_x(&cpu, raw(0x3FFF + bytes * 8 - 1, J), bytes) == indef);
        flags(D2R_FP80_IE, 0);
        init(0x037F);
        CHECK(d2r_x87_fist_x(&cpu, raw(0xBFFF + bytes * 8 - 1, J), bytes) == indef);
        flags(0, 0); /* negative range edge is valid */
    }
    init(0x037F);
    CHECK(d2r_x87_fist_x(&cpu, raw(0x400D, UINT64_C(0xFFFF000000000000)), 2) == 0x8000); /* 32767.5 */
    flags(D2R_FP80_IE, 0); /* newly generated PE/C1 suppressed on invalid */
    init(0x037F);
    CHECK(d2r_x87_trunc_x(&cpu, raw(0x3FFF, J), 0) == J);
    flags(D2R_FP80_IE, 1);
    init(0x037F);
    CHECK(d2r_x87_fist_x(&cpu, raw(0x3FFF, J), 16) == J);
    flags(D2R_FP80_IE, 0);
}
int main(void) {
    gaps(); arithmetic(); conversions();
    printf("fp80 bridge: %s (%u checks, %u failed; 8 standalone gap vectors)\n",
           failures ? "FAIL" : "PASS", checks, failures);
    return failures != 0;
}
