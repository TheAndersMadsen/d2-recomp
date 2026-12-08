"""emu.py — the oracle: run ORIGINAL x86 code of one function in Unicorn.

Model (mirrors what the lifted harness does, see harness.c):

  * the patched PE image is mapped RWX at its VAs; everything else starts
    unmapped. Any data access to an unmapped page maps it on the fly with
    the deterministic contents from state.SeedState.page() and records it —
    that page list is replayed verbatim into the lifted run;
  * ESP = STACK_TOP, [ESP] = RET_SENTINEL, GPRs/flags from the seed;
    FS base = TEB_BASE (GDT descriptor), mirrored by FS_OFFSET on the C side;
  * "the function" = the set of instruction addresses in its P-code. Any
    control transfer to an address outside that set (direct/indirect call,
    tail jump, import sentinel) is a STUB CALL: record (target, ESP, [ESP]),
    pop the return address + ret_n(target) bytes, load EAX/ECX/EDX from the
    seed's stub triples (k-th call -> k % 64), continue at the return address.
    The lifted side does exactly this in d2r_call_extern / d2r_dispatch.
    A PINNED stub (Oracle stubs={addr: ret}, run.py --stub ADDR=RET) is
    address-keyed and overrides the ring for that callee: EAX = ret and
    ECX = EDX = 0 on both sides, and the pinned call does NOT consume a
    ring index (the ring counts only unpinned calls); the call is logged
    like any stub call, so the oracle-vs-lifted comparison covers the
    callee's call sites and everything except the stubbed callees
    themselves ("verified modulo stubs");
  * a call whose fall-through lies outside the body (Ghidra decided the
    callee never returns: __invoke_watson, _exit, throw helpers ...) is a
    NORETURN stub: the call is recorded and the run ends there with status
    "noreturn" (lifted side: same, in dt_stub);
  * a `ret` of the outermost activation ends the run: it is performed by
    hand (EIP=[ESP], ESP+=4+imm16) and emulation stops, exactly like the
    lifted RETURN (`return;` after the raw p-code popped EIP). Recursion is
    tracked by counting arrivals at the entry address;
  * CPU exceptions (#DE, int3, ...) and invalid opcodes stop the run with a
    status the comparator understands; instruction/page budgets make a run
    "inconclusive" rather than a failure.

Trace mode additionally records the architectural state before every
in-function instruction and every memory write, for first-divergence triage.
"""
from __future__ import annotations

import bisect
import struct

from unicorn import (Uc, UcError, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE,
                     UC_HOOK_BLOCK,
                     UC_HOOK_MEM_UNMAPPED, UC_HOOK_MEM_WRITE, UC_HOOK_INTR,
                     UC_HOOK_INSN_INVALID, UC_HOOK_MEM_PROT, UC_PROT_ALL,
                     UC_PROT_EXEC, UC_PROT_READ,
                     UC_MEM_FETCH_UNMAPPED)
from unicorn import x86_const as X

from state import (CPUID, EMU_ONLY_BASE, FLAGS, FPUCW, GPRS, IMPORT_BASE,
                   MXCSR, PAGE, RET_SENTINEL, SEGS, STACK_TOP, TEB_BASE, TSC0,
                   TSC_STEP, SeedState)

UC_GPR = [X.UC_X86_REG_EAX, X.UC_X86_REG_ECX, X.UC_X86_REG_EDX,
          X.UC_X86_REG_EBX, X.UC_X86_REG_ESP, X.UC_X86_REG_EBP,
          X.UC_X86_REG_ESI, X.UC_X86_REG_EDI]
GDT_BASE = EMU_ONLY_BASE + 0x00F00000

MAX_PAGES = 512
# Lazily mappable window = Win32 user space minus the 64 KiB null region.
# Accesses outside it (null-ish pointers, kernel half, 4 GiB wraparound)
# are access violations on the original platform: status "fault".
USER_LO = 0x00010000
USER_HI = 0x80000000


def _gdt_entry(base: int, limit: int, access: int, flags: int) -> bytes:
    v = limit & 0xFFFF
    v |= (base & 0xFFFFFF) << 16
    v |= (access & 0xFF) << 40
    v |= ((limit >> 16) & 0xF) << 48
    v |= (flags & 0xF) << 52
    v |= ((base >> 24) & 0xFF) << 56
    return struct.pack("<Q", v)


