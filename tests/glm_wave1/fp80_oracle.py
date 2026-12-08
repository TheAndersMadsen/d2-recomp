#!/usr/bin/env python3
"""fp80_oracle.py — Unicorn (QEMU softfloat) value evidence for fp80 policies.

Standalone oracle for runtime/src/fp80.c validation (GLM wave 1). Runs authored
32-bit x87 snippets in Unicorn and records delivered result bytes and the x87
status word.

Scope and honesty rules:
  * The self-test first proves the emulator agrees with hand-derived exact
    dyadic VALUES (1/3 at PC24/53/64, sqrt(2), a rounding tie, 0/0 -> real
    indefinite). If the self-test fails the script says UNRELIABLE and exits 1.
  * In this build (Unicorn 2.1.4 / QEMU softfloat) the delivered values are
    checked against exact expectations in the asserted probes, but the x87 status-word exception FLAGS surfaced by
    FNSTSW are incomplete (PE/OE/UE/IE are not reported; see FPUS_PROBE
    cases). Flag policy therefore cannot be proven here; flags come from the
    instruction-specific Intel SDM contracts and explicit software policies instead (docs/reversing/glm/FP80_VALIDATION.md). The status
    word is still recorded for every case.
  * No host float is used anywhere: expectations are exact integer dyadics.

Usage:  python3 tests/glm_wave1/fp80_oracle.py
Exit 0 = self-test passed; artifacts under build/glm-wave1/fp80/oracle.json.
"""
from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

try:
    from unicorn import (Uc, UcError, UC_ARCH_X86, UC_MODE_32, UC_HOOK_INTR,
                         UC_HOOK_MEM_INVALID)
except ModuleNotFoundError:
    # The repo keeps the optional Unicorn dev dependency in build/venv.
    VENV = ROOT / "build/venv/lib"
    cands = sorted(VENV.glob("python*/site-packages"))
    if not cands:
        print("ORACLE UNAVAILABLE: no unicorn module (build/venv missing)")
        raise SystemExit(77)
    sys.path.insert(0, str(cands[-1]))
    try:
        from unicorn import (Uc, UcError, UC_ARCH_X86, UC_MODE_32,
                             UC_HOOK_INTR, UC_HOOK_MEM_INVALID)
    except ModuleNotFoundError as exc:
        print(f"ORACLE UNAVAILABLE: {exc}")
        raise SystemExit(77)

CODE_BASE = 0x40000000
DATA_BASE = 0x41000000
PAGE = 0x1000

# x87 status word bits.
IE, DE, ZE, OE, UE, PE = 0x01, 0x02, 0x04, 0x08, 0x10, 0x20
C0, C1, C2, C3 = 0x0100, 0x0200, 0x0400, 0x4000

BIAS = 16383
EMIN, EMAX = -16382, 16383


def raw80(sign: int, be: int, sig: int) -> bytes:
    assert 0 <= be < 1 << 15 and 0 <= sig < 1 << 64
    return struct.pack("<QH", sig, (sign << 15) | be)


def ext(sign: int, be: int, sig: int) -> bytes:
    return raw80(sign, be, sig)


def pow2(k: int) -> bytes:
    """2^k as extended, k inside the normal range."""
    assert EMIN <= k <= EMAX
    return raw80(0, BIAS + k, 1 << 63)


# ---- tiny x86 assembler (fixed addressing forms only) ---------------------

def m_op(op: int, reg: int, disp: int) -> bytes:
    """modrm mod=00 reg=reg rm=101 (absolute disp32)."""
    return bytes([op, (reg << 3) | 0x05]) + struct.pack("<i", disp)


def fld80(d): return m_op(0xDB, 5, d)      # FLD m80
def fld64(d): return m_op(0xDD, 0, d)      # FLD m64
def fld32(d): return m_op(0xD9, 0, d)      # FLD m32
def fstp80(d): return m_op(0xDB, 7, d)     # FSTP m80
def fstp64(d): return m_op(0xDD, 3, d)     # FSTP m64
def fstp32(d): return m_op(0xD9, 3, d)     # FSTP m32
def fldcw(d): return m_op(0xD9, 5, d)      # FLDCW m16
def fnstcw(d): return m_op(0xD9, 7, d)     # FNSTCW m16
def fnstsw(d): return m_op(0xDD, 7, d)     # FNSTSW m16

