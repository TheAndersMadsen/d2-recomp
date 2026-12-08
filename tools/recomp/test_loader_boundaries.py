#!/usr/bin/env python3
"""Isolated Linux loader checks, including failed mprotect and shared host pages.

The larger host-page grouping is modeled on Linux; this is not Apple testing.
All binaries and the synthetic fault-injection harness stay in build/.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shlex
import subprocess


# Reuse the independently authored PE fixture and test memory internals only
# to model a larger host-page grouping without requiring an Apple machine.
FAULT_TEST = r'''
#include <assert.h>
#include <errno.h>
#include "runtime/src/address_space.c"
#define main embedded_pe_tests
#include "runtime/src/pe_image_test.c"
#undef main

static int calls, fail_at = -1;
int __real_mprotect(void *addr, size_t len, int prot);
int __wrap_mprotect(void *addr, size_t len, int prot) {
    if (calls++ == fail_at) {
        fail_at = -1; /* rollback must be able to restore the host mapping */
        errno = ENOMEM;
        return -1;
    }
    return __real_mprotect(addr, len, prot);
}

static d2r_memory *test_arena(uint32_t page) {
    d2r_memory *mem = d2r_mem_reserve();
    assert(mem);
    if (page != mem->host_page) {
        free(mem->host_refs);
        mem->host_page = page;
        mem->host_shift = 0;
        while ((1u << mem->host_shift) < page) mem->host_shift++;
        mem->host_pages = (uint32_t)(D2R_SPACE_BYTES >> mem->host_shift);
        mem->host_refs = calloc(mem->host_pages, sizeof *mem->host_refs);
        assert(mem->host_refs);
    }
    d2r_mem_set_trap(mem, test_trap, NULL);
    return mem;
}

static void mapping_faults(uint32_t page) {
    d2r_memory *mem = test_arena(page);
    uint32_t a = 0x01000000u, span = 2 * page, last = span - 4096;
    assert(d2r_mem_map(mem, a, span, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store32(mem, a, 0x12345678u, 0);
    d2r_store32(mem, a + last, 0x87654321u, 0);
    calls = 0; fail_at = 1;
    assert(d2r_mem_protect(mem, a, span, D2R_PROT_READ) == -1);
    d2r_store32(mem, a, 0x11223344u, 0);
    assert(d2r_load32(mem, a + last, 0) == 0x87654321u);
    calls = 0; fail_at = 1;
    assert(d2r_mem_unmap(mem, a, span) == -1);
    assert(d2r_load32(mem, a, 0) == 0x11223344u);
    assert(d2r_load32(mem, a + last, 0) == 0x87654321u);
    calls = 0; fail_at = 3;
    assert(d2r_mem_map(mem, a + 4 * page, span, D2R_PROT_READ) == -1);
    assert(d2r_mem_is_free(mem, a + 4 * page, span));
    assert(d2r_load32(mem, a, 0) == 0x11223344u);
    assert(d2r_mem_unmap(mem, a, 0x1000) == 0);
    assert(d2r_mem_protect(mem, a + 0x1000, 0x1000, D2R_PROT_READ) == 0);
    assert(d2r_mem_map(mem, a, 0x1000, D2R_PROT_READ) == 0);
    assert(d2r_load32(mem, a, 0) == 0);
    d2r_store32(mem, a + 0x2000, 0xAABBCCDDu, 0);
    assert(d2r_load32(mem, a + 0x2000, 0) == 0xAABBCCDDu);
    assert(traps == 0);
    d2r_mem_destroy(mem);
}

static void loader_faults(uint32_t page) {
    synth_len = build_synthetic_pe(synth_file);
    d2r_memory *mem = test_arena(page);
    d2r_pe_image *img = NULL;
    d2r_pe_reset_thunk_region();
    calls = 0; fail_at = -1;
    assert(d2r_pe_load(mem, synth_file, synth_len, 0, &img) == 0);
    int total = calls;
    d2r_pe_destroy(img);
    d2r_mem_destroy(mem);
    for (int fault = 0; fault < total; fault++) {
        mem = test_arena(page);
        d2r_pe_reset_thunk_region();
        calls = 0; fail_at = fault;
        assert(d2r_pe_load(mem, synth_file, synth_len, 0, &img) == -1);
        assert(img == NULL);
        assert(d2r_mem_is_free(mem, SYN_BASE, SYN_IMAGE));
        assert(d2r_mem_is_free(mem, D2R_PE_THUNK_BASE, 0x1000));
        assert(d2r_pe_load(mem, synth_file, synth_len, 0, &img) == 0);
        assert(d2r_pe_thunk_at(img, 0)->thunk_addr == D2R_PE_THUNK_BASE);
        d2r_pe_destroy(img);
        d2r_mem_destroy(mem);
    }
    assert(traps == 0);
    printf("loader syscall rollback: PASS (%d failure points, %u-byte grouping)\n",
           total, page);
}

static void shared_thunk_faults(uint32_t page) {
    d2r_memory *mem = test_arena(page);
    d2r_pe_image *first = NULL, *second = NULL;
    d2r_pe_reset_thunk_region();
    assert(d2r_pe_load(mem, synth_file, synth_len, 0, &first) == 0);
    calls = 0;
    assert(d2r_pe_load(mem, synth_file, synth_len, 0x00600000, &second) == 0);
    int total = calls;
    d2r_pe_destroy(second);
    d2r_pe_destroy(first);
    d2r_mem_destroy(mem);
    for (int fault = 0; fault < total; fault++) {
        mem = test_arena(page);
        d2r_pe_reset_thunk_region();
        assert(d2r_pe_load(mem, synth_file, synth_len, 0, &first) == 0);
        calls = 0; fail_at = fault;
        assert(d2r_pe_load(mem, synth_file, synth_len, 0x00600000, &second) == -1);
        assert(second == NULL);
        assert(d2r_mem_is_free(mem, 0x00600000, SYN_IMAGE));
        const d2r_pe_thunk *t = d2r_pe_thunk_at(first, 0);
        assert(d2r_load32(mem, t->iat_slot, 0) == t->thunk_addr);
        assert(d2r_load32(mem, t->thunk_addr, 0) == 0x4B4E4854u);
        assert(d2r_pe_load(mem, synth_file, synth_len, 0x00600000, &second) == 0);
        const d2r_pe_thunk *u = d2r_pe_thunk_at(second, 0);
        assert(u->thunk_addr == D2R_PE_THUNK_BASE + 32);
        assert(d2r_pe_thunk_lookup(first, u->thunk_addr) == NULL);
        assert(d2r_pe_thunk_lookup(second, t->thunk_addr) == NULL);
        d2r_pe_destroy(second);
        assert(d2r_load32(mem, t->iat_slot, 0) == t->thunk_addr);
        d2r_pe_destroy(first);
        d2r_mem_destroy(mem);
    }
    assert(traps == 0);
    printf("shared thunk rollback and lookup: PASS (%d failure points, %u-byte grouping)\n",
           total, page);
}

int main(void) {
    uint32_t native_page = (uint32_t)sysconf(_SC_PAGESIZE);
    printf("Linux native host page size: %u bytes\n", native_page);
    for (uint32_t page = native_page; page <= native_page * 4; page *= 4) {
        mapping_faults(page);
        loader_faults(page);
        shared_thunk_faults(page);
    }
    puts("mapping rollback and modeled shared host pages: PASS");
    return 0;
}
'''


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    build = root / "build/codex-loader"
    build.mkdir(parents=True, exist_ok=True)
    suffix = "_san" if args.sanitize else ""
    flags = ["-std=c11", "-O0", "-g", "-Wall", "-Wextra", "-Werror"]
    if args.sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    compiler = shlex.split(os.environ.get("CC", "cc"))

    def run(command: list[str], env: dict[str, str] | None = None) -> None:
        print("+ " + shlex.join(command), flush=True)
        subprocess.run(command, cwd=root, env=env, check=True)

    fault = build / "mapping_faults.c"
    fault.write_text(FAULT_TEST, encoding="utf-8")
    targets = [
        ("address_space_test", ["-DD2R_SELFTEST", "runtime/src/address_space.c"]),
        ("pe_image_test", ["runtime/src/pe_image_test.c", "runtime/src/pe_image.c",
                           "runtime/src/address_space.c"]),
        ("mapping_faults", ["-I.", str(fault.relative_to(root)),
                            "runtime/src/pe_image.c", "-Wl,--wrap=mprotect"]),
    ]
    for name, sources in targets:
        output = str((build / (name + suffix)).relative_to(root))
        run(compiler + flags + ["-Iruntime/include", "-o", output] + sources)
    fib = str((build / "fib.exe").relative_to(root))
    run(["python3", "tools/recomp/make_fib_pe.py", "--out", fib])
    env = dict(os.environ, D2R_TEST_FIB_PATH=fib)
    if args.sanitize:
        env["ASAN_OPTIONS"] = "detect_leaks=1:halt_on_error=1"
        env["UBSAN_OPTIONS"] = "halt_on_error=1"
    for name, _ in targets:
        run([str((build / (name + suffix)).relative_to(root))], env)


if __name__ == "__main__":
    main()
