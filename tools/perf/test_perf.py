#!/usr/bin/env python3
"""Authored correctness checks for the private constant-width rewrite."""
import argparse
from pathlib import Path
import unittest

from run import ROOT, command, private, width_specialize


class Rewrite(unittest.TestCase):
    def test_nested_address_and_promotion(self):
        result, count = width_specialize("d2r_load(c->mem, (uint32_t)(d2r_le_get(&u[0], 4u)), 4u, 0x10u) + 1u")
        self.assertEqual(count, 1)
        self.assertEqual(result, "((uint64_t)d2r_load32(c->mem, (uint32_t)(d2r_le_get(&u[0], 4u)), 0x10u)) + 1u")

    def test_leave_wide_and_variable_accesses(self):
        source = "d2r_load(m, a, 8u, pc); d2r_store(m, a, n, v, pc);"
        self.assertEqual(width_specialize(source), (source, 0))

    def test_store_truncation_and_two_calls(self):
        source = "d2r_store(m, a, 1u, (x + y), pc); d2r_load(m, a, 2u, pc)"
        self.assertEqual(width_specialize(source),
                         ("d2r_store8(m, a, (x + y), pc); ((uint64_t)d2r_load16(m, a, pc))", 2))


def native(out):
    body = """
static uint64_t BASE(d2r_memory *m, uint32_t a, uint64_t v, unsigned width) {
    if (width == 1) {
        d2r_store(m, a, 1u, v, 0x11u);
        return d2r_load(m, a, 1u, 0x12u) + 0xffffffffu;
    }
    if (width == 2) {
        d2r_store(m, a, 2u, v, 0x21u);
        return d2r_load(m, a, 2u, 0x22u) + 0xffffffffu;
    }
    d2r_store(m, a, 4u, v, 0x41u);
    return d2r_load(m, a, 4u, 0x42u) + 0xffffffffu;
}
"""
    candidate, count = width_specialize(body.replace("BASE", "CANDIDATE"))
    assert count == 6
    prefix = """
#include "d2r/cpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { unsigned calls; uint32_t addr, pc, width; int write; const char *what; } traps;
static void trap(const d2r_trap_info *t, void *u) {
    traps *r = u; r->calls++; r->addr=t->addr; r->pc=t->pc;
    r->width=t->width; r->write=t->is_write; r->what=t->what;
}
"""
    suffix = """
int main(void) {
    d2r_memory *a=d2r_mem_reserve(), *b=d2r_mem_reserve();
    if (!a || !b) return 2;
    for (int i=0; i<2; ++i) {
        d2r_memory *m=i ? b : a;
        if (d2r_mem_map(m,0x1000,0x2000,D2R_PROT_READ|D2R_PROT_WRITE)) return 2;
        memset(d2r_mem_host_ptr(m,0x1000,0x2000),0xff,0x2000);
        if (d2r_mem_protect(m,0x2000,0x1000,D2R_PROT_READ)) return 2;
    }
    traps ta={0}, tb={0}; d2r_mem_set_trap(a,trap,&ta); d2r_mem_set_trap(b,trap,&tb);
    uint32_t x=1;
    for (unsigned i=0; i<100000; ++i) {
        x=x*1664525u+1013904223u;
        uint32_t addr=0x1000u+(x&8191u);
        if (i%13==0) addr=0xfffffffeu;
        unsigned widths[3]={1,2,4}; unsigned width=widths[i%3];
        uint64_t value=((uint64_t)x<<32)|~x;
        if (BASE(a,addr,value,width)!=CANDIDATE(b,addr,value,width)) return 3;
        if (ta.calls!=tb.calls || ta.addr!=tb.addr || ta.pc!=tb.pc || ta.width!=tb.width
            || ta.write!=tb.write || (ta.what && strcmp(ta.what,tb.what))) return 4;
    }
    if (memcmp(d2r_mem_host_ptr(a,0x1000,0x2000),d2r_mem_host_ptr(b,0x1000,0x2000),0x2000)) return 5;
    if (d2r_mem_destroy(a) || d2r_mem_destroy(b)) return 2;
    puts("width equivalence: PASS (100000 cases, promotions, truncation, misalignment, protection, wrap traps)");
    return 0;
}
"""
    source = out/"width.c"; source.write_text(prefix+body+candidate+suffix)
    for cc in ("gcc", "clang"):
        exe = out/(cc+"-width")
        command([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-Iruntime/include",
                 source, ROOT/"runtime/src/cpu.c", ROOT/"runtime/src/address_space.c",
                 "-pthread", "-lm", "-o", exe], out/(cc+"-build.log"))
        _, p = command([exe], out/(cc+"-run.log"))
        print(cc, p.stdout.strip())


if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args(); out = private(args.out); out.mkdir(parents=True, exist_ok=False)
    result = unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromTestCase(Rewrite))
    if not result.wasSuccessful(): raise SystemExit(1)
    native(out)
