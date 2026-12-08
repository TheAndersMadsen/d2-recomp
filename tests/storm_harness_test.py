#!/usr/bin/env python3
"""Asset-free Storm scratch/worker regression; CC selects one compiler."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ScratchWorkerTest(unittest.TestCase):
    def test_worker_can_start_with_harness_scratch_mapped(self):
        parent = ROOT / "build/w16-storm"
        parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="worker-", dir=parent) as tmp:
            out = Path(tmp)
            src = out / "worker.c"
            src.write_text(r"""
#define main storm_harness_main
#include "platform/host/storm_harness.c"
#undef main
#include <assert.h>

/* Authored ThreadProc: exercise the real worker allocation/TEB lifecycle,
 * without a game image, lifted library or dispatcher. */
uint32_t d2r_thread_entry_hook(uint32_t start, uint32_t parameter) {
    assert(start == 0x1234u);
    return parameter;
}
int main(int argc, char **argv) {
    (void)argv;
    d2r_memory *mem = d2r_mem_reserve();
    assert(mem);
    uint32_t base = argc > 1 ? 0x7e000000u : SCRATCH_VA;
    assert(d2r_mem_map(mem, base, SCRATCH_SIZE,
                       D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    uint32_t h = d2r_CreateThread(mem, 0, 0, 0x1234u, 73, 0, 0);
    if (argc > 1) {
        assert(h == 0); /* negative control: original overlapping mapping */
        puts("original mapping rejects worker");
        return 0;
    }
    assert(h);
    assert(d2r_WaitForObject(mem, h, 2000) == 0);
    assert(d2r_mem_map(mem, 0x100000u, 4096,
                       D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    assert(d2r_GetExitCodeThread(mem, h, 0x100000u));
    assert(d2r_load32(mem, 0x100000u, 0) == 73);
    puts("scratch mapping permits worker completion");
    return 0;
}
""")
            exe = out / "worker"
            cmd = ["nice", "-n", "10", os.environ.get("CC", "gcc"),
                   "-std=c11", "-Wall", "-Wextra", "-Werror",
                   "-ffunction-sections", "-fdata-sections",
                   f"-I{ROOT}", f"-I{ROOT / 'runtime/include'}", str(src),
                   *[str(ROOT / "runtime/src" / f) for f in
                     ("winshim.c", "cpu.c", "address_space.c")],
                   "-Wl,--gc-sections", "-pthread", "-lm", "-o", str(exe)]
            subprocess.run(cmd, check=True, capture_output=True, text=True)
            for args, expected in (([], "scratch mapping permits worker completion"),
                                   (["original"], "original mapping rejects worker")):
                p = subprocess.run([str(exe), *args], check=True,
                                   capture_output=True, text=True, timeout=10)
                self.assertIn(expected, p.stdout)


if __name__ == "__main__":
    unittest.main()
