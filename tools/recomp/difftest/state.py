"""state.py — deterministic fuzz state shared by the oracle and the lifted run.

Everything both sides must agree on is derived here from (function entry,
seed) and nothing else, so a case can be replayed bit-exactly:

  * GPRs + arithmetic flags (DF is forced to 0, the MSVC ABI invariant),
  * the stub return triples (EAX, ECX, EDX) handed out per external call,
  * the contents of every lazily-mapped 4 KiB page (a pure function of
    (entry, seed, page VA) — independent of the order pages are discovered).

Values come from a "plausible 32-bit" mixture rather than uniform noise so
that pointer chasing tends to land in a small heap window or in the image's
.data, counters tend to be small, and loops terminate:

    20% small (0..16)       5% small negative     35% heap pointer
    15% .data pointer      25% uniform 32-bit
"""
from __future__ import annotations

import random
import struct

PAGE = 0x1000

# ---- fixed layout of the emulated address space (both sides) -------------
STACK_TOP = 0x0FFF0000          # initial ESP points at the return sentinel
HEAP_BASE = 0x20000000          # pointer-class values land in this window
HEAP_SPAN = 0x00040000          # 256 KiB: few distinct pages, many aliases
TEB_BASE = 0x7FFDE000           # FS segment base (FS_OFFSET register)
RET_SENTINEL = 0xFEFE0000       # return address pushed for the function
IMPORT_BASE = 0xFE000000        # IAT slots are patched to IMPORT_BASE+16*i
EMU_ONLY_BASE = 0xFE000000      # >= this: emulator-only pages (import
                                #   sentinels, return sentinel, GDT), never replayed

N_STUB_VALS = 64

# Ghidra x86:LE:32 register-space offsets (verified against the dump's
# `reg` names) and the matching EFLAGS bit positions.
GPRS = ["EAX", "ECX", "EDX", "EBX", "ESP", "EBP", "ESI", "EDI"]
GPR_OFF = {n: 4 * i for i, n in enumerate(GPRS)}
FLAGS = [("CF", 0x200, 0), ("PF", 0x202, 2), ("AF", 0x204, 4),
         ("ZF", 0x206, 6), ("SF", 0x207, 7), ("DF", 0x20A, 10),
         ("OF", 0x20B, 11)]
FS_OFFSET_OFF = 0x110
# segment selectors (ES CS SS DS FS GS at reg 0x100.. 2 bytes each) as the
# oracle's GDT setup leaves them; the lifted side is seeded identically so
# `mov r/m16, sreg` (CRT __invoke_watson / _abort context capture) agrees.
SEG_OFF = 0x100
# EFLAGS bits outside the 7 seeded arithmetic flags, as in Win32 user mode:
# reserved bit 1 and IF. Ghidra's pushfd p-code packs the flag bytes INTO the
# previous value of its `eflags` register (reg 0x280), so the lifted side
# seeds that register with this value and the IF byte (reg 0x209) with 1.
EFLAGS_FIXED = 0x202
# FPU/SSE control as a Win32 thread starts (= runtime d2r_cpu_init): x87
# control word 0x027F (53-bit precision, round-to-nearest, all exceptions
# masked), MXCSR 0x1F80. Ghidra offsets: FPUControlWord 0x10A0, MXCSR 0x1094.
FPUCW, FPUCW_OFF = 0x027F, 0x10A0
MXCSR, MXCSR_OFF = 0x1F80, 0x1094
# Deterministic host-dependent instructions (both sides; harness.c mirrors
# these constants): CPUID leaf -> (EAX, EBX, ECX, EDX), the runtime's
# reported CPU (runtime/src/cpu.c d2r_cpuid), other leaves all zero; the k-th
# RDTSC of a run returns TSC0 + k * TSC_STEP.
CPUID = {0: (1, 0x756E6547, 0x6C65746E, 0x49656E69),
         1: (0x00000633, 0, 0, (1 << 0) | (1 << 4) | (1 << 8) | (1 << 15))}
TSC0 = 0x0000000100000000
TSC_STEP = 0x10000
EFLAGS_OFF = 0x280
IF_OFF = 0x209
SEGS = {"ES": 0x10, "CS": 0x00, "SS": 0x10, "DS": 0x10, "FS": 0x18, "GS": 0x00}
EIP_OFF = 0x284


def _rng(entry: int, seed: int, tag: str) -> random.Random:
    return random.Random(f"d2r-difftest:{entry:08x}:{seed}:{tag}")


class Plausible:
    """The value mixture; `data_lo/hi` bound the .data pointer class."""

    def __init__(self, data_lo: int, data_hi: int):
        self.data_lo, self.data_hi = data_lo, data_hi

    def value(self, r: random.Random) -> int:
        k = r.random()
        if k < 0.20:
            return r.randrange(0, 17)
        if k < 0.25:
            return (-r.randrange(1, 17)) & 0xFFFFFFFF
        if k < 0.60:
            return HEAP_BASE + (r.randrange(0, HEAP_SPAN) & ~3)
        if k < 0.75:
            return (r.randrange(self.data_lo, self.data_hi) & ~3) & 0xFFFFFFFF
        return r.getrandbits(32)


class SeedState:
    """Initial state for one (entry, seed)."""

    def __init__(self, entry: int, seed: int, plaus: Plausible):
        self.entry, self.seed, self.plaus = entry, seed, plaus
        r = _rng(entry, seed, "regs")
        self.regs = {n: plaus.value(r) for n in GPRS}
        self.regs["ESP"] = STACK_TOP
        self.flags = {n: r.getrandbits(1) for n, _, _ in FLAGS}
        self.flags["DF"] = 0
        rs = _rng(entry, seed, "stubs")
        self.stub_vals = [(plaus.value(rs), plaus.value(rs), plaus.value(rs))
                          for _ in range(N_STUB_VALS)]
        # fixed initial writes applied on top of generated pages
        self.overrides = {STACK_TOP: struct.pack("<I", RET_SENTINEL)}

    @property
    def eflags(self) -> int:
        v = EFLAGS_FIXED
        for n, _, bit in FLAGS:
            v |= self.flags[n] << bit
        return v

    def page(self, va: int) -> bytes:
        """Deterministic contents of the lazily-mapped page at `va`."""
        r = _rng(self.entry, self.seed, f"page:{va:08x}")
        buf = bytearray(struct.pack("<1024I",
                                    *(self.plaus.value(r) for _ in range(1024))))
        for addr, data in self.overrides.items():
            if va <= addr < va + PAGE:
                o = addr - va
                buf[o:o + len(data)] = data[:PAGE - o]
        return bytes(buf)