# MSVC/MASM alignment padding sequences (nop forms), longest first
_PAD = sorted([bytes.fromhex(h) for h in (
    "90", "6690", "8bff", "8bc0", "8bc9", "8bd2", "8bdb", "8bed", "8bf6",
    "8d4000", "8d4900", "8d5200", "8d5b00", "8d6d00", "8d7600", "8d7f00",
    "8d642400", "8d742600", "8d7c2700", "8da42400000000", "8d9b00000000",
    "8d8000000000", "8d8900000000", "8d9200000000", "8db600000000",
    "8dbf00000000", "8da40000000000", "0f1f00", "0f1f4000", "0f1f440000",
    "660f1f440000", "0f1f8000000000", "0f1f840000000000",
    "660f1f840000000000", "6666660f1f840000000000")], key=len, reverse=True)


def is_padding(b: bytes) -> bool:
    i = 0
    while i < len(b):
        for p in _PAD:
            if b.startswith(p, i):
                i += len(p)
                break
        else:
            return False
    return True


class EmuResult:
    def __init__(self):
        self.status = "ok"  # ok|noreturn|fault|exc:<n>|invalid|limit|pages|unbalanced|fault-esp|uc:<err>
        self.status_pc = 0
        self.fault_addr = 0
        self.regs: dict[str, int] = {}
        self.flags: dict[str, int] = {}
        self.calls: list[tuple[int, int, int]] = []    # (target, esp, ret)
        self.tail_targets: list[int] = []              # non-call exits
        self.covered: set[int] = set()                 # in-function pcs run
        self.pages: dict[int, bytes] = {}              # lazily mapped, initial
        self.dirty: dict[int, int] = {}                # addr -> final byte
        self.trace: list[tuple[int, tuple]] = []       # (pc, state) pre-insn
        self.writes: list[tuple[int, int, int, int]] = []  # (pc, addr, size, value)
        self.insns = 0