FADD_ST0_ST1 = b"\xd8\xc1"      # st0 = st0 + st1
FDIV_ST0_ST1 = b"\xd8\xf1"      # st0 = st0 / st1
FADDP = b"\xde\xc1"             # st1 = st1 + st0, pop
FMULP = b"\xde\xc9"             # st1 = st1 * st0, pop
FDIVP = b"\xde\xf9"             # st1 = st1 / st0, pop
FSQRT = b"\xd9\xfa"
FXCH = b"\xd9\xc9"              # fxch st0, st1
FINIT = b"\xdb\xe3"
INT3 = b"\xcc"

S_CW, S_OP1, S_OP2, S_OP3 = 0x00, 0x10, 0x20, 0x30
S_R1, S_R2, S_R3, S_SW, S_CWR = 0x40, 0x50, 0x60, 0x70, 0x74


def run(cw: int, code: bytes, ops) -> dict:
    out = _run_once(CODE_BASE, DATA_BASE, cw, code, ops)
    if "error" in out:  # layout-sensitive retry; never observed with the hook
        out = _run_once(0x42000000, 0x43000000, cw, code, ops)
    return out


def _run_once(code_base: int, data_base: int, cw: int, code: bytes,
              ops) -> dict:
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    uc.mem_map(code_base, PAGE)
    uc.mem_map(data_base, PAGE)
    data = bytearray(PAGE)
    data[S_CW:S_CW + 2] = struct.pack("<H", cw)
    for slot, img in zip((S_OP1, S_OP2, S_OP3), ops):
        data[slot:slot + len(img)] = img
    uc.mem_write(data_base, bytes(data))

    def at(slot: int) -> int:
        return data_base + slot

    full = (FINIT + fldcw(at(S_CW)) + code +
            fnstsw(at(S_SW)) + fnstcw(at(S_CWR)) + INT3)
    uc.mem_write(code_base, full)

    def on_intr(uc_, signo, user):
        uc_.emu_stop()

    # Workaround for this Unicorn build (2.1.4): with no memory hook
    # installed, the first translated-block fetch intermittently reads
    # unmapped memory after mem_write of the code page (observed
    # deterministic-fail without any hook, deterministic-pass with one).
    # The hook itself is never invoked when everything is mapped.
    def on_bad_mem(uc_, atype, addr, size, value, user):
        return False

    uc.hook_add(UC_HOOK_INTR, on_intr)
    uc.hook_add(UC_HOOK_MEM_INVALID, on_bad_mem)
    try:
        uc.emu_start(code_base, code_base + len(full), timeout=2_000_000)
    except UcError as exc:
        return {"error": str(exc)}
    sw = struct.unpack("<H", uc.mem_read(at(S_SW), 2))[0]
    cwr = struct.unpack("<H", uc.mem_read(at(S_CWR), 2))[0]
    out = {"sw": sw, "cw": cwr}
    for name, slot, n in (("r80", S_R1, 10), ("q", S_R2, 8), ("d", S_R3, 4)):
        out[name] = int.from_bytes(bytes(uc.mem_read(at(slot), n)),
                                   "little")
    return out


def flags(sw: int) -> str:
    names = [(IE, "IE"), (DE, "DE"), (ZE, "ZE"), (OE, "OE"), (UE, "UE"),
             (PE, "PE"), (C0, "C0"), (C1, "C1"), (C2, "C2"), (C3, "C3")]
    return "|".join(n for bit, n in names if sw & bit) or "-"


# ---- exact-integer helpers (no host float) ---------------------------------

def ext_of(num: int, k: int) -> bytes:
    """num*2^k (num exactly representable in extended) as 80-bit bytes."""
    if num == 0:
        return raw80(0, 0, 0)
    while num & 1 == 0:
        num >>= 1
        k += 1
    blen = num.bit_length()
    e = k + blen - 1
    if e >= EMIN:
        shift = 64 - blen
        if shift < 0:
            raise ValueError("normal, >64 significant bits")
        return raw80(0, e + BIAS, num << shift)
    shift = k - (1 - BIAS - 63)
    if shift >= 0:
        if (num << shift).bit_length() > 64:
            raise ValueError("denormal, >64 significant bits")
        return raw80(0, 0, num << shift)
    if (num >> -shift) << -shift != num:
        raise ValueError("denormal, bits lost")
    return raw80(0, 0, num >> -shift)