class Oracle:
    """One function, many seeds. Image segments are shared across seeds."""

    def __init__(self, image, func_rec: dict, func_ops: list[dict],
                 insn_limit: int = 200_000, start: int | None = None,
                 own_pcs: set[int] | None = None,
                 stubs: dict[int, int] | None = None,
                 contracts: dict[int, tuple[int, int | None]] | None = None):
        self.image = image
        # address-keyed stub pins (run.py --stub ADDR=RET): calls to one of
        # these targets return the pinned EAX (ECX=EDX=0) instead of the
        # seed's stub triple, identically on the lifted side (harness.c).
        self.stubs = dict(stubs or {})
        self.contracts = dict(contracts or {})
        # bootchain runs (run.py bootchain:): func_ops also holds callee
        # bodies executed natively. `own_pcs` are the tested function's own
        # instructions: a `ret` or tail exit made by any other body belongs
        # to a nested callee activation and continues natively, exactly as
        # the lifted callee's C function returns into its caller.
        self.own = own_pcs
        self.entry = func_rec["entry"] if start is None else start
        # alt-entry / chain runs (run.py alt:, chain:): the start is not
        # necessarily a function entry and the body may span several
        # functions that call each other. Arrivals at the start address are
        # then no evidence of recursion (it may be a loop head); the
        # outermost activation is the one whose stack pointer is back at
        # the return sentinel instead.
        self.outer_by_esp = start is not None
        self.ret_n_self = func_rec.get("ret_n") or 0
        self.pcs = sorted({o["pc"] for o in func_ops})
        self.pcset = set(self.pcs)
        # RETURN ops that are real `ret`/`ret imm16` (optionally `rep ret`).
        # Ghidra also ends int3/int n/into with a RETURN; those must execute
        # as the CPU exceptions they are, not be popped as returns.
        self.ret_pcs = sorted(
            pc for pc in {o["pc"] for o in func_ops if o["op"] == "RETURN"}
            if image.read(pc, 2)[:1] in (b"\xc3", b"\xc2")
            or image.read(pc, 2) in (b"\xf3\xc3", b"\xf3\xc2"))
        # return addresses pushed by the function's own calls: a transfer
        # out of the body with one of these at [ESP] is a call (continue at
        # the return address); anything else is a tail transfer (jmp out,
        # fall-through past the body) and ends the run like the lifted
        # `d2r_dispatch(...); return;`
        self.call_next = {o["next"] for o in func_ops
                          if o["op"] in ("CALL", "CALLIND")}
        self.insn_limit = insn_limit
        nxt = {o["pc"]: o["next"] for o in func_ops}
        # address ranges NOT covered by the function's instructions
        cov: list[tuple[int, int]] = []
        for pc in self.pcs:
            end = max(nxt[pc], pc + 1)
            if cov and pc <= cov[-1][1]:
                cov[-1] = (cov[-1][0], max(cov[-1][1], end))
            else:
                cov.append((pc, end))
        self.cov = cov
        gaps = []
        prev = 0
        for a, b in cov:
            # an interior hole that is pure alignment padding (Ghidra leaves
            # these out of the body) is executed, not treated as an exit: the
            # lifted code falls straight to the next listed instruction
            if a > prev and not (prev and is_padding(image.read(prev, a - prev))):
                gaps.append((prev, a - 1))
            prev = b
        gaps.append((prev, 0xFFFFFFFF))
        self.gaps = gaps
        # calls Ghidra treats as non-returning: the call's fall-through is
        # outside the body (exit gap). Stub policy: such a callee never
        # returns — the run ends at the call on both sides (status
        # "noreturn"), instead of comparing whatever code lies past the body.
        self.noret_next = sorted(n for n in self.call_next
                                 if n not in self.pcset and self._in_gap(n))
        self.noret_set = set(self.noret_next)
        # host-dependent instructions answered from state.CPUID / TSC0
        self.cpuid_pcs = [pc for pc in self.pcs if image.read(pc, 2) == b"\x0f\xa2"]
        self.rdtsc_pcs = [pc for pc in self.pcs if image.read(pc, 2) == b"\x0f\x31"]

    def _in_gap(self, a: int) -> bool:
        return any(lo <= a <= hi for lo, hi in self.gaps)

    # ---- per seed ---------------------------------------------------------

    def run(self, st: SeedState, trace: bool = False,
            limit: int | None = None) -> EmuResult:
        res = EmuResult()
        uc = Uc(UC_ARCH_X86, UC_MODE_32)
        for va, data in self.image.segments:
            uc.mem_map(va, len(data), UC_PROT_ALL)
            uc.mem_write(va, bytes(data))
        # emulator-only pages: import sentinels + return sentinel are
        # execute-only (a data access there faults, exactly like the lifted
        # side where they are unmapped), the GDT page is never replayed.
        n_imp = max(len(self.image.imports), 1)
        uc.mem_map(IMPORT_BASE, (16 * n_imp + PAGE - 1) & ~(PAGE - 1),
                   UC_PROT_EXEC)
        uc.mem_map(RET_SENTINEL & ~(PAGE - 1), PAGE, UC_PROT_EXEC)
        uc.mem_map(GDT_BASE, PAGE, UC_PROT_READ)
        # flat ring-0 code/data + an FS descriptor based at the TEB. Loading
        # GDTR alone would leave SS/DS with stale 16-bit descriptors.
        gdt = (b"\0" * 8 + _gdt_entry(0, 0xFFFFF, 0x9B, 0xC)
               + _gdt_entry(0, 0xFFFFF, 0x93, 0xC)
               + _gdt_entry(TEB_BASE, 0xFFF, 0x93, 0x4))
        uc.mem_write(GDT_BASE, gdt)
        uc.reg_write(X.UC_X86_REG_GDTR, (0, GDT_BASE, len(gdt) - 1, 0x0))
        for seg in (X.UC_X86_REG_DS, X.UC_X86_REG_ES, X.UC_X86_REG_SS):
            uc.reg_write(seg, 2 << 3)
        uc.reg_write(X.UC_X86_REG_FS, 3 << 3)
        assert [uc.reg_read(getattr(X, "UC_X86_REG_" + n))
                for n in SEGS] == list(SEGS.values()), "SEGS out of sync"

        mapped: set[int] = set()
        written_pages: set[int] = set()
        stub_k = [0]
        depth = [0]
        started = [False]
        done = [False]

        def map_page(va: int) -> bool:
            if va in mapped:
                return True
            if len(mapped) >= MAX_PAGES:
                return False
            data = st.page(va)
            uc.mem_map(va, PAGE, UC_PROT_ALL)
            uc.mem_write(va, data)
            mapped.add(va)
            res.pages[va] = data
            return True

        # initial stack page (holds the return sentinel)
        map_page(STACK_TOP & ~(PAGE - 1))

        def on_unmapped(uc_, access, addr, size, value, _):
            first = addr & ~(PAGE - 1)
            last = (addr + max(size, 1) - 1) & ~(PAGE - 1) & 0xFFFFFFFF
            if access == UC_MEM_FETCH_UNMAPPED:
                # control left the function for an unmapped address (stub
                # return value, random function pointer): map a filler page
                # so the out-of-function hook fires and stubs the transfer.
                # Never replayed — the lifted side never fetches.
                if first not in mapped and len(mapped) < MAX_PAGES:
                    uc.mem_map(first, PAGE, UC_PROT_EXEC)
                    mapped.add(first)
                    return True
                return False
            if not mappable(addr, size):
                # what Win32 user mode would do: access violation. The
                # lifted side must stop at the same pc (address_space trap).
                if res.status == "ok":
                    res.status = "fault"
                    res.status_pc = uc.reg_read(X.UC_X86_REG_EIP)
                    res.fault_addr = addr
                done[0] = True
                return False
            va = first
            while True:
                if not map_page(va):
                    res.status = "pages"
                    return False
                if va == last:
                    break
                va = (va + PAGE) & 0xFFFFFFFF
            return True

        def on_prot(uc_, access, addr, size, value, _):
            # data access to an execute-only emulator page (import/return
            # sentinel, fetch filler): unmapped on the lifted side -> fault
            if res.status == "ok":
                res.status = "fault"
                res.status_pc = uc.reg_read(X.UC_X86_REG_EIP)
                res.fault_addr = addr
            done[0] = True
            return False

        def mappable(addr: int, size: int) -> bool:
            end = addr + max(size, 1)            # exclusive, may pass 4 GiB
            return USER_LO <= addr and end <= USER_HI

        def stop(status: str, pc: int) -> None:
            if res.status == "ok":
                res.status = status
                res.status_pc = pc
            done[0] = True
            uc.emu_stop()

        def on_outside(uc_, addr, size, _):
            if done[0]:
                return
            if addr == RET_SENTINEL:
                done[0] = True
                uc.emu_stop()
                return
            esp = uc.reg_read(X.UC_X86_REG_ESP)
            try:
                ret = struct.unpack("<I", uc.mem_read(esp, 4))[0]
            except UcError:
                # mirror the lifted side, which faults loading [ESP]
                stop(f"fault-esp", addr)
                return
            res.calls.append((addr, esp, ret))
            if ret in self.noret_set:
                # callee presumed noreturn (see noret_next): stop at its
                # entry, at any recursion depth (it never comes back)
                stop("noreturn", addr)
                return
            is_call = ret in self.call_next
            if not is_call:
                res.tail_targets.append(addr)
            n = self.image.ret_n.get(addr, 0)
            contract = self.contracts.get(addr)
            if contract is not None:
                n, value = contract
                if value is not None:
                    # FP0..FP7 are physical registers; ST0..ST7 are logical.
                    # Precondition: the caller has room for a normal x87 push.
                    sw = uc.reg_read(X.UC_X86_REG_FPSW)
                    top = (((sw >> 11) & 7) - 1) & 7
                    mag = abs(value)
                    exp = mag.bit_length() - 1 if mag else 0
                    sig = mag << (63 - exp) if mag else 0
                    se = ((exp + 16383) if mag else 0) | (0x8000 if value < 0 else 0)
                    uc.reg_write(X.UC_X86_REG_FP0 + top, (sig, se))
                    uc.reg_write(X.UC_X86_REG_FPSW, (sw & ~0x3800) | (top << 11))
                    tags = uc.reg_read(X.UC_X86_REG_FPTAG)
                    uc.reg_write(X.UC_X86_REG_FPTAG,
                                 (tags & ~(3 << (2 * top))) | ((0 if mag else 1) << (2 * top)))
            pin = self.stubs.get(addr)
            if pin is None:
                ea, ec, ed = st.stub_vals[stub_k[0] % len(st.stub_vals)]
                stub_k[0] += 1
            else:
                ea, ec, ed = pin, 0, 0     # pinned: no ring index consumed
            uc.reg_write(X.UC_X86_REG_ESP, (esp + 4 + n) & 0xFFFFFFFF)
            uc.reg_write(X.UC_X86_REG_EAX, ea)
            uc.reg_write(X.UC_X86_REG_ECX, ec)
            uc.reg_write(X.UC_X86_REG_EDX, ed)
            uc.reg_write(X.UC_X86_REG_EIP, ret)
            if not is_call:
                if self.own is not None and last_block[0] not in self.own:
                    pass               # a callee body tail-exited
                elif self.outer_by_esp:
                    if esp >= STACK_TOP:
                        done[0] = True
                        uc.emu_stop()
                elif depth[0] == 0:
                    done[0] = True
                    uc.emu_stop()
                else:
                    depth[0] -= 1      # nested activation tail-exited

        def on_entry(uc_, addr, size, _):
            if started[0] and not self.outer_by_esp:
                depth[0] += 1          # recursion: a nested activation
            started[0] = True

        def on_ret(uc_, addr, size, _):
            if self.own is not None and addr not in self.own:
                # a callee body's ret: native. If it does not pop a return
                # address, a stub's unknown cleanup (or a stub standing in
                # for a never-returning callee) misaligned the stack: the
                # lifted C would return structurally, the original jumps
                # to garbage. No reference past this point (prefix only).
                esp = uc.reg_read(X.UC_X86_REG_ESP)
                try:
                    ret = struct.unpack("<I", uc.mem_read(esp, 4))[0]
                except UcError:
                    stop("fault-esp", addr)
                    return
                if ret not in self.call_next and ret != RET_SENTINEL:
                    stop("unbalanced", addr)
                return
            if self.outer_by_esp:
                if uc.reg_read(X.UC_X86_REG_ESP) < STACK_TOP:
                    return             # nested activation: native ret
            elif depth[0] > 0:
                depth[0] -= 1
                return
            if trace:
                res.trace.append((addr, self._snap(uc)))
            esp = uc.reg_read(X.UC_X86_REG_ESP)
            try:
                ret = struct.unpack("<I", uc.mem_read(esp, 4))[0]
            except UcError:
                stop("fault-esp", addr)
                return
            # `ret` / `ret imm16` performed by hand, as the lifted RETURN does
            b = uc.mem_read(addr, 4)
            if b[0] == 0xF3:
                b = b[1:]
            n = (b[1] | b[2] << 8) if b[0] == 0xC2 else 0
            uc.reg_write(X.UC_X86_REG_ESP, (esp + 4 + n) & 0xFFFFFFFF)
            uc.reg_write(X.UC_X86_REG_EIP, ret)
            done[0] = True
            uc.emu_stop()

        def on_trace(uc_, addr, size, _):
            # REP string insns fire once per iteration here; compare.py
            # collapses consecutive identical pcs on both sides.
            if addr in self.pcset and not done[0]:
                e = (addr, self._snap(uc))
                if res.trace and res.trace[-1] == e:
                    # Unicorn re-ran this instruction from scratch (TB
                    # restart): same pc, same pre-state. Its stores will be
                    # reported again; on_write drops the repeats.
                    replay[0] = len(res.writes)
                    replay_from[0] = last_insn_w[0]
                    replay_n[0] = 0
                    return
                last_insn_w[0] = len(res.writes)
                replay[0] = -1
                res.trace.append(e)

        def on_write(uc_, access, addr, size, value, _):
            written_pages.add(addr & ~(PAGE - 1))
            if (addr + size - 1) & ~(PAGE - 1) != addr & ~(PAGE - 1):
                written_pages.add((addr + size - 1) & ~(PAGE - 1))
            if trace:
                w = (uc.reg_read(X.UC_X86_REG_EIP), addr, size,
                     value & ((1 << (8 * size)) - 1))
                if replay[0] >= 0:
                    # re-run instruction: skip the stores it already logged
                    i = replay_from[0] + replay_n[0]
                    if i < replay[0] and res.writes[i] == w:
                        replay_n[0] += 1
                        return
                    replay[0] = -1
                res.writes.append(w)

        last_block = [0]        # start of the last in-body block run

        def on_block(uc_, addr, size, _):
            last_block[0] = addr
            # coverage: instruction starts of the function inside this block
            for pc in self.pcs[bisect.bisect_left(self.pcs, addr):
                               bisect.bisect_left(self.pcs, addr + size)]:
                res.covered.add(pc)

        tsc_k = [0]
        # TB-restart bookkeeping for trace mode (see on_trace / on_write)
        last_insn_w = [0]       # len(res.writes) when the last insn started
        replay = [-1]           # >=0: replaying; len(res.writes) at restart
        replay_from = [0]
        replay_n = [0]

        def on_cpuid(uc_, addr, size, _):
            leaf = uc.reg_read(X.UC_X86_REG_EAX)
            ea, eb, ec, ed = CPUID.get(leaf, (0, 0, 0, 0))
            for r, v in ((X.UC_X86_REG_EAX, ea), (X.UC_X86_REG_EBX, eb),
                         (X.UC_X86_REG_ECX, ec), (X.UC_X86_REG_EDX, ed)):
                uc.reg_write(r, v)
            uc.reg_write(X.UC_X86_REG_EIP, addr + 2)

        def on_rdtsc(uc_, addr, size, _):
            v = (TSC0 + TSC_STEP * tsc_k[0]) & 0xFFFFFFFFFFFFFFFF
            tsc_k[0] += 1
            uc.reg_write(X.UC_X86_REG_EAX, v & 0xFFFFFFFF)
            uc.reg_write(X.UC_X86_REG_EDX, v >> 32)
            uc.reg_write(X.UC_X86_REG_EIP, addr + 2)

        def on_intr(uc_, intno, _):
            stop(f"exc:{intno}", uc.reg_read(X.UC_X86_REG_EIP))

        def on_invalid(uc_, _):
            stop("invalid", uc.reg_read(X.UC_X86_REG_EIP))
            return False

        uc.hook_add(UC_HOOK_MEM_UNMAPPED, on_unmapped)
        uc.hook_add(UC_HOOK_MEM_PROT, on_prot)
        for a, b in self.gaps:
            uc.hook_add(UC_HOOK_CODE, on_outside, begin=a, end=b)
        uc.hook_add(UC_HOOK_CODE, on_entry, begin=self.entry, end=self.entry)
        for pc in self.ret_pcs:
            uc.hook_add(UC_HOOK_CODE, on_ret, begin=pc, end=pc)
        uc.hook_add(UC_HOOK_MEM_WRITE, on_write)
        uc.hook_add(UC_HOOK_INTR, on_intr)
        for a, b in self.cov:
            uc.hook_add(UC_HOOK_BLOCK, on_block, begin=a, end=b - 1)
        uc.hook_add(UC_HOOK_INSN_INVALID, on_invalid)
        for pc in self.cpuid_pcs:
            uc.hook_add(UC_HOOK_CODE, on_cpuid, begin=pc, end=pc)
        for pc in self.rdtsc_pcs:
            uc.hook_add(UC_HOOK_CODE, on_rdtsc, begin=pc, end=pc)
        if trace:
            for a, b in self.cov:
                uc.hook_add(UC_HOOK_CODE, on_trace, begin=a, end=b - 1)

        for name, ucr in zip(GPRS, UC_GPR):
            uc.reg_write(ucr, st.regs[name])
        uc.reg_write(X.UC_X86_REG_EFLAGS, st.eflags)
        if any(value is not None for _, value in self.contracts.values()):
            # Opt-in x87 contracts start from a known empty stack. Legacy
            # integer-only runs retain their historical initialization.
            uc.reg_write(X.UC_X86_REG_FPSW, 0)
            uc.reg_write(X.UC_X86_REG_FPTAG, 0xffff)
        uc.reg_write(X.UC_X86_REG_FPCW, FPUCW)
        uc.reg_write(X.UC_X86_REG_MXCSR, MXCSR)

        try:
            uc.emu_start(self.entry, RET_SENTINEL,
                         count=limit or self.insn_limit)
        except UcError as exc:
            if res.status == "ok":
                res.status = f"uc:{exc.errno}"
                res.status_pc = uc.reg_read(X.UC_X86_REG_EIP)
        if res.status == "ok" and not done[0]:
            eip = uc.reg_read(X.UC_X86_REG_EIP)
            if eip != RET_SENTINEL:
                res.status = "limit"
                res.status_pc = eip

        for name, ucr in zip(GPRS, UC_GPR):
            res.regs[name] = uc.reg_read(ucr)
        res.regs["EIP"] = uc.reg_read(X.UC_X86_REG_EIP)
        ef = uc.reg_read(X.UC_X86_REG_EFLAGS)
        res.flags = {n: (ef >> bit) & 1 for n, _, bit in FLAGS}

        for va in sorted(written_pages):
            if va >= EMU_ONLY_BASE:
                continue
            init = res.pages.get(va)
            if init is None:
                init = self.image.read(va, PAGE)
                if len(init) != PAGE:
                    init = init.ljust(PAGE, b"\0")
            try:
                fin = bytes(uc.mem_read(va, PAGE))
            except UcError:
                continue
            if fin != init:
                for i in range(PAGE):
                    if fin[i] != init[i]:
                        res.dirty[va + i] = fin[i]
        return res

    @staticmethod
    def _snap(uc) -> tuple:
        ef = uc.reg_read(X.UC_X86_REG_EFLAGS)
        return (tuple(uc.reg_read(r) for r in UC_GPR),
                tuple((ef >> bit) & 1 for _, _, bit in FLAGS))