def r80_int(b: bytes) -> int:
    """10 raw bytes as one integer se:sig (for comparisons)."""
    return int.from_bytes(b, "little")


# ---- experiments -----------------------------------------------------------

def build_cases():
    cases = []
    A = lambda s: DATA_BASE + s   # noqa: E731 - absolute data address

    def case(name, cw, code, ops, note="", expect=None, group=""):
        cases.append({"name": name, "cw": cw, "code": code, "ops": ops,
                      "note": note, "expect": expect, "group": group})

    one, three = ext_of(1, 0), ext_of(3, 0)

    # ---- self-test: exact hand-derived values -----------------------------
    for cw, pc, sig in ((0x037F, 64, 0xAAAAAAAAAAAAAAAB),
                        (0x027F, 53, 0xAAAAAAAAAAAAA800),
                        (0x007F, 24, 0xAAAAAB0000000000)):
        code = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FDIVP + fstp80(A(S_R1))
        case(f"selftest_third_pc{pc}", cw, code, [one, three],
             "1/3 rounded at PC must equal the known significand",
             expect=r80_int(raw80(0, BIAS - 2, sig)), group="selftest")
    zero = ext_of(0, 0)
    code = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FDIVP + fstp80(A(S_R1))
    case("selftest_zero_div_zero", 0x037F, code, [zero, zero],
         "0/0 delivers real indefinite (sign 1, exp 7FFF, C000...)",
         expect=r80_int(raw80(1, 0x7FFF, 0xC000000000000000)), group="selftest")
    a = ext(0, BIAS, 0x8000000000000001)   # 1 + 2^-63
    b = pow2(-64)
    code = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FADD_ST0_ST1 + fstp80(A(S_R1))
    case("selftest_tie_even", 0x037F, code, [a, b],
         "(1+2^-63)+2^-64 exact tie rounds up to even 1+2^-62",
         expect=r80_int(raw80(0, BIAS, 0x8000000000000002)), group="selftest")
    two = ext_of(1, 1)
    code = fld80(A(S_OP1)) + FSQRT + fstp80(A(S_R1))
    case("selftest_sqrt2", 0x037F, code, [two],
         "FSQRT(2) equals the exact isqrt-derived 64-bit significand",
         expect=pack_sqrt(2, 0, 64, "rn"), group="selftest")
    # FPUS_PROBE: documents the flag gap of this build (no assertion).
    code = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FDIVP + fstp80(A(S_R1))
    case("fpus_probe_inexact_div", 0x037F, code, [one, three],
         "1/3 is inexact; this build reports no PE (flag gap, recorded)",
         group="fpus")
    big = ext(0, 16383 + 16000, 1 << 63)
    code = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FMULP + fstp80(A(S_R1))
    case("fpus_probe_overflow_mul", 0x037F, code, [big, big],
         "2^32000 overflows to +inf; this build reports no OE", group="fpus")
    neg1 = ext(1, BIAS, 1 << 63)
    code = fld80(A(S_OP1)) + FSQRT + fstp80(A(S_R1))
    case("fpus_probe_sqrt_neg", 0x037F, code, [neg1],
         "FSQRT(-1) is invalid; this build reports no IE", group="fpus")

    # ---- policy 1: tininess detected after rounding (extended) ------------
    # FDIVP with b = 2^100 and a = ext(0,100,sig): the exact quotient is
    # q = sig*2^-16446, i.e. the boundary subnormal binade [2^-16383,2^-16382).
    def q_case(name, cw, sig, note):
        a = ext(0, 100, sig)
        code = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FDIVP + fstp80(A(S_R1))
        case(name, cw, code, [a, pow2(100)], note, group="p1_tininess")

    q_case("p1_tie_exact_pc64", 0x037F, (1 << 64) - 1,
           "q=(2^64-1)*2^-16446: exact tie between max subnormal and "
           "min normal at PC64; ties-to-even -> min normal")
    q_case("p1_max_sub_exact_pc64", 0x037F, (1 << 64) - 2,
           "q = max subnormal exactly: tiny and exact (no UE per SDM)")
    q_case("p1_below_tie_inexact_pc64", 0x037F, (1 << 64) - 3,
           "q below the tie, inexact: exact half-quantum tie -> even below")
    q_case("p1_tie_exact_pc53", 0x027F, (1 << 64) - 1,
           "same tie at PC53: the 53-bit unbounded rounding reaches the "
           "min normal, so UE must stay clear (SDM 4.9.1.5)")
    # deep subnormal, exact: dividing the denormal 3*2^-16442 by one.
    a_den = ext(0, 0, 0x18)
    code = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FDIVP + fstp80(A(S_R1))
    case("p1_deep_exact_pc64", 0x037F, code, [a_den, ext_of(1, 0)],
         "3*2^-16442 delivered through FDIV: exact at PC64",
         expect=r80_int(raw80(0, 0, 0x18)), group="p1_tininess")
    case("p1_deep_exact_pc53", 0x027F, code, [a_den, ext_of(1, 0)],
         "same value at PC53: relative lattice -> exact 0x18; "
         "format lattice -> 0", group="p1_tininess")

    # ---- policy 2: reduced-PC subnormal delivery lattice -------------------
    code_mul = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FMULP + fstp80(A(S_R1))
    code_div = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FDIVP + fstp80(A(S_R1))
    # 1.5*2^-8195 = ext(0, 8188, 0xC000000000000000)
    a15 = ext(0, 8188, 0xC000000000000000)
    # q = 3*2^-16443 (two significant bits, deep subnormal)
    case("p2_mul_deep_exact_3_pc53", 0x027F, code_mul,
         [a15, pow2(-8247)],
         "1.5*2^-16442 at PC53: relative -> exact sig 0x0C; format -> 0",
         group="p2_lattice")
    case("p2_mul_deep_exact_3_pc24", 0x007F, code_mul,
         [a15, pow2(-8247)],
         "1.5*2^-16442 at PC24: relative -> exact; format -> 0",
         group="p2_lattice")
    case("p2_mul_deep_exact_3_pc64", 0x037F, code_mul,
         [a15, pow2(-8247)],
         "1.5*2^-16442 at PC64 (control: format lattice, exact)",
         expect=r80_int(raw80(0, 0, 0xC)), group="p2_lattice")
    # (2^54+1)*2^-16493: needs exactly one 53-relative rounding
    # a = (2^54+1)*2^9*2^(100-16446)... value_a = (2^63+2^9)*2^(100-16446)
    #   = (2^54+1)*2^(9+100-16446); /2^156 -> q = (2^54+1)*2^-16493.
    case("p2_div_deep_inexact_pc53", 0x027F, code_div,
         [ext(0, 100, 0x8000000000000200), pow2(156)],
         "(2^54+1)*2^-16493 at PC53: relative -> 2^54*2^-16493 (tie even); "
         "format -> 0", group="p2_lattice")
    case("p2_div_deep_inexact_pc24", 0x007F, code_div,
         [ext(0, 100, 0x8000000000000200), pow2(156)],
         "(2^54+1)*2^-16493 at PC24: one 24-relative rounding",
         group="p2_lattice")
    # Lattice-formula probes from the other side (values exact on the
    # emin-anchored p-bit lattice must be delivered exactly):
    # q = 3*2^-16433 (exact on the PC53 lattice, quantum 2^-16434)
    case("p2_mul_exact_on_pc53_lattice", 0x027F, code_mul,
         [a15, pow2(-8238)],
         "1.5*2^-16433 is a multiple of 2^-16434: exact sig 0x1800",
         expect=r80_int(raw80(0, 0, 0x1800)), group="p2_lattice")
    # q = 3*2^-16404 (exact on the PC24 lattice, quantum 2^-16405)
    case("p2_mul_exact_on_pc24_lattice", 0x007F, code_mul,
         [a15, pow2(-8209)],
         "1.5*2^-16404 is a multiple of 2^-16405: exact sig 3<<40",
         expect=r80_int(raw80(0, 0, 3 << 40)), group="p2_lattice")
    # q = 2^-16445 (the minimum subnormal) at PC24: quantum 2^-16405
    # rounds it to zero in RN.
    case("p2_mul_min_sub_pc24", 0x007F, code_mul,
         [pow2(-8222), pow2(-8223)],
         "2^-16445 at PC24: one 2^-40 of a quantum -> 0",
         expect=r80_int(raw80(0, 0, 0)), group="p2_lattice")
    case("p2_mul_min_sub_pc53", 0x027F, code_mul,
         [pow2(-8222), pow2(-8223)],
         "2^-16445 at PC53: 2^-11 of a quantum -> 0",
         expect=r80_int(raw80(0, 0, 0)), group="p2_lattice")
    case("p2_mul_min_sub_pc64", 0x037F, code_mul,
         [pow2(-8222), pow2(-8223)],
         "2^-16445 at PC64: exact minimum subnormal",
         expect=r80_int(raw80(0, 0, 1)), group="p2_lattice")
    # subnormal result that needs rounding at PC24: q = (2^24+1)*2^-16440
    # (sig 2^63+2^39 = 2^39*(2^24+1), /2^133): 24-relative rounds the exact
    # half-way significand up to 2^24 -> 2^-16416 (denormal sig 2^29);
    # the format lattice (quantum 2^-16405) rounds to 0.
    case("p2_div_sub_r24_pc24", 0x007F, code_div,
         [ext(0, 100, 0x8000000000000000 | (1 << 39)), pow2(133)],
         "(2^24+1)*2^-16440 at PC24: relative -> sig 2^29; format -> 0",
         group="p2_lattice")

    # ---- policy 3: NaN selection -------------------------------------------
    qn_neg = ext(1, 0x7FFF, 0xC000000000000007)
    qn_pos = ext(0, 0x7FFF, 0xC000000000000007)
    qn_small = ext(0, 0x7FFF, 0xC000000000000001)
    qn_big = ext(1, 0x7FFF, 0xC0000000000000FF)
    sn_neg = ext(1, 0x7FFF, 0x8000000000000077)
    sn_pos = ext(0, 0x7FFF, 0x8000000000000077)

    def nan_case(name, code, ops, note):
        case(name, 0x037F, code + fstp80(A(S_R1)), ops, note, group="p3_nan")

    nan_case("p3_qq_equal_st0neg",
             fld80(A(S_OP1)) + fld80(A(S_OP2)) + FADD_ST0_ST1, [qn_neg, qn_pos],
             "FADD ST0,ST1 with st0=negQN, st1=posQN, equal payload")
    nan_case("p3_qq_equal_st0pos",
             fld80(A(S_OP1)) + fld80(A(S_OP2)) + FADD_ST0_ST1, [qn_pos, qn_neg],
             "same, operand order swapped")
    nan_case("p3_qq_equal_fdivp",
             fld80(A(S_OP1)) + fld80(A(S_OP2)) + FDIVP, [qn_neg, qn_pos],
             "FDIVP ST1,ST0 (dest st1 = posQN) with equal payloads")
    nan_case("p3_qq_equal_mul",
             fld80(A(S_OP1)) + fld80(A(S_OP2)) + FMULP, [qn_pos, qn_neg],
             "FMULP dest st1 = negQN with equal payloads")
    nan_case("p3_ss_equal",
             fld80(A(S_OP1)) + fld80(A(S_OP2)) + FADD_ST0_ST1, [sn_neg, sn_pos],
             "two equal-payload SNaNs, opposite signs")
    nan_case("p3_qq_larger_sig",
             fld80(A(S_OP1)) + fld80(A(S_OP2)) + FADD_ST0_ST1, [qn_small, qn_big],
             "control: larger significand wins (SDM Table 4-8)",
             )
    nan_case("p3_qs",
             fld80(A(S_OP1)) + fld80(A(S_OP2)) + FADD_ST0_ST1, [qn_pos, sn_neg],
             "control: SNaN+QNaN -> the QNaN (Table 4-8)")
    nan_case("p3_sqrt_qnan", fld80(A(S_OP1)) + FSQRT, [qn_neg],
             "FSQRT of a QNaN returns it quieted")

    # ---- policy 4: FST/FSTP of a denormal extended source ------------------
    dnorm = ext(0, 0, 1)                        # min ext subnormal
    dnorm_j = ext(0, 0, 0x8000000000000000)     # 2^-16382 (J set, exp 0)
    code = fld80(A(S_OP1)) + fstp64(A(S_R2))
    case("p4_fstp_m64_denormal", 0x037F, code, [dnorm],
         "FSTP m64 of ext denormal (no DE per FST text; flags unobservable)", group="p4_de")
    case("p4_fstp_m64_jbit_denormal", 0x037F, code, [dnorm_j],
         "FSTP m64 of 2^-16382 (pseudo-denormal encoding)", group="p4_de")
    code = fld80(A(S_OP1)) + fstp32(A(S_R3))
    case("p4_fstp_m32_denormal", 0x037F, code, [dnorm],
         "FSTP m32 of ext denormal", group="p4_de")
    code = fld80(A(S_OP1)) + fstp80(A(S_R1))
    case("p4_fstp_m80_denormal", 0x037F, code, [dnorm],
         "FSTP m80 (non-arithmetic): exact bit copy expected",
         expect=r80_int(dnorm), group="p4_de")
    code = fld64(A(S_OP1)) + fstp80(A(S_R1))
    case("p4_fld_m64_subnormal", 0x037F, code,
         [struct.pack("<Q", 1)],
         "FLD m64 of the min binary64 subnormal (value check)",
         expect=r80_int(ext(0, BIAS - 1074, 1 << 63)), group="p4_de")
    code = fld80(A(S_OP1)) + fld80(A(S_OP2)) + FADD_ST0_ST1 + fstp80(A(S_R1))
    case("p4_fadd_denormal_value", 0x037F, code, [dnorm, one],
         "1 + 2^-16445 rounds to 1 (the exact sum needs 16446 bits)",
         expect=r80_int(ext(0, BIAS, 1 << 63)), group="p4_de")

    # ---- FSQRT matrix (value expectations from exact isqrt) ----------------
    four = ext_of(1, 2)
    odd_sq = ext_of(((1 << 31) - 1) ** 2, 0)     # 63 significant bits
    neg0 = ext(1, 0, 0)
    pinf = ext(0, 0x7FFF, 1 << 63)
    snan = ext(0, 0x7FFF, 0x8000000000000001)

    for cw, pc in ((0x037F, 64), (0x027F, 53), (0x007F, 24)):
        for rcname, rcbits in (("rn", 0), ("rd", 0x400), ("ru", 0x800),
                               ("rz", 0xC00)):
            code = fld80(A(S_OP1)) + FSQRT + fstp80(A(S_R1))
            case(f"sqrt2_pc{pc}_{rcname}", cw | rcbits, code, [two],
                 "sqrt(2), one rounding at PC",
                 expect=pack_sqrt(2, 0, pc, rcname), group="sqrt")
            case(f"sqrt4_pc{pc}_{rcname}", cw | rcbits, code, [four],
                 "sqrt(4)=2 exact", expect=r80_int(pow2(1)), group="sqrt")
            odd_sq = ext_of(((1 << 31) - 1) ** 2, 0)  # 63 significant bits
            r = (1 << 31) - 1
            case(f"sqrt_oddsq_pc{pc}_{rcname}", cw | rcbits, code, [odd_sq],
                 "sqrt((2^31-1)^2) exact integer",
                 expect=r80_int(ext_of(r, 0)) if pc >= 31 else None,
                 group="sqrt")
    for name, op, note, expect in (
            ("sqrt_neg1", neg1, "FSQRT(-1): IE + real indefinite",
             r80_int(raw80(1, 0x7FFF, 0xC000000000000000))),
            ("sqrt_neg0", neg0, "FSQRT(-0) = -0, no IE", r80_int(neg0)),
            ("sqrt_pinf", pinf, "FSQRT(+inf) = +inf", r80_int(pinf)),
            ("sqrt_snan", snan, "FSQRT(SNaN): quieted, payload kept",
             r80_int(raw80(0, 0x7FFF, 0xC000000000000001))),
            ("sqrt_denorm", dnorm,
             "FSQRT(min ext subnormal) = 2^-8222.5 rounded at 64 bits",
             pack_sqrt(1, 1 - BIAS - 63, 64, "rn")),
            ("sqrt_jbit_denorm", dnorm_j,
             "FSQRT(2^-16382 pseudo-denormal) = 2^-8191 exactly",
             pack_sqrt(1, -16382, 64, "rn"))):
        code = fld80(A(S_OP1)) + FSQRT + fstp80(A(S_R1))
        case(name, 0x037F, code, [op], note, expect=expect, group="sqrt")
        exp53 = pack_sqrt(1, 1 - BIAS - 63, 53, "rn") \
            if name == "sqrt_denorm" else None
        case(name + "_pc53", 0x027F, code, [op], note, expect=exp53,
             group="sqrt")

    return cases


# ---- exact rounding/packing of expected values ------------------------------

def isqrt_scaled(n: int, bits_after: int):
    """(floor_sqrt(n * 2^(2*bits_after)), remainder != 0)."""
    m = n << (2 * bits_after)
    r = math_isqrt(m)
    return r, m - r * r


def math_isqrt(m: int) -> int:
    import math
    return math.isqrt(m)


def round_sig(num: int, k: int, prec: int, rc: str):
    """Round num*2^k (num>0) to prec significant bits, rc in rn/rd/ru/rz.

    Returns (sig, exp) with sig an integer of exactly <= prec bits
    (normalized: bit_length == prec unless the value rounds up to a power of
    two) and exp such that the value is sig * 2^exp. Assumes num > 0.
    """
    blen = num.bit_length()
    drop = blen - prec
    if drop <= 0:
        return num, k
    kept = num >> drop
    rem = num & ((1 << drop) - 1)
    half = 1 << (drop - 1)
    inc = False
    if rem:
        if rc == "rn":
            inc = rem > half or (rem == half and (kept & 1))
        elif rc == "ru":
            inc = True
    if inc:
        kept += 1
        if kept.bit_length() > prec:
            kept >>= 1
            return kept, k + drop + 1
    return kept, k + drop


def pack_normal(sig: int, k: int) -> int:
    """Pack positive sig*2^k (sig <= 64 bits) as raw 80-bit int, denormalizing
    exactly when below emin (assumes sig has no trailing zeros)."""
    while sig & 1 == 0:
        sig >>= 1
        k += 1
    blen = sig.bit_length()
    e = k + blen - 1
    if e >= EMIN:
        return r80_int(raw80(0, e + BIAS, sig << (64 - blen)))
    shift = k - (1 - BIAS - 63)
    if shift >= 0:
        return r80_int(raw80(0, 0, sig << shift))
    assert (sig >> -shift) << -shift == sig, "denormalization loses bits"
    return r80_int(raw80(0, 0, sig >> -shift))


def pack_sqrt(num: int, k: int, prec: int, rc: str) -> int:
    """Expected FSQRT value of num*2^k rounded to prec bits (num > 0).

    Make k even (fold one factor 2 into num), then S = isqrt(num << 2F)
    approximates sqrt(num)*2^F with error < 1 ulp at 2^F; value =
    S * 2^(k/2 - F) and F guard bits beyond the rounding position make the
    floor safe for every rounding direction.
    """
    if k & 1:
        num <<= 1
        k -= 1
    f = prec + 32
    S = math_isqrt(num << (2 * f))
    sig, exp = round_sig(S, k // 2 - f, prec, rc)
    return pack_normal(sig, exp)


# ---- driver -----------------------------------------------------------------

def analyze(cases):
    results = []
    for c in cases:
        try:
            out = run(c["cw"], c["code"], c["ops"])
        except Exception as exc:  # noqa: BLE001 — record and continue
            out = {"error": f"{type(exc).__name__}: {exc}"}
        row = dict(c)
        row.pop("code")
        row["result"] = out
        results.append(row)
    return results


def main() -> int:
    outdir = ROOT / "build/glm-wave1/fp80"
    outdir.mkdir(parents=True, exist_ok=True)
    cases = build_cases()
    results = analyze(cases)

    ok = True
    checked = 0
    print(f"oracle: unicorn {__import__('unicorn').__version__}, "
          f"{len(results)} experiments\n")
    for r in results:
        out = r["result"]
        name = r["name"]
        if "error" in out:
            print(f"{name:30s} ERROR {out['error']}")
            ok = False
            continue
        line = f"{name:30s} r80={out['r80']:020x} sw={out['sw']:04x}"
        if r["expect"] is not None:
            checked += 1
            good = out["r80"] == r["expect"]
            line += f" expect={r['expect']:020x} {'OK' if good else 'MISMATCH'}"
            if not good:
                ok = False
        print(line)
    print()
    doc = {
        "unicorn": __import__("unicorn").__version__,
        "all_expectations_ok": ok,
        "expected_checked": checked,
        "results": [
            {"name": r["name"], "cw": r["cw"], "group": r["group"],
             "note": r["note"], "ops": [o.hex() for o in r["ops"]],
             "expect": r["expect"], "r80": r["result"].get("r80"),
             "q": r["result"].get("q"), "d": r["result"].get("d"),
             "sw": r["result"].get("sw")}
            for r in results],
    }
    path = outdir / "oracle.json"
    path.write_text(json.dumps(doc, indent=1))
    print(f"selftest+expectations: {'OK' if ok else 'FAIL'} "
          f"({checked} value assertions); wrote {path}")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
