#!/usr/bin/env python3
"""pcodelift.py — d2-recomp M1 production lifter: Ghidra raw P-code -> C11.

Successor of the M0 emit-model spike (lift_poc.py). Input is the raw
instruction-level P-code JSON written by tools/ghidra/export_pcode.py —
either whole-document JSON or JSONL with one function object per line.
Output is C11 in the runtime shape the spike proved (ARCHITECTURE §4–5):

  * one emitted C function per recovered Ghidra function:
        void f_00401010(d2r_cpu *c)
  * register file = the byte array inside d2r_cpu (runtime/include/d2r/cpu.h),
    indexed by Ghidra x86 register-space offset — AL/AH/AX/EAX aliasing and
    the 1-byte flag registers come free with LE get/put helpers,
  * ram space goes through d2r_load/d2r_store (address_space.h) carrying the
    original opcode address (pc) for trap reports,
  * unique space = a per-function local byte array `uint8_t u[N]`. Ghidra's
    unique offsets live in a sparse global pool (0x18000..0x86000 even for
    tiny functions), so the lifter remaps the offsets a function actually
    uses to a dense 0..N — stack frames stay small. Overlapping unique
    varnodes (Sleigh truncations at offset+k) are packed as clusters, so
    aliasing is preserved exactly,
  * emulated stack in the arena (ESP), native C call per emulated call,
    RETURN -> plain `return;` (raw x86 p-code already contains the CALL push
    and the RET pop: INT_SUB/STORE of the return address, LOAD into EIP and
    INT_ADD on ESP — lifting those ops as-is keeps the model honest),
  * BRANCH/CBRANCH to in-function targets -> goto L<pc>_<seq> labels; BRANCH
    to another recovered function -> tail call `f_X(c); return;`;
    CALLIND/BRANCHIND -> d2r_dispatch() through the generated {addr -> fn}
    table (targets.c), or a switch when the dump carries `jumptables`,

Every unrecoverable semantic edge traps loudly via d2r_trap naming the
original pc; the lift report counts lifted / hooked / trapped ops.

Control flow (docs/reversing/LIFTER.md §2): p-code-relative branches
resolve to op index `current + sext(constant)` within the instruction (one
past its last op = fall through; Ghidra emulate.cc semantics, DT-001); an
instruction whose architectural successor is not the next listed op gets an
explicit goto / out-of-body transfer unless the gap is image-proven NOP
padding (DT-003); a function whose entry is not its lowest address starts
with a goto to the entry (DT-002).

Op coverage: every op of the x86:LE:32 raw stream. Values <= 8 bytes are
uint64_t, 9..16 bytes (x87 tbyte, XMM) d2r_u128; integer varnodes of
17..64 bytes (Ghidra's wider temporaries, e.g. the 32-byte ones PALIGNR is
modelled on) are little-endian byte arrays lowered to the d2rw_* helpers
(WIDE_PREAMBLE), so no body without such a varnode changes. Floats: 4 = float, 8 =
double, 10 = x87 extended approximated in double by default. Opt-in
--x87 fp80 uses the bounded integer bridge (see LIFTER.md); default
rounding follows guest RC and arithmetic results follow x86 NaN rules
(DT-011). CALLOTHER ids are named from Ghidra's x86 userop table: LOCK/
UNLOCK -> a process spinlock, cpuid_* / rdtsc -> runtime, x87 transcendental
userops -> libm, swi (INT n) -> d2r_interrupt (the Windows exception),
IN/OUT -> d2r_privileged, segment -> flat base. Flags Ghidra leaves unmodelled are
synthesized where architectural: packed eflags bit 1 (DT-007), AF for
add/sub/logic, the x87 TOP field of FPUStatusWord (DT-010). Shift counts >=
the width follow P-code (0 / sign fill), never C UB; division by zero
traps; INT_MIN / -1 wraps.

DT-013 corrects a verified x86 SLEIGH SHR flag pattern: count zero preserves
OF and count one takes the original sign bit. The correction matches the
instruction's operand/count/flag dataflow and checks image bytes when present;
it does not change generic P-code shifts or undefined-flag choices.

INDIRECT lifts as a plain copy of its input (raw-p-code meaning: "this value
unless the call clobbered it" — the clobber, if any, is written explicitly by
the clobbering instruction's own ops). Legacy op names are accepted as
aliases (INT_SHL->INT_LEFT, INT_NEG->INT_NEGATE, BOOL_NEG->BOOL_NEGATE).

Usage:
    # fib end-to-end: lift + PE-backed harness into build/lift_fib/
    python3 tools/recomp/pcodelift.py build/fib_pcode.json -o build/lift_fib/ \
        --image build/fib.exe --entry 0x401000 --result 0x402000 --expect 55
    cc -std=c11 -O1 -Wall -Wextra -fno-strict-aliasing -Iruntime/include -o \
        build/lift_fib/fib build/lift_fib/*.c runtime/src/cpu.c \
        runtime/src/address_space.c -lm
    build/lift_fib/fib

    # whole-module syntax check (JSONL from the Ghidra exporter)
    python3 tools/recomp/pcodelift.py build/ghidra/game114b_pcode.jsonl \
        -o build/lift_game/ --check

    # library mode: single TU, functions only
    python3 tools/recomp/pcodelift.py in.json -o out.c --select 0x401000
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from collections import Counter
from pathlib import Path
from typing import NamedTuple

sys.path.insert(0, str(Path(__file__).parent))

# --------------------------------------------------------------------------
# Emission constants (x86:LE:32; matches runtime/include/d2r/cpu.h)
# --------------------------------------------------------------------------

REG_FILE_SIZE = 0x2000
EFLAGS_OFF = 0x280   # packed eflags (pushfd/popfd)
CF_OFF, AF_OFF, OF_OFF = 0x200, 0x204, 0x20B
FPUSW_OFF = 0x10A2   # FPUStatusWord
ST_OFF = 0x1100      # ST0; ST(i) = ST_OFF + 0x10 * i (10 bytes each)
ESP_OFF = 16     # Ghidra x86 register-space offset of ESP
EIP_OFF = 644    # ...and of EIP (0x284)

# x86 flags are one byte each at 0x200 (CF) .. 0x215 (ID); liveness tracks
# the whole block as a bit mask, bit k = register byte 0x200 + k (§11)
FLAG_LO, FLAG_HI = 0x200, 0x220
ALL_FLAGS = (1 << (FLAG_HI - FLAG_LO)) - 1
AF_BIT = 1 << (AF_OFF - FLAG_LO)
OF_BIT = 1 << (OF_OFF - FLAG_LO)
# C helpers whose evaluation can trap or touch state: an expression that
# calls one is never dropped, even when the flag it computes is dead
EFFECT_HELPERS = ("d2r_load", "d2r_div", "d2r_sdiv", "d2r_rem", "d2r_srem",
                  "d2r_cpuid", "d2r_trap", "d2r_callother", "d2r_rdtsc")


def flag_mask(vn: dict | None) -> int:
    """Flag bytes a register varnode overlaps, as a liveness bit mask."""
    if not vn or vn.get("space") != "register":
        return 0
    lo = max(vn["offset"], FLAG_LO)
    hi = min(vn["offset"] + vn["size"], FLAG_HI)
    return ((1 << (hi - lo)) - 1) << (lo - FLAG_LO) if lo < hi else 0

STACK_TOP = 0x00090000
MEM_SIZE = 0x00500000
ENTRY_RET_SENTINEL = 0xDEADBEEF

CCFLAGS = ["-std=c11", "-O1", "-Wall", "-Wextra", "-fno-strict-aliasing"]

OP_ALIASES = {                      # legacy/alternate mnemonics -> canonical
    "INT_SHL": "INT_LEFT",
    "INT_NEG": "INT_NEGATE",
    "BOOL_NEG": "BOOL_NEGATE",
}

FLOAT_UNARY = {                     # mnemonic -> (float fn, double fn)
    "FLOAT_NEG": ("-", "-"),
    "FLOAT_ABS": ("fabsf", "fabs"),
    "FLOAT_SQRT": ("sqrtf", "sqrt"),
    "FLOAT_CEIL": ("ceilf", "ceil"),
    "FLOAT_FLOOR": ("floorf", "floor"),
    "FLOAT_ROUND": ("roundf", "round"),
    # Ghidra's ROUND (x86 ROUNDSS/SD): ties behavior is unspecified in the
    # P-code manual; we use C round() = ties away from zero (same as
    # FLOAT_ROUND). 80-bit inputs hook to d2r_x87_todo instead.
    "ROUND": ("roundf", "round"),
    "FLOAT_NAN": ("isnan", "isnan"),
}
FLOAT_BINARY = {                    # mnemonic -> C operator
    "FLOAT_ADD": "+", "FLOAT_SUB": "-", "FLOAT_MULT": "*", "FLOAT_DIV": "/",
    "FLOAT_EQUAL": "==", "FLOAT_NOTEQUAL": "!=", "FLOAT_LESS": "<",
    "FLOAT_LESSEQUAL": "<=",
}

# pure integer ops the lifter constant-folds when every input is a const
# (keeps patterns like INT_LESS x, 0 from emitting always-false C compares)
FOLDABLE_OPS = {
    "INT_ADD", "INT_SUB", "INT_MULT", "INT_AND", "INT_OR", "INT_XOR",
    "INT_LEFT", "INT_RIGHT", "INT_SRIGHT", "INT_EQUAL", "INT_NOTEQUAL",
    "INT_LESS", "INT_LESSEQUAL", "INT_SLESS", "INT_SLESSEQUAL",
    "INT_CARRY", "INT_SCARRY", "INT_SBORROW", "INT_ZEXT", "INT_SEXT",
    "INT_NEGATE", "INT_2COMP", "BOOL_NEGATE", "BOOL_AND", "BOOL_OR",
    "BOOL_XOR", "POPCOUNT", "LZCOUNT", "PIECE", "SUBPIECE",
}


def _sext(v: int, size: int) -> int:
    sign = 1 << (8 * size - 1)
    return (v ^ sign) - sign


def _u(v: int, size: int) -> int:
    return v & ((1 << (8 * size)) - 1)


def fold_const_op(mnem: str, ins: list, out_size: int) -> int | None:
    """Evaluate a pure op over const inputs; None when folding does not
    apply (width mismatch mirrors the runtime-emission path)."""
    a = _u(ins[0]["offset"], ins[0]["size"])
    b = _u(ins[1]["offset"], ins[1]["size"]) if len(ins) > 1 else 0
    size = ins[0]["size"]
    if size > 8 or (len(ins) > 1 and ins[1]["size"] != size):
        return None
    if mnem == "INT_ADD":
        return _u(a + b, size)
    if mnem == "INT_SUB":
        return _u(a - b, size)
    if mnem == "INT_MULT":
        return _u(a * b, size)
    if mnem == "INT_AND":
        return a & b
    if mnem == "INT_OR":
        return a | b
    if mnem == "INT_XOR":
        return a ^ b
    if mnem == "INT_LEFT":
        return _u(a << b, size) if b < size * 8 else 0
    if mnem == "INT_RIGHT":
        return a >> b if b < size * 8 else 0
    if mnem == "INT_SRIGHT":
        return _u(_sext(a, size) >> min(b, size * 8 - 1), size)
    if mnem == "INT_EQUAL":
        return int(a == b)
    if mnem == "INT_NOTEQUAL":
        return int(a != b)
    if mnem == "INT_LESS":
        return int(a < b)
    if mnem == "INT_LESSEQUAL":
        return int(a <= b)
    if mnem == "INT_SLESS":
        return int(_sext(a, size) < _sext(b, size))
    if mnem == "INT_SLESSEQUAL":
        return int(_sext(a, size) <= _sext(b, size))
    if mnem == "INT_CARRY":
        return ((a + b) >> (size * 8)) & 1
    if mnem == "INT_SCARRY":
        return ((~(a ^ b)) & (a ^ _u(a + b, size))) >> (size * 8 - 1) & 1
    if mnem == "INT_SBORROW":
        return ((a ^ b) & (a ^ _u(a - b, size))) >> (size * 8 - 1) & 1
    if mnem == "INT_ZEXT":
        return _u(a, out_size)
    if mnem == "INT_SEXT":
        return _u(_sext(a, size), out_size)
    if mnem == "INT_NEGATE":
        return _u(~a, size)
    if mnem == "INT_2COMP":
        return _u(-a, size)
    if mnem == "BOOL_NEGATE":
        return int(a == 0)
    if mnem == "BOOL_AND":
        return a & b
    if mnem == "BOOL_OR":
        return a | b
    if mnem == "BOOL_XOR":
        return a ^ b
    if mnem == "POPCOUNT":
        return bin(a).count("1")
    if mnem == "LZCOUNT":
        return size * 8 - a.bit_length()
    if mnem == "PIECE":
        return _u((a << (ins[1]["size"] * 8)) | b, out_size)
    if mnem == "SUBPIECE":
        return _u(a >> (b * 8), out_size) if b < 8 else 0
    return None


class LiftError(Exception):
    pass


# --------------------------------------------------------------------------
# Wide (> 16-byte) integer varnodes
# --------------------------------------------------------------------------
# The value model has no C scalar wider than d2r_u128, but Ghidra's x86
# Sleigh models a few SSE data moves as arithmetic on wider temporaries:
# SSSE3 `palignr xmm_d, xmm_s, n` is
#     t = (zext(xmm_d) << 128) | zext(xmm_s);  xmm_d = t >> (8 * n)
# over 32-byte unique varnodes. Such a value is a little-endian byte array
# in the unique file (the big_loc/move_big byte paths already copy it) and
# every integer op over one lowers to a d2rw_* helper. A translation unit
# carries the helpers one of its bodies used (FuncLifter.wide_helpers,
# wide_preamble()); a body without a > 16-byte integer varnode never takes
# this path (FuncLifter.wide_op), so its output does not change.
WIDE_MAX = 64                     # bytes; wider varnodes still trap
WIDE_OPS = frozenset((
    "INT_ZEXT", "INT_SEXT", "PIECE", "SUBPIECE",
    "INT_ADD", "INT_SUB", "INT_MULT", "INT_AND", "INT_OR", "INT_XOR",
    "INT_LEFT", "INT_RIGHT", "INT_SRIGHT",
    "INT_EQUAL", "INT_NOTEQUAL", "INT_LESS", "INT_LESSEQUAL",
    "INT_SLESS", "INT_SLESSEQUAL", "INT_CARRY", "INT_SCARRY", "INT_SBORROW",
    "INT_NEGATE", "INT_2COMP", "POPCOUNT", "LZCOUNT",
    "BOOL_NEGATE", "BOOL_AND", "BOOL_OR", "BOOL_XOR",
    "INT_DIV", "INT_SDIV", "INT_REM", "INT_SREM",     # stay explicit traps
))

# name -> (helpers it calls, definition). Every helper is safe when `dst`
# overlaps `a`/`b`: byte i is computed before byte i is written, and the
# multi-pass ones (mul, shift) work in a private array.
WIDE_HELPERS = (
    ("d2rw_zext", (), r"""
static inline void d2rw_zext(uint8_t *dst, uint32_t n, const uint8_t *src,
                             uint32_t sn) {
    memmove(dst, src, sn);
    memset(dst + sn, 0, n - sn);
}"""),
    ("d2rw_sext", (), r"""
static inline void d2rw_sext(uint8_t *dst, uint32_t n, const uint8_t *src,
                             uint32_t sn) {
    memmove(dst, src, sn);
    memset(dst + sn, (sn && (src[sn - 1] & 0x80u)) ? 0xFFu : 0u, n - sn);
}"""),
    ("d2rw_subpiece", (), r"""
static inline void d2rw_subpiece(uint8_t *dst, uint32_t n, const uint8_t *a,
                                 uint32_t an, uint64_t pos) {
    uint64_t k;
    memset(dst, 0, n);
    if (pos >= an) return;
    k = an - pos;
    if (k > n) k = n;
    memmove(dst, a + pos, (size_t)k);
}"""),
    ("d2rw_logic", (), r"""
static inline void d2rw_logic(uint8_t *dst, const uint8_t *a, const uint8_t *b,
                              uint32_t n, int op) {   /* 0 and, 1 or, 2 xor */
    uint32_t i;
    for (i = 0; i < n; i++) {
        uint8_t x = a[i], y = b[i];
        dst[i] = (uint8_t)(op == 0 ? (x & y) : (op == 1 ? (x | y) : (x ^ y)));
    }
}"""),
    ("d2rw_addsub", (), r"""
static inline void d2rw_addsub(uint8_t *dst, const uint8_t *a, const uint8_t *b,
                               uint32_t n, int sub, uint32_t cin) {
    uint32_t i, c = cin;
    for (i = 0; i < n; i++) {
        uint32_t x = a[i];
        uint32_t y = sub ? (uint32_t)(uint8_t)~b[i] : b[i];
        uint32_t s = x + y + c;
        dst[i] = (uint8_t)s;
        c = s >> 8;
    }
}"""),
    ("d2rw_neg", ("d2rw_addsub",), r"""
static inline void d2rw_neg(uint8_t *dst, const uint8_t *a, uint32_t n) {
    uint8_t z[D2RW_MAX] = {0};
    d2rw_addsub(dst, z, a, n, 1, 1u);          /* INT_2COMP: 0 - a */
}"""),
    ("d2rw_not", (), r"""
static inline void d2rw_not(uint8_t *dst, const uint8_t *a, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++) dst[i] = (uint8_t)~a[i];
}"""),
    ("d2rw_mul", (), r"""
static inline void d2rw_mul(uint8_t *dst, const uint8_t *a, const uint8_t *b,
                            uint32_t n) {
    uint8_t t[D2RW_MAX] = {0};
    uint32_t i, j;
    for (i = 0; i < n; i++) {
        uint32_t carry = 0, ai = a[i];
        if (!ai) continue;
        for (j = 0; i + j < n; j++) {
            uint32_t s = t[i + j] + ai * b[j] + carry;
            t[i + j] = (uint8_t)s;
            carry = s >> 8;
        }
    }
    memcpy(dst, t, n);
}"""),
    ("d2rw_shift", (), r"""
static inline void d2rw_shift(uint8_t *dst, const uint8_t *a, uint32_t n,
                              uint64_t bits, int kind) {
    /* kind: 0 left, 1 logical right, 2 arithmetic right. P-code: a count
     * at or above the width gives 0 (the sign fill for kind 2). */
    uint8_t fill = 0, t[D2RW_MAX];
    uint32_t i, bytes, rem;
    if (kind == 2) fill = (a[n - 1] & 0x80u) ? 0xFFu : 0u;
    if (bits >= (uint64_t)n * 8u) {
        memset(dst, fill, n);
        return;
    }
    bytes = (uint32_t)(bits >> 3);
    rem = (uint32_t)(bits & 7u);
    for (i = 0; i < n; i++) {
        int32_t src = (kind == 0) ? (int32_t)i - (int32_t)bytes
                                  : (int32_t)i + (int32_t)bytes;
        int32_t nb = (kind == 0) ? src - 1 : src + 1;
        uint32_t cur = (src >= 0 && src < (int32_t)n) ? a[src]
                                                      : (kind == 0 ? 0u : fill);
        uint32_t ext = 0u;
        if (rem) ext = (nb >= 0 && nb < (int32_t)n) ? a[nb]
                                                    : (kind == 0 ? 0u : fill);
        if (kind == 0)
            t[i] = (uint8_t)((cur << rem) | (rem ? (ext >> (8u - rem)) : 0u));
        else
            t[i] = (uint8_t)((cur >> rem) | (rem ? (ext << (8u - rem)) : 0u));
    }
    memcpy(dst, t, n);
}"""),
    ("d2rw_cmp", (), r"""
static inline int d2rw_cmp(const uint8_t *a, const uint8_t *b, uint32_t n,
                           int kind) {
    /* 0 ==, 1 !=, 2 u<, 3 u<=, 4 s<, 5 s<=. Little-endian: the most
     * significant byte decides; the signed kinds order it biased. */
    int r = 0;
    uint32_t i;
    for (i = n; i-- > 0;) {
        uint32_t x = a[i], y = b[i];
        if (i + 1u == n && kind >= 4) { x ^= 0x80u; y ^= 0x80u; }
        if (x != y) { r = (x > y) - (x < y); break; }
    }
    if (kind == 0) return r == 0;
    if (kind == 1) return r != 0;
    if (kind == 2 || kind == 4) return r < 0;
    return r <= 0;
}"""),
    ("d2rw_carry", (), r"""
static inline uint32_t d2rw_carry(const uint8_t *a, const uint8_t *b,
                                  uint32_t n, int kind) {
    /* 0 INT_CARRY (carry out of a + b), 1 INT_SCARRY (a + b overflows),
     * 2 INT_SBORROW (a - b overflows). The subtraction runs as
     * a + ~b + 1; an overflow is a result whose sign differs from the
     * signs both operands agree on (or from a's when they differ). */
    uint32_t i, c = kind == 2u, top = 0;
    for (i = 0; i < n; i++) {
        uint32_t y = kind == 2 ? (uint32_t)(uint8_t)~b[i] : b[i];
        uint32_t s = a[i] + y + c;
        if (i + 1u == n) top = s;
        c = s >> 8;
    }
    if (kind == 0) return c & 1u;
    {
        uint32_t sa = a[n - 1] >> 7, sb = b[n - 1] >> 7;
        uint32_t sr = (top >> 7) & 1u;
        if (kind == 1u) return (sa == sb) && (sr != sa);
        return (sa != sb) && (sr != sa);
    }
}"""),
    ("d2rw_popcount", (), r"""
static inline uint32_t d2rw_popcount(const uint8_t *a, uint32_t n) {
    uint32_t i, k = 0;
    for (i = 0; i < n; i++) k += (uint32_t)__builtin_popcount(a[i]);
    return k;
}"""),
    ("d2rw_lzcount", (), r"""
static inline uint32_t d2rw_lzcount(const uint8_t *a, uint32_t n) {
    uint32_t i, k = 0;
    for (i = n; i-- > 0;) {
        if (a[i]) return k + (uint32_t)__builtin_clz((unsigned)a[i]) - 24u;
        k += 8u;
    }
    return k;
}"""),
)


def wide_preamble(needed) -> str:
    """Support preamble for a translation unit that lowered wide integer
    varnodes: exactly the named d2rw_* helpers plus the ones they call
    ("" for an empty set)."""
    names = set(needed or ())
    todo = sorted(names)
    while todo:
        cur = todo.pop()
        for name, calls, _text in WIDE_HELPERS:
            if name == cur:
                for callee in calls:
                    if callee not in names:
                        names.add(callee)
                        todo.append(callee)
                break
    if not names:
        return ""
    parts = ["/* ---- wide integer temporaries (> 16 bytes), LE byte arrays ------",
             " * Generated by tools/recomp/pcodelift.py for bodies whose P-code",
             " * holds integer varnodes wider than d2r_u128 (e.g. Ghidra's",
             " * 32-byte PALIGNR temporaries). */",
             f"#define D2RW_MAX {WIDE_MAX}u"]
    for name, _calls, text in WIDE_HELPERS:
        if name in names:
            parts.append(text.strip())
    return "\n".join(parts) + "\n"


# --------------------------------------------------------------------------
# Link-visible names of one translated image
# --------------------------------------------------------------------------
# A translated image exports more than its lifted bodies (f_XXXXXXXX, named
# by entry address): the dispatch table, the import-contract table and the
# cooperative-certificate catalogue sit under fixed names so the host links
# and merges them. A host that links a second image next to Game.exe (e.g.
# Blizzard's Battle.net version module, ARCHITECTURE.md ADR-004) needs a
# second set. image_symbols("game") is the historical set, unchanged; any
# other name derives its own from one short identifier.
IMAGE_NAME_RE = re.compile(r"[a-z][a-z0-9_]{0,31}")


class ImageSymbols(NamedTuple):
    """Every link-visible name one translated image owns."""
    name: str                    # the --image-name
    targets: str                 # const d2r_target []   (sorted by address)
    target_count: str            # const uint32_t
    contracts: str               # const d2r_import_contract []
    contract_count: str          # const uint32_t
    certificates: str            # const d2r_guest_certificate *const []
    certificate_count: str       # const uint32_t       (cooperative builds)
    validate_certificates: str   # int(void)            (cooperative builds)
    create_guest_session: str    # d2r_guest_session *(void)
    proto_header: str            # generated prototype header (file name)
    proto_guard: str             # its include guard


def image_symbols(image: str = "game") -> ImageSymbols:
    """The link-visible names of translated image `image`. "game" is the
    original set; a second image passes its own short lower-case name."""
    if not IMAGE_NAME_RE.fullmatch(image or ""):
        raise ValueError(f"invalid image name {image!r}: want {[IMAGE_NAME_RE.pattern]}")
    if image == "game":
        return ImageSymbols(
            "game", "g_d2r_targets", "g_d2r_target_count",
            "g_d2r_import_contracts", "g_d2r_import_contract_count",
            "g_d2r_game_certificates", "g_d2r_game_certificate_count",
            "d2r_game_validate_certificates", "d2r_game_create_guest_session",
            "game_protos.h", "D2R_GAME_PROTOS_H")
    p = f"g_d2r_{image}_"
    return ImageSymbols(
        image, f"{p}targets", f"{p}target_count",
        f"{p}import_contracts", f"{p}import_contract_count",
        f"{p}certificates", f"{p}certificate_count",
        f"d2r_{image}_validate_certificates", f"d2r_{image}_create_guest_session",
        f"{image}_protos.h", f"D2R_{image.upper()}_PROTOS_H")


def emit_targets_tu(module: Module, selected: set[int],
                    symbols: ImageSymbols | None = None) -> str:
    """The {addr -> fn} dispatch table consumed by d2r_dispatch()."""
    symbols = symbols or image_symbols()
    parts: list[str] = []
    parts.append("/* Generated by d2-recomp tools/recomp/pcodelift.py — do not edit.")
    parts.append("   Dispatch table: sorted by address for d2r_find_target(). */")
    parts.append('#include "d2r/cpu.h"')
    parts.append("")
    entries = module.entry_names(selected)
    for e in entries:
        parts.append(f"void {module.cname_of(e)}(d2r_cpu *c);")
    parts.append("")
    parts.append(f"const d2r_target {symbols.targets}[] = {{")
    for e in entries:
        parts.append(f"    {{ {e:#010x}u, {module.cname_of(e)} }},")
    parts.append("};")
    parts.append("")
    parts.append(f"const uint32_t {symbols.target_count} = "
                 f"{len(entries)}u;")
    parts.append("")
    return "\n".join(parts)


# CALLOTHER ids of Ghidra 12.1.4 x86:LE:32 (index = order of the
# `define pcodeop` declarations in x86.slaspec's include chain with IA64
# undefined). Only the ids Game.exe uses are listed; a dump-level `userops`
# map overrides this.
X86_USEROPS = {
    0: "segment", 1: "in", 2: "out",
    16: "swi", 17: "LOCK", 18: "UNLOCK", 19: "XACQUIRE", 20: "XRELEASE",
    45: "cpuid", 46: "cpuid_basic_info", 47: "cpuid_Version_info",
    48: "cpuid_cache_tlb_info", 49: "cpuid_serial_info",
    50: "cpuid_Deterministic_Cache_Parameters_info",
    51: "cpuid_MONITOR_MWAIT_Features_info",
    52: "cpuid_Thermal_Power_Management_info",
    53: "cpuid_Extended_Feature_Enumeration_info",
    54: "cpuid_Direct_Cache_Access_info",
    55: "cpuid_Architectural_Performance_Monitoring_info",
    56: "cpuid_Extended_Topology_info",
    57: "cpuid_Processor_Extended_States_info",
    58: "cpuid_Quality_of_Service_info", 59: "cpuid_brand_part1_info",
    60: "cpuid_brand_part2_info", 61: "cpuid_brand_part3_info",
    76: "rdtsc", 105: "f2xm1", 108: "fcos", 113: "fscale", 114: "fsin",
    119: "log2",
}

# Software interrupts (LIFTER.md "Software interrupts and privileged ops").
# Ghidra models INT n as `intloc = swi(n); call [intloc]`: the userop only
# names the handler, the CALLIND through it is the interrupt (INTO guards
# that call with OF). swi's result becomes an opaque kernel-space token and
# the CALLIND is lowered to d2r_interrupt(), which raises the exception a
# 32-bit Windows process would get. The DPL-3 system-service gates are
# kernel calls, not exceptions, and stay traps.
SWI_VECTOR_BASE = 0xFFFFFF00             # d2r/cpu.h D2R_SWI_VECTOR_BASE
SWI_SYSTEM_SERVICE_VECTORS = frozenset((0x2A, 0x2B, 0x2D, 0x2E))
# Ghidra x86 register-space offsets of the segment selectors whose bases a
# flat 32-bit Windows process fixes at zero (ES, CS, SS, DS), and of FS.
FLAT_SEGMENT_REGS = frozenset((0x100, 0x102, 0x104, 0x106))
FS_SEGMENT_REG = 0x108
FS_BASE_OFF = 0x110                      # FS_OFFSET (d2r/cpu.h)


def nop_run_length(b: bytes) -> int:
    """Length of the leading run of NOP-class x86 instructions in `b`:
    0x90, 66 90, 0F 1F /0 (all disp forms), mov r32,r32 (same reg) and
    lea r32,[r32(+0)] — the padding MSVC/ICC place between blocks."""
    i = 0
    n = len(b)
    while i < n:
        c0 = b[i]
        if c0 == 0x90:
            i += 1
            continue
        if c0 == 0x66 and i + 1 < n and b[i + 1] == 0x90:
            i += 2
            continue
        j = i + 1 if c0 == 0x66 else i
        if j + 2 < n and b[j] == 0x0F and b[j + 1] == 0x1F:
            ln = _modrm_len(b, j + 2)
            if ln and (b[j + 2] >> 3) & 7 == 0:
                i = j + 2 + ln
                continue
            break
        if c0 == 0x8B and i + 1 < n and b[i + 1] >> 6 == 3 \
                and (b[i + 1] >> 3) & 7 == b[i + 1] & 7:
            i += 2
            continue
        if c0 == 0x8D and i + 1 < n:
            ln = _lea_self_len(b, i + 1)
            if ln:
                i += 1 + ln
                continue
        break
    return i


def _modrm_len(b: bytes, k: int) -> int:
    """Byte length of a ModRM(+SIB+disp) operand starting at b[k], 0 if
    truncated."""
    if k >= len(b):
        return 0
    modrm = b[k]
    mod, rm = modrm >> 6, modrm & 7
    ln = 1
    if mod != 3 and rm == 4:
        if k + 1 >= len(b):
            return 0
        ln += 1
        if mod == 0 and b[k + 1] & 7 == 5:
            ln += 4
    if mod == 0 and rm == 5:
        ln += 4
    elif mod == 1:
        ln += 1
    elif mod == 2:
        ln += 4
    return ln if k + ln <= len(b) else 0


def _lea_self_len(b: bytes, k: int) -> int:
    """lea r,[r+0] with zero displacement and no index: ModRM length, else 0."""
    ln = _modrm_len(b, k)
    if not ln:
        return 0
    modrm = b[k]
    mod, reg, rm = modrm >> 6, (modrm >> 3) & 7, modrm & 7
    if mod == 3:
        return 0
    if rm == 4:                                   # SIB: no index, base == reg
        sib = b[k + 1]
        if (sib >> 3) & 7 != 4 or sib & 7 != reg or (mod == 0 and sib & 7 == 5):
            return 0
        disp = b[k + 2:k + ln]
    else:
        if rm != reg or (mod == 0 and rm == 5):
            return 0
        disp = b[k + 1:k + ln]
    return ln if not any(disp) else 0


def mask(size: int) -> int:
    return (1 << (8 * size)) - 1 if 0 < size < 8 else (1 << 64) - 1


def mask_lit(size: int) -> str | None:
    """Hex literal of `size` bytes; None means 'no mask needed' (64-bit)."""
    if size >= 8:
        return None
    return f"0x{mask(size):X}u"


def lit(value: int, size: int = 4) -> str:
    return f"0x{value & mask(max(size, 1)):X}u"


def cc_command() -> list[str]:
    for cc in (os.environ.get("CC"), "cc", "gcc", "clang"):
        if cc and shutil.which(cc):
            return [cc]
    raise LiftError("no C compiler found (tried $CC, cc, gcc, clang)")


# --------------------------------------------------------------------------
# Input: whole-document JSON or JSONL (one function object per line)
# --------------------------------------------------------------------------

class Module:
    """Normalized view of a p-code dump."""

    def __init__(self):
        self.cooperative_exit = False  # explicit authored/build capability opt-in
        self.crt_overrides: dict[int, str] = {}  # opt-in predicate entry wrappers
        self.binary = "?"
        self.language_id = ""
        self.compiler_spec = ""
        self.image_base = 0
        self.functions: dict[int, dict] = {}        # entry -> function object
        self.jumptables: dict[int, list[int]] = {}  # BRANCHIND pc -> targets
        self.userops: dict[int, str] = dict(X86_USEROPS)  # CALLOTHER id -> name
        self.spaces: dict[int, str] = {}            # mem-space id -> name
        self.unknown_space_ids: set[int] = set()    # ids seen but unmapped
        self.source_path = ""
        # optional (addr, n) -> bytes | None view of the original image; lets
        # the lifter prove that bytes between two listed instructions are
        # NOP padding (Ghidra emits no p-code for NOPs)
        self.code_reader = None
        # cross-body entries (§2 LIFTER.md "shared-state transfer"): an
        # instruction start inside function `owner` that some other body
        # branches / falls / calls into. alt address -> owner entry
        self.alt_owner: dict[int, int] = {}
        # every out-of-body direct destination that no body owns:
        # target -> sorted [(kind, source pc, source function entry)]
        self.unowned_targets: dict[int, list[tuple[str, int, int]]] = {}
        # address-taken instruction starts that must be enterable although
        # no direct transfer reaches them (relocated code pointers; a
        # supplement's "alt_seeds" document key)
        self.alt_seeds: set[int] = set()
        # dead flag elimination (LIFTER.md §11). `flag_entry_reads` maps
        # every function / alt entry to the flags it may read before writing
        # them (compute_flag_summaries); None = unknown, so a CALL keeps
        # every flag live (single-function lifts, difftest)
        self.elide_dead_flags = True
        self.flag_entry_reads: dict[int, int] | None = None
        # optional relocatable-module metadata (VirtualAlloc-mapped `.mod`)
        self.reloc_base: int | None = None
        self.reloc_mapped_size: int = 0
        self.reloc_by_rva: dict[int, int] = {}
        self.reloc_hits: set[int] = set()

    def load_relocs(self, path: str | Path) -> None:
        """Load relocation spec JSON for a dynamically relocated module."""
        doc = json.loads(Path(path).read_text(encoding="utf-8"))
        base = _as_int(doc["canonical_base"])
        mapped_size = _as_int(doc["mapped_size"])
        if mapped_size <= 0:
            raise LiftError(f"{path}: invalid mapped_size {mapped_size}")
        relocs: dict[int, int] = {}
        for row in doc.get("relocs", ()):
            rva = _as_int(row["rva"])
            target_rva = _as_int(row["target_rva"])
            if not (0 <= rva <= mapped_size - 4):
                raise LiftError(
                    f"{path}: reloc rva {rva:#x} outside [0, {mapped_size:#x})")
            if rva in relocs:
                raise LiftError(f"{path}: duplicate reloc rva {rva:#x}")
            relocs[rva] = target_rva
        self.reloc_base = base
        self.reloc_mapped_size = mapped_size
        self.reloc_by_rva = relocs
        self.reloc_hits.clear()

    def verify_relocs(self, selected: set[int],
                      hits: set[int] | None = None) -> None:
        """Fail loudly if any in-code relocation inside lifted code was missed."""
        if self.reloc_base is None:
            return
        used = self.reloc_hits if hits is None else hits
        ranges: list[tuple[int, int]] = []
        for entry in selected:
            f = self.functions.get(entry)
            if not f:
                continue
            for o in f.get("ops", ()):
                pc, nxt = o["pc"], o["next"]
                if nxt > pc:
                    ranges.append((pc, nxt))
        missed = []
        for rva in sorted(self.reloc_by_rva):
            va = self.reloc_base + rva
            if any(pc <= va < nxt for pc, nxt in ranges) and rva not in used:
                missed.append(f"{rva:#x} (va={va:#010x})")
        if missed:
            raise LiftError(
                "in-code relocations were not matched during lifting: "
                + ", ".join(missed))

    def enable_crt_overrides(self, table_path: str, image_path: str,
                             selected: set[int] | None = None) -> None:
        """Validate reviewed predicates and exact preferred-base image, then opt in.

        Call after selecting functions, before constructing any FuncLifter.
        Unselected functions are not installed; an installed entry always has
        a lifted fallback. The host must load this same image without rebasing.
        """
        import tomllib
        from crt_match import IMAGE_SHA256, validate_overrides
        from pe import PEImage

        root = Path(__file__).resolve().parents[2]
        try:
            rows = json.loads(Path(table_path).read_text())
            inventory = tomllib.loads(
                (root / "metadata/crt/crt_functions.toml").read_text())
            validate_overrides(rows, root / "runtime/src/crt_native.c",
                               root / "runtime/include/d2r/crt_native.h", inventory)
            data = Path(image_path).read_bytes()
            if hashlib.sha256(data).hexdigest() != IMAGE_SHA256:
                raise ValueError("CRT image SHA256 mismatch")
            image = PEImage(data)
            if image.image_base != 0x400000 or self.image_base != image.image_base:
                raise ValueError("CRT requires the preferred image base 0x00400000")
            if self.language_id != "x86:LE:32:default":
                raise ValueError("CRT requires x86:LE:32:default P-code")
            chosen = set(self.functions) if selected is None else set(selected)
            if not chosen <= self.functions.keys():
                raise ValueError("CRT selection lacks lifted functions")
            overrides = {}
            for row in rows:
                entry = int(row["va"], 16)
                if row["enabled"] and entry in chosen:
                    if not self.functions[entry].get("ops"):
                        raise ValueError(f"CRT entry {entry:#x} lacks lifted fallback")
                    overrides[entry] = row["try_symbol"]
        except (OSError, ValueError, KeyError, TypeError, AttributeError) as exc:
            raise LiftError(f"CRT overrides: {exc}") from exc
        self.crt_overrides = overrides

    def is_lifted(self, value: int, selected: set[int]) -> bool:
        """True when `value` has a lifted C entry (function or alt entry)."""
        if value in self.functions:
            return value in selected
        owner = self.alt_owner.get(value)
        return owner is not None and owner in selected

    def alt_entries_of(self, owner: int) -> list[int]:
        return sorted(a for a, o in self.alt_owner.items() if o == owner)

    def entry_names(self, selected: set[int]) -> list[int]:
        """Every lifted C entry for `selected`: functions + their alts."""
        return sorted(set(selected) | {a for a, o in self.alt_owner.items()
                                       if o in selected})

    def compute_alt_entries(self) -> None:
        """Whole-binary pass: every direct control transfer (BRANCH/CBRANCH/
        CALL to ram, recovered jump-table case, architectural fall-through
        leaving a body) whose destination is not a function entry and not in
        the source's own body. A destination that is an instruction start of
        exactly one other body becomes an alt entry of that owner; anything
        else is recorded in `unowned_targets` (no p-code: still dispatches)."""
        owner_of: dict[int, set[int]] = {}
        for e, f in self.functions.items():
            for op in f["ops"]:
                owner_of.setdefault(op["pc"], set()).add(e)
        alt: dict[int, int] = {}
        unowned: dict[int, set[tuple[str, int, int]]] = {}
        for e, f in self.functions.items():
            ops = sorted(f["ops"], key=lambda o: (o["pc"], o["seq"]))
            pcs = {o["pc"] for o in ops}
            found: list[tuple[str, int, int]] = []
            for i, o in enumerate(ops):
                name = OP_ALIASES.get(o["op"], o["op"])
                ins = o.get("inputs") or []
                if name in ("BRANCH", "CBRANCH", "CALL") and ins \
                        and ins[0] and ins[0].get("space") == "ram":
                    found.append((name, ins[0]["offset"], o["pc"]))
                last = i + 1 == len(ops) or ops[i + 1]["pc"] != o["pc"]
                if last and name not in FuncLifter.TERMINAL:
                    nxt = o.get("next")
                    fol = ops[i + 1]["pc"] if i + 1 < len(ops) else None
                    if nxt is not None and fol != nxt and nxt not in pcs:
                        found.append(("FALL", nxt, o["pc"]))
            jts: dict[int, list[int]] = {}
            _normalize_jumptables(f, jts)
            if self.jumptables:
                for p in pcs:
                    if p in self.jumptables:
                        _merge_targets(jts, p, self.jumptables[p])
            for pc, targets in jts.items():
                found.extend(("JUMPTABLE", t, pc) for t in targets)
            for kind, t, src in found:
                if t in pcs or t in self.functions:
                    continue
                owners = owner_of.get(t)
                if owners and len(owners) == 1:
                    alt[t] = next(iter(owners))
                else:
                    unowned.setdefault(t, set()).add((kind, src, e))
        for t in self.alt_seeds:
            owners = owner_of.get(t)
            if t not in self.functions and owners and len(owners) == 1:
                alt[t] = next(iter(owners))
        self.alt_owner = alt
        self.unowned_targets = {t: sorted(v) for t, v in unowned.items()}

    def is_import_thunk(self, target: int) -> bool:
        """`jmp [mem]` (FF 25) at `target`: an IAT thunk into a host shim,
        which never reads guest flags. Unknown without a code reader."""
        if self.code_reader is None:
            return False
        try:
            b = self.code_reader(target, 2)
        except Exception:                                  # noqa: BLE001
            return False
        return b is not None and bytes(b[:2]) == b"\xff\x25"

    def flag_reads(self, target: int | None) -> int:
        """Flags a transfer to `target` may read before redefining them:
        the entry summary when known, nothing for an import thunk, else all
        (CALLIND, unknown code, no summaries)."""
        if target is None or self.flag_entry_reads is None:
            return ALL_FLAGS
        got = self.flag_entry_reads.get(target)
        if got is not None:
            return got
        return 0 if self.is_import_thunk(target) else ALL_FLAGS

    def compute_flag_summaries(self) -> None:
        """Whole-module fixpoint: for every function and alt entry, the flags
        some path reads before writing them. Within the summary a RETURN
        reads nothing (pass-through flags are the caller's business), a CALL
        or tail transfer reads its callee's summary, and anything unknown
        (CALLIND, BRANCHIND default, unlifted code) reads every flag. The
        result only lets CALL sites drop flags the callee never reads; the
        emitted function still keeps every flag live at its own exits."""
        reads: dict[int, int] = {}
        self.flag_entry_reads = reads          # read through flag_reads()
        callers: dict[int, set[int]] = {}
        selected = set(self.functions)
        for e, f in self.functions.items():
            lf = FuncLifter(f, self, selected)
            for i, o in enumerate(f["ops"]):
                # Use the same control-flow model as the solver, including
                # instruction fallthrough into another body. A summary can
                # also depend on an alternate entry in its own owner, so
                # self dependencies must participate in the fixpoint.
                _, exits = lf._flow(i)
                targets = [t for kind, t in exits if kind == "tail"]
                name = OP_ALIASES.get(o["op"], o["op"])
                ins = o.get("inputs") or []
                if name == "CALL" and ins and ins[0] \
                        and ins[0].get("space") == "ram":
                    targets.append(ins[0]["offset"])
                for t in targets:
                    owner = t if t in self.functions else self.alt_owner.get(t)
                    if owner is not None:
                        callers.setdefault(owner, set()).add(e)
        # unknown summaries start at "reads nothing" and only grow; seed
        # every entry so that a missing key never means "unknown" mid-run
        for e in self.functions:
            reads[e] = 0
        for a in self.alt_owner:
            reads[a] = 0
        pending = sorted(self.functions)
        queued = set(pending)
        while pending:
            e = pending.pop()
            queued.discard(e)
            lf = FuncLifter(self.functions[e], self, set(self.functions))
            live_in = lf.flag_live_in(summary=True)
            changed = False
            for a in [e] + self.alt_entries_of(e):
                idx = lf.insn.get(a)
                if idx is None:
                    continue
                v = live_in[idx[0]] if live_in else 0
                if v != reads.get(a, 0):
                    reads[a] = v
                    changed = True
            if changed:
                for c in callers.get(e, ()):
                    if c not in queued:
                        queued.add(c)
                        pending.append(c)

    def gap_is_nops(self, start: int, end: int) -> bool:
        """True when [start, end) of the image decodes to NOP-class padding
        only (0x90, 66 90, 0F 1F /0, mov r,r and lea r,[r+0] forms). Unknown
        without a code reader -> False (the safe answer: transfer)."""
        if self.code_reader is None or end <= start or end - start > 64:
            return False
        data = self.code_reader(start, end - start)
        return data is not None and len(data) == end - start \
            and nop_run_length(data) == len(data)

    @property
    def sorted_functions(self) -> list[dict]:
        return [self.functions[e] for e in sorted(self.functions)]

    @staticmethod
    def cname_of(entry: int) -> str:
        return f"f_{entry:08x}"


def _as_int(v) -> int:
    return int(v, 0) if isinstance(v, str) else int(v)


def _merge_targets(into: dict[int, list[int]], pc: int,
                   targets) -> None:
    """Union recovered jump-table targets for `pc`. An empty list is
    Ghidra's "unresolved" marker and must not shadow targets that another
    source (a seed supplement) recovered for the same BRANCHIND."""
    targets = [_as_int(t) for t in targets or ()]
    if not targets:
        return
    have = into.get(pc)
    into[pc] = sorted(set(have) | set(targets)) if have else targets


def _normalize_jumptables(doc: dict, into: dict[int, list[int]]) -> None:
    jt = doc.get("jumptables")
    if not jt:
        return
    if isinstance(jt, dict):
        items = jt.items()
    else:                       # list of {"pc", "targets"[, "resolved"]}
        items = ((e["pc"], e["targets"]) for e in jt)
    for k, targets in items:
        _merge_targets(into, _as_int(k), targets)


def load_module(path: str, supplements: list[str] | tuple = (),
                flag_summaries: bool = False) -> Module:
    """Load a P-code export, merge supplement exports (code the base export
    never covered, e.g. recover_boot_targets.py gaps) and run the
    whole-binary cross-body entry pass. `flag_summaries` also runs the
    whole-module flag pass (needs `code_reader` for import thunks; callers
    that set the reader later call `compute_flag_summaries()` themselves)."""
    mod = _load_module(path)
    for sp in supplements:
        merge_supplement(mod, _load_module(sp, allow_empty=True))
    mod.compute_alt_entries()
    if flag_summaries:
        mod.compute_flag_summaries()
    return mod


def merge_supplement(mod: Module, sup: Module) -> None:
    """Add a supplement's function records. A supplement only adds code:
    a record whose entry is already a function, or any instruction start
    already listed in some body, is a conflict (no silent re-ownership)."""
    owned: set[int] = set()
    for f in mod.functions.values():
        owned.update(o["pc"] for o in f["ops"])
    for e, f in sorted(sup.functions.items()):
        if e in mod.functions:
            raise LiftError(f"{sup.source_path}: entry {e:#x} already exported")
        clash = sorted({o["pc"] for o in f["ops"]} & owned)
        if clash:
            raise LiftError(f"{sup.source_path}: {e:#x} re-lists exported "
                            f"instruction {clash[0]:#x}")
        mod.functions[e] = f
        owned.update(o["pc"] for o in f["ops"])
    for pc, targets in sup.jumptables.items():
        _merge_targets(mod.jumptables, pc, targets)
    mod.alt_seeds |= sup.alt_seeds


def _load_module(path: str, allow_empty: bool = False) -> Module:
    mod = Module()
    mod.source_path = path
    with open(path, "r", encoding="utf-8") as fh:
        text = fh.read()

    def take_doc(doc: dict) -> None:
        mod.binary = doc.get("binary", mod.binary)
        mod.language_id = doc.get("language_id", mod.language_id)
        mod.compiler_spec = doc.get("compiler_spec", mod.compiler_spec)
        mod.image_base = doc.get("image_base", mod.image_base)
        if doc.get("language_id") and "x86:LE:32" not in str(doc["language_id"]):
            raise LiftError(f"unsupported language {doc['language_id']}")
        for f in doc.get("functions", []):
            mod.functions[int(f["entry"])] = f
        _normalize_jumptables(doc, mod.jumptables)
        for k, v in (doc.get("userops") or {}).items():
            mod.userops[int(k, 0)] = str(v)
        for k, v in (doc.get("spaces") or {}).items():
            mod.spaces[int(k, 0)] = str(v)
        mod.alt_seeds.update(_as_int(v) for v in doc.get("alt_seeds") or [])

    stripped = text.lstrip()
    if stripped.startswith("{"):
        try:
            doc = json.loads(text)
            if "functions" in doc:              # whole-document JSON
                take_doc(doc)
                return mod
            if "ops" in doc:                    # single function object
                take_doc({"functions": [doc]})
                return mod
        except json.JSONDecodeError:
            pass                                # fall through: JSONL

    seen_fn = 0
    for lineno, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("//"):
            continue
        try:
            obj = json.loads(line)
        except json.JSONDecodeError as exc:
            raise LiftError(f"{path}:{lineno}: bad JSONL line: {exc}") from exc
        if "ops" in obj:
            mod.functions[int(obj["entry"])] = obj
            seen_fn += 1
        else:
            take_doc(obj)
    if not mod.functions and not allow_empty:
        raise LiftError(f"{path}: no functions found")
    if mod.binary == "?":
        mod.binary = Path(path).stem
    return mod


# --------------------------------------------------------------------------
# Function lifter
# --------------------------------------------------------------------------

class FuncLifter:
    """Emits the C11 body of one function from its flat op list.

    Value model: every varnode of <= 8 bytes is read as a width-exact
    uint64_t C expression; 9..16-byte varnodes (x87 tbytes, XMM) as d2r_u128.
    Float varnodes are those same bit patterns, decoded per width: 4 = IEEE
    single, 8 = IEEE double, 10 = x87 extended (binary64 approximation by
    default, bounded integer bridge in opt-in fp80 mode).
    """

    TERMINAL = ("BRANCH", "BRANCHIND", "RETURN")

    def __init__(self, func: dict, module: Module, selected: set[int], *,
                 x87: str = "binary64"):
        if x87 not in ("binary64", "fp80", "fp80-standalone"):
            raise ValueError("unknown x87 mode")
        # "fp80-standalone" emits the exact fp80 semantics AND a generated
        # support preamble (extracted from runtime/src/fp80.c at emit time)
        # so the TU compiles+links without runtime/src/fp80.o — the difftest
        # harness and corpus lane link only cpu.o + address_space.o.
        self.x87 = "fp80" if x87 == "fp80-standalone" else x87
        self.fp80_standalone = x87 == "fp80-standalone"
        self.f = func
        self.m = module
        self.selected = selected
        self.ops = sorted(func["ops"], key=lambda o: (o["pc"], o["seq"]))
        # instruction starts of this body that are registered alt entries:
        # entered from a dispatcher, so their live-in flag state is the
        # dispatch-time state (ALL_FLAGS) — see _flag_facts
        try:
            self.alt_starts = {a for a in module.alt_entries_of(func["entry"])
                               if any(o["pc"] == a for o in self.ops)}
        except AttributeError:
            self.alt_starts = set()
        self.umap: dict[int, int] = {}    # Ghidra unique offset -> dense byte
        self.u_size = 0
        self.labels: set[int] = set()     # referenced op-list indices
        self.cur_index = 0
        self.lines: list[str] = []
        self.lifted = 0
        self.hooked = 0                   # intentional hooks (unknown userops)
        self.trapped: Counter[str] = Counter()
        self.op_hist: Counter[str] = Counter()
        self.bad_hist: Counter[str] = Counter()
        self.uses_float = False
        self.fallouts: list[int] = []     # fall-through targets outside body
        self.cur: dict | None = None
        self._traps_before = 0
        self._hooks_before = 0
        # instruction table: pc -> (first op index, last op index)
        self.insn: dict[int, tuple[int, int]] = {}
        for i, o in enumerate(self.ops):
            first, _ = self.insn.get(o["pc"], (i, i))
            self.insn[o["pc"]] = (first, i)
        # per-function tables, unioned with dump-level / supplement seeds
        self.jt_targets: dict[int, list[int]] = {}
        _normalize_jumptables(func, self.jt_targets)
        if module.jumptables:
            for pc in self.insn:
                if pc in module.jumptables:
                    _merge_targets(self.jt_targets, pc, module.jumptables[pc])
        self.shr_of_fixes: dict[int, dict] = {}
        self.shr_of_snapshots: dict[int, dict] = {}
        self.integer_snapshots: dict[int, dict] = {}
        self.integer_af_fixes: dict[int, dict] = {}
        self.integer_div_guards: dict[int, dict] = {}
        # (pc, unique offset) -> (vector, defining op index) of each swi(n)
        self.swi_defs: dict[tuple[int, int], tuple[int, int]] = {}
        self.flag_live_out: list[int] | None = None   # set by emit()
        self.flags_elided = 0
        # wide (> 16-byte) integer varnodes: the d2rw_* helpers this body
        # used (its TU carries exactly these) and its local temp counter
        self.wide_helpers: set[str] = set()
        self._wide_tmp = 0
        self.reloc_hits: set[int] = set()

    # ---- relocatable modules ----------------------------------------------

    def _reloc_for_value(self, val: int) -> int | None:
        if self.m.reloc_base is None or self.cur is None:
            return None
        pc, nxt = self.cur["pc"], self.cur["next"]
        if pc < self.m.reloc_base or nxt < pc:
            return None
        uval = _u(val, 4)
        base = self.m.reloc_base
        for rva in range(pc - base, nxt - base):
            target_rva = self.m.reloc_by_rva.get(rva)
            if target_rva is not None and ((base + target_rva) & 0xFFFFFFFF) == uval:
                self.reloc_hits.add(rva)
                self.m.reloc_hits.add(rva)
                return target_rva
        return None

    def _is_call_ret_const(self, val: int) -> int | None:
        if self.m.reloc_base is None or self.cur is None:
            return None
        pc = self.cur["pc"]
        _, last = self.insn[pc]
        if self.ops[last]["op"] in ("CALL", "CALLIND") \
                and _u(val, 4) == (self.cur["next"] & 0xFFFFFFFF):
            return (self.cur["next"] - self.m.reloc_base) & 0xFFFFFFFF
        return None

    def _const_reloc_rva(self, vn: dict | None) -> int | None:
        if vn is None or vn.get("space") != "const" or vn.get("size") != 4:
            return None
        r = self._reloc_for_value(vn["offset"])
        if r is not None:
            return r
        return self._is_call_ret_const(vn["offset"])

    def _ram_addr_expr(self, addr: int) -> str:
        r = self._reloc_for_value(addr)
        if r is not None:
            return f"((uint32_t)(d2r_mod_base(c) + {lit(r, 4)}))"
        return lit(addr, 4)

    def _reloc_target_expr(self, value: int) -> str:
        if self.m.reloc_base is not None \
                and self.m.reloc_base <= value < self.m.reloc_base + self.m.reloc_mapped_size:
            return f"((uint32_t)(d2r_mod_base(c) + {lit(value - self.m.reloc_base, 4)}))"
        return lit(value, 4)

    # ---- naming / accounting ----------------------------------------------

    @property
    def cname(self) -> str:
        return self.m.cname_of(self.f["entry"])

    def label_at(self, idx: int) -> str:
        """Label for the op at position `idx` (marks it as referenced)."""
        self.labels.add(idx)
        op = self.ops[idx]
        return f"L{op['pc']:08x}_{op['seq']:03d}"

    def trap(self, reason: str) -> None:
        self.trapped[reason] += 1
        self.lines.append(f'    d2r_trap("{reason}", {lit(self.cur["pc"])});')

    def hook(self, call: str) -> None:
        self.hooked += 1
        self.lines.append(f"    {call}")

    def finish_op(self, mnem: str) -> None:
        if self.trapped.total() > self._traps_before:
            self.bad_hist[mnem] += 1
        elif self.hooked == self._hooks_before:
            self.lifted += 1

    # ---- varnode access ------------------------------------------------------

    def uniq_loc(self, off: int) -> str:
        return f"&u[{self.umap[off]}]"

    def read(self, vn: dict | None) -> str:
        """C expression reading a varnode: uint64_t for <= 8 bytes,
        d2r_u128 for 9..16 bytes (width-exact either way)."""
        if vn is None:
            self.trap("missing-operand")
            return "0"
        space, size = vn["space"], vn["size"]
        if size > 16:
            self.trap(f"value-width-{size}")
            return "0"
        wide = size > 8
        if space == "const":
            r = self._const_reloc_rva(vn)
            if r is not None:
                return f"((uint32_t)(d2r_mod_base(c) + {lit(r, 4)}))"
            v = lit(vn["offset"], min(size, 8))
            return f"((d2r_u128){v})" if wide else v
        if space == "unique":
            fn = "d2r_le_get128" if wide else "d2r_le_get"
            return f"{fn}({self.uniq_loc(vn['offset'])}, {size}u)"
        if space == "register":
            if self.x87 == "fp80" and (vn["offset"], size) == (FPUSW_OFF, 1):
                return "(d2r_x87_sw_exact(c) & 0xffu)"
            if (vn["offset"], size) == (FPUSW_OFF, 2):
                return "d2r_x87_sw_exact(c)" if self.x87 == "fp80" else "d2r_x87_sw(c)"                    # DT-010: TOP
            if (vn["offset"], size) == (FPUSW_OFF + 1, 1):
                return "((d2r_x87_sw_exact(c) >> 8) & 0xFFu)" if self.x87 == "fp80" else "((d2r_x87_sw(c) >> 8) & 0xFFu)"
            fn = "d2r_reg_get128" if wide else "d2r_reg_get"
            return f"{fn}(c, {lit(vn['offset'])}, {size}u)"
        if space == "ram":
            fn = "d2r_load128" if wide else "d2r_load"
            return (f"{fn}(c->mem, {self._ram_addr_expr(vn['offset'])}, {size}u, "
                    f"{lit(self.cur['pc'])})")
        self.trap(f"space-{space}")
        return "0"

    def assign(self, dst: dict | None, value: str) -> None:
        """Emit `dst = value` (width enforced by the destination helper)."""
        if dst is None:
            return
        if self.flag_dead(dst, value):
            self.flags_elided += 1
            return
        space, size = dst["space"], dst["size"]
        if size > 16:
            self.trap(f"value-width-{size}")
            return
        wide = size > 8
        if space == "unique":
            fn = "d2r_le_put128" if wide else "d2r_le_put"
            self.lines.append(
                f"    {fn}({self.uniq_loc(dst['offset'])}, {size}u, {value});")
        elif space == "register":
            fn = "d2r_reg_put128" if wide else "d2r_reg_put"
            if (dst["offset"], size) == (EFLAGS_OFF, 4):
                value = f"(({value}) | 0x2u)"   # DT-007: reserved bit 1
            self.lines.append(
                f"    {fn}(c, {lit(dst['offset'])}, {size}u, {value});")
            if (dst["offset"], size) == (FPUSW_OFF, 2) and self.cur:
                # whole-word loads (fldenv/frstor) and constants (finit)
                # define TOP; computed writes (fcom: C-bits only) keep it
                src = self.cur["inputs"][0] if self.cur["inputs"] else None
                if self.cur["op"] == "LOAD" or (
                        self.cur["op"] == "COPY" and src
                        and src["space"] == "const"):
                    if self.x87 == "fp80":
                        self.lines.append("    d2r_x87_restore_status(c);")
                    self.lines.append(f"    d2r_x87_top_set(c, d2r_reg_get("
                                      f"c, {lit(FPUSW_OFF)}, 2u));")
        elif space == "ram":
            fn = "d2r_store128" if wide else "d2r_store"
            self.lines.append(
                f"    {fn}(c->mem, {self._ram_addr_expr(dst['offset'])}, {size}u, "
                f"{value}, {lit(self.cur['pc'])});")
        else:
            self.trap(f"write-space-{space}")

    def copy(self, src: dict | None, dst: dict | None) -> None:
        if src is not None and dst is not None and src["size"] > 16:
            self.move_big(src, dst)
        else:
            self.assign(dst, self.read(src))

    # ---- very wide (> 16-byte) varnode moves: byte paths ----------------------

    def big_loc(self, vn: dict) -> tuple[str, str] | None:
        """Classify a wide varnode: ('u'|'reg'|'ram', location)."""
        if vn["space"] == "unique":
            return "u", self.uniq_loc(vn["offset"])
        if vn["space"] == "register":
            return "reg", lit(vn["offset"])
        if vn["space"] == "ram":
            return "ram", self._ram_addr_expr(vn["offset"])
        self.trap(f"wide-{vn['space']}")
        return None

    def big_fetch(self, loc: tuple[str, str], n: int, tmp: str) -> str:
        kind, a = loc
        if kind == "u":
            return f"memcpy({tmp}, {a}, {n}u);"
        if kind == "reg":
            return f"d2r_reg_getbuf(c, {a}, {tmp}, {n}u);"
        return f"d2r_loadbuf(c->mem, {a}, {tmp}, {n}u, {lit(self.cur['pc'])});"

    def big_store(self, loc: tuple[str, str], n: int, tmp: str) -> str:
        kind, a = loc
        if kind == "u":
            return f"memcpy({a}, {tmp}, {n}u);"
        if kind == "reg":
            return f"d2r_reg_putbuf(c, {a}, {tmp}, {n}u);"
        return f"d2r_storebuf(c->mem, {a}, {tmp}, {n}u, {lit(self.cur['pc'])});"

    def move_big(self, src: dict, dst: dict) -> None:
        n = src["size"]
        s, d = self.big_loc(src), self.big_loc(dst)
        if s is None or d is None:
            return
        if s[0] == "u" and d[0] == "u":
            self.lines.append(f"    memcpy({d[1]}, {s[1]}, {n}u);")
        elif s[0] == "u":
            self.lines.append(f"    {self.big_store(d, n, s[1])}")
        elif d[0] == "u":
            self.lines.append(f"    {self.big_fetch(s, n, d[1])}")
        else:
            self.lines.append(f"    {{ uint8_t b[{n}]; "
                              f"{self.big_fetch(s, n, 'b')} "
                              f"{self.big_store(d, n, 'b')} }}")

    # ---- wide (> 16-byte) integer varnodes ---------------------------------

    WIDE_BINARY = frozenset((                 # out, a, b of one width
        "INT_ADD", "INT_SUB", "INT_MULT", "INT_AND", "INT_OR", "INT_XOR"))
    WIDE_COMPARE = frozenset((                 # a, b of one width; out is a flag
        "INT_EQUAL", "INT_NOTEQUAL", "INT_LESS", "INT_LESSEQUAL",
        "INT_SLESS", "INT_SLESSEQUAL", "INT_CARRY", "INT_SCARRY",
        "INT_SBORROW"))
    WIDE_TRAPS = frozenset((                   # never in a real x86 dump
        "INT_DIV", "INT_SDIV", "INT_REM", "INT_SREM",
        "BOOL_NEGATE", "BOOL_AND", "BOOL_OR", "BOOL_XOR"))

    def wide_op(self, mnem: str, out, ins) -> bool:
        """True when `mnem` is an integer op over a varnode wider than 16
        bytes and emit_wide lowered it; False leaves the op to the ordinary
        paths, so a body without such a varnode is emitted as before."""
        if mnem not in WIDE_OPS or not any(
                v is not None and v["size"] > 16 for v in (out, *ins)):
            return False
        self.emit_wide(mnem, out, ins)
        return True

    def _wide_tmp_name(self, tag: str) -> str:
        self._wide_tmp += 1
        return f"w{tag}_{self._wide_tmp}"

    def wide_ptr(self, vn: dict, helper: str) -> str:
        """C pointer to the bytes of a wide operand: the unique file
        itself; register, ram and constant sources are materialized in a
        local little-endian array first."""
        self.wide_helpers.add(helper)
        size = vn["size"]
        if vn["space"] == "unique":
            return self.uniq_loc(vn["offset"])
        name = self._wide_tmp_name("src")
        if vn["space"] == "const":
            data = ", ".join(f"0x{(vn['offset'] >> (8 * i)) & 0xFF:02X}u"
                             for i in range(size))
            self.lines.append(f"    static const uint8_t {name}[{size}u] = "
                              f"{{{data}}};")
        elif vn["space"] in ("register", "ram"):
            self.lines.append(f"    uint8_t {name}[{size}u];")
            if vn["space"] == "register":
                self.lines.append(f"    d2r_reg_getbuf(c, {lit(vn['offset'])}, "
                                  f"{name}, {size}u);")
            else:
                self.lines.append(
                    f"    d2r_loadbuf(c->mem, {self._ram_addr_expr(vn['offset'])}, {name}, "
                    f"{size}u, {lit(self.cur['pc'])});")
        else:
            self.trap(f"space-{vn['space']}")
        return name

    def wide_result(self, out: dict, helper: str, call: str) -> None:
        """Emit `call` with the token D2RW_DST replaced by a pointer to the
        wide result: the unique varnode itself, or a local array that is
        then copied into a register / ram destination."""
        self.wide_helpers.add(helper)
        n = out["size"]
        if out["space"] == "unique":
            self.lines.append(f"    {call.replace('D2RW_DST', self.uniq_loc(out['offset']))};")
            return
        tmp = self._wide_tmp_name("res")
        self.lines.append(f"    {{ uint8_t {tmp}[{n}u]; "
                          f"{call.replace('D2RW_DST', tmp)};")
        if out["space"] == "register":
            self.lines.append(
                f"      d2r_reg_putbuf(c, {lit(out['offset'])}, {tmp}, {n}u); }}")
        elif out["space"] == "ram":
            self.lines.append(
                f"      d2r_storebuf(c->mem, {self._ram_addr_expr(out['offset'])}, {tmp}, "
                f"{n}u, {lit(self.cur['pc'])}); }}")
        else:
            self.trap(f"write-space-{out['space']}")
            self.lines.append("    }")

    def _wide_widths(self, reason: str, *vns, same: tuple = ()) -> bool:
        """Validation shared by emit_wide: every listed operand present and
        no wider than WIDE_MAX, and the operands named in `same` of one
        width (its first element; a flag output may be narrower). One trap
        names the first broken rule."""
        if any(v is None for v in vns):
            self.trap("missing-operand")
            return False
        widest = max(v["size"] for v in vns)
        if widest > WIDE_MAX:
            self.trap(f"value-width-{widest}")
            return False
        group = [v for v in same if v is not None]
        if len({v["size"] for v in group}) > 1:
            self.trap(reason)
            return False
        return True

    def emit_wide(self, mnem: str, out, ins) -> None:
        """Lower an integer op over varnodes wider than 16 bytes to the
        d2rw_* byte-array helpers, with P-code semantics: little-endian,
        wrap-around arithmetic, a shift count at or above the width gives
        0 (the sign fill for INT_SRIGHT)."""
        get = lambda i: ins[i] if i < len(ins) else None
        if out is None:
            self.trap("missing-operand")
            return
        a, b = get(0), get(1)
        n = out["size"]
        if mnem in self.WIDE_TRAPS:
            self.trap(f"wide-{mnem}")
            return
        if mnem in ("INT_ZEXT", "INT_SEXT"):
            if not self._wide_widths("operand-width-mismatch", out, a):
                return
            if a["size"] > n:
                self.trap("operand-width-mismatch")
                return
            name = "d2rw_zext" if mnem == "INT_ZEXT" else "d2rw_sext"
            src = self.wide_ptr(a, name)
            self.wide_result(out, name,
                             f"{name}(D2RW_DST, {n}u, {src}, {a['size']}u)")
            return
        if mnem == "PIECE":                 # out = hi:a ++ lo:b
            if not self._wide_widths("operand-width-mismatch", out, a, b):
                return
            if a["size"] + b["size"] != n:
                self.trap("operand-width-mismatch")
                return
            hi, lo = self.wide_ptr(a, "d2rw_zext"), self.wide_ptr(b, "d2rw_zext")
            self.wide_result(out, "d2rw_zext",
                             f"memset(D2RW_DST, 0, {n}u); "
                             f"memmove(D2RW_DST, {lo}, {b['size']}u); "
                             f"memmove(D2RW_DST + {b['size']}u, {hi}, {a['size']}u)")
            return
        if mnem == "SUBPIECE":              # out = bytes pos.. of a
            if not self._wide_widths("operand-width-mismatch", out, a, b):
                return
            if b["size"] > 16:
                self.trap("operand-width-mismatch")
                return
            src = self.wide_ptr(a, "d2rw_subpiece")
            pos = (f"{_u(b['offset'], b['size'])}u" if b["space"] == "const"
                   else f"(uint64_t)({self.read(b)})")
            call = f"d2rw_subpiece(D2RW_DST, {n}u, {src}, {a['size']}u, {pos})"
            if out["space"] == "unique":   # narrow or wide: written in place
                self.lines.append(
                    f"    {call.replace('D2RW_DST', self.uniq_loc(out['offset']))};")
            elif n > 16:
                self.wide_result(out, "d2rw_subpiece", call)
            else:
                tmp = self._wide_tmp_name("sub")
                self.lines.append(f"    {{ uint8_t {tmp}[{n}u]; "
                                  f"{call.replace('D2RW_DST', tmp)};")
                self.assign(out, (f"d2r_le_get({tmp}, {n}u)" if n <= 8
                                  else f"d2r_le_get128({tmp}, {n}u)"))
                self.lines.append("    }")
            return
        if mnem in ("INT_LEFT", "INT_RIGHT", "INT_SRIGHT"):
            if not self._wide_widths("operand-width-mismatch", out, a, b,
                                     same=(out, a)):
                return
            if b["size"] > 16:
                self.trap("operand-width-mismatch")
                return
            src = self.wide_ptr(a, "d2rw_shift")
            if b["space"] == "const":
                count = (f"{_u(b['offset'], 8)}ull" if not (b['offset'] >> 64)
                         else "~(uint64_t)0ull")
            elif b["size"] <= 8:
                count = f"(uint64_t)({self.read(b)})"
            else:                       # 9..16-byte count: any high bit
                tmp = self._wide_tmp_name("cnt")   # means ">= width"
                self.lines.append(f"    d2r_u128 {tmp} = {self.read(b)};")
                count = f"(({tmp} >> 64) ? ~(uint64_t)0u : (uint64_t){tmp})"
            kind = {"INT_LEFT": 0, "INT_RIGHT": 1, "INT_SRIGHT": 2}[mnem]
            self.wide_result(out, "d2rw_shift",
                             f"d2rw_shift(D2RW_DST, {src}, {n}u, {count}, {kind})")
            return
        if mnem in self.WIDE_COMPARE:
            if not self._wide_widths("operand-width-mismatch", out, a, b,
                                     same=(a, b)):
                return
            if n > 8:
                self.trap(f"value-width-{n}")
                return
            pa, pb = self.wide_ptr(a, "d2rw_cmp"), self.wide_ptr(b, "d2rw_cmp")
            w = a["size"]
            if mnem in ("INT_CARRY", "INT_SCARRY", "INT_SBORROW"):
                kind = {"INT_CARRY": 0, "INT_SCARRY": 1, "INT_SBORROW": 2}[mnem]
                expr = f"(uint64_t)d2rw_carry({pa}, {pb}, {w}u, {kind})"
                self.wide_helpers.add("d2rw_carry")
            else:
                kind = {"INT_EQUAL": 0, "INT_NOTEQUAL": 1, "INT_LESS": 2,
                        "INT_LESSEQUAL": 3, "INT_SLESS": 4,
                        "INT_SLESSEQUAL": 5}[mnem]
                expr = f"(uint64_t)d2rw_cmp({pa}, {pb}, {w}u, {kind})"
            self.assign(out, expr)
            return
        if mnem in ("POPCOUNT", "LZCOUNT"):
            if not self._wide_widths("operand-width-mismatch", out, a):
                return
            name = "d2rw_popcount" if mnem == "POPCOUNT" else "d2rw_lzcount"
            src = self.wide_ptr(a, name)
            expr = f"{name}({src}, {a['size']}u)"
            if n <= 8:
                self.assign(out, f"(uint64_t){expr}")
            else:
                self.wide_result(out, name, f"memset(D2RW_DST, 0, {n}u); "
                                 f"D2RW_DST[0] = (uint8_t)({expr});")
            return
        # INT_ADD/SUB/MULT/AND/OR/XOR/2COMP/NEGATE: out and inputs of one width
        binary = mnem in self.WIDE_BINARY
        if not self._wide_widths("operand-width-mismatch",
                                 *((out, a, b) if binary else (out, a)),
                                 same=(out, a, b)):
            return
        if binary:
            helper = {"INT_ADD": "d2rw_addsub", "INT_SUB": "d2rw_addsub",
                      "INT_MULT": "d2rw_mul", "INT_AND": "d2rw_logic",
                      "INT_OR": "d2rw_logic", "INT_XOR": "d2rw_logic"}[mnem]
            pa, pb = self.wide_ptr(a, helper), self.wide_ptr(b, helper)
            op = {"INT_ADD": "0, 0u", "INT_SUB": "1, 1u", "INT_MULT": None,
                  "INT_AND": "0", "INT_OR": "1", "INT_XOR": "2"}[mnem]
            call = (f"{helper}(D2RW_DST, {pa}, {pb}, {n}u)" if op is None
                    else f"{helper}(D2RW_DST, {pa}, {pb}, {n}u, {op})")
        elif mnem == "INT_2COMP":
            helper = "d2rw_neg"
            call = f"d2rw_neg(D2RW_DST, {self.wide_ptr(a, helper)}, {n}u)"
        else:                               # INT_NEGATE (bitwise not)
            helper = "d2rw_not"
            call = f"d2rw_not(D2RW_DST, {self.wide_ptr(a, helper)}, {n}u)"
        self.wide_result(out, helper, call)

    # ---- LOAD/STORE space + address -------------------------------------------

    def addr_expr(self, vn: dict | None) -> str:
        if vn is None:
            self.trap("missing-pointer")
            return "0"
        return f"(uint32_t)({self.read(vn)})"

    def mem_space(self, space_vn: dict | None) -> str:
        """Resolve LOAD/STORE input0 (the address-space id const) to a name.

        The exporter records the id as a const varnode; dumps may carry a
        `spaces` map (id -> name). Unmapped ids are treated as ram — the only
        addressable data space x86:LE:32 raw p-code actually loads/stores —
        and reported in the lift summary.
        """
        if space_vn is None:
            self.trap("missing-space")
            return "?"
        if space_vn["space"] == "const":
            sid = space_vn["offset"]
            if sid in self.m.spaces:
                return self.m.spaces[sid]
            self.m.unknown_space_ids.add(sid)
            return "ram"
        return space_vn["space"]

    # ---- per-op emission ---------------------------------------------------------

    def emit_op(self, op: dict) -> None:
        self.cur = op
        self._traps_before = self.trapped.total()
        self._hooks_before = self.hooked
        mnem = OP_ALIASES.get(op["op"], op["op"])
        ins = op["inputs"]
        out = op["out"][0] if op["out"] else None
        get = lambda i: ins[i] if i < len(ins) else None

        if self.wide_op(mnem, out, ins):      # > 16-byte integer varnodes
            self.finish_op(mnem)
            return

        fix = self.shr_of_fixes.get(self.cur_index)
        if fix is not None and fix.get("full_record"):
            # DT-013 succession: result-based SF/ZF/PF for count != 0
            # (Ghidra's record approximates SF via a count==1 special
            # case; modern x86 defines SF/ZF/PF from the RESULT for any
            # count > 0). count == 0 preserves the captured old values.
            # These stores are FORCED (never elided): the difftest
            # compares final flag state, so the corrected record must
            # survive the dead-flag elision to overwrite the stale image.
            tag = fix["tag"]
            res = f"({self.read(fix['dest'])} & {lit((1 << fix['width']) - 1, 4)})"
            w = fix["width"]
            name = fix["flag"]
            if name == "SF":
                expr = f"({tag}_count == 0u ? {tag}_sf : " \
                       f"(({res}) >> {w - 1}u) & 1u)"
            elif name == "ZF":
                expr = f"({tag}_count == 0u ? {tag}_zf : " \
                       f"({res}) == 0u ? 1u : 0u)"
            else:
                expr = f"({tag}_count == 0u ? {tag}_pf : " \
                       f"(d2r_popcount((uint32_t)({res}) & 0xffu, 1u) % 2u) ^ 1u)"
            self.lines.append(f"    d2r_reg_put(c, {lit(out['offset'])}, 1u, "
                              f"{expr});  /* DT-013 record repair */")
            self.finish_op(mnem)
            return
        if fix is not None:
            # The validated sink is the bad shift mux's INT_OR. Preserve its
            # existing choice when OF is undefined (masked count > 1).
            tag = fix["tag"]
            w = fix["width"]
            fallback = f"(({self.read(get(0))}) | ({self.read(get(1))}))"
            if fix.get("is_shl"):
                of1 = f"((({tag}_operand >> {w - 1}u) ^ ({tag}_operand >> {w - 2}u)) & 1u)"
            else:
                of1 = f"(({tag}_operand >> {w - 1}u) & 1u)"
            self.assign(out, f"({tag}_count == 0u ? {tag}_of : "
                             f"{tag}_count == 1u ? {of1} : {fallback})")
            self.finish_op(mnem)
            return

        # constant folding: pure op over all-const inputs
        if mnem in FOLDABLE_OPS and out is not None and out["size"] <= 8 \
                and ins and all(v is not None and v.get("space") == "const"
                                for v in ins) \
                and not (self.m.reloc_base is not None
                         and any(self._const_reloc_rva(v) is not None for v in ins)):
            folded = fold_const_op(mnem, ins, out["size"])
            if folded is not None:
                self.assign(out, lit(folded, out["size"]))
                self.finish_op(mnem)
                return

        if mnem in ("COPY", "INDIRECT"):
            # raw-p-code INDIRECT: "this value, unless the call at input[1]
            # clobbered it" — any real clobber is written explicitly by the
            # clobbering instruction's own ops, so copy is the faithful lift.
            self.copy(get(0), out)
            if mnem == "COPY":
                self.track_x87_top(get(0), out)
                src = get(0)
                if out and src and out["space"] == "register" \
                        and out["offset"] == OF_OFF and src["space"] == "const" \
                        and src["offset"] == 0 and not self.af_dead():
                    # and/or/xor/test clear OF and CF; AF reads as 0 too
                    self.lines.append(f"    d2r_reg_put(c, {lit(AF_OFF)}, 1u, "
                                      f"0x0u);  /* AF */")

        elif mnem == "LOAD":
            self.emit_load(out, get(0), get(1))

        elif mnem == "STORE":
            self.emit_store(get(0), get(1), get(2))

        elif mnem in ("INT_ADD", "INT_SUB", "INT_MULT",
                      "INT_AND", "INT_OR", "INT_XOR"):
            sym = {"INT_ADD": "+", "INT_SUB": "-", "INT_MULT": "*",
                   "INT_AND": "&", "INT_OR": "|", "INT_XOR": "^"}[mnem]
            self.binary_arith(out, get(0), get(1),
                              lambda a, b, s: f"({a} {sym} {b})")

        elif mnem in ("INT_DIV", "INT_SDIV", "INT_REM", "INT_SREM"):
            helper = {"INT_DIV": "d2r_div", "INT_SDIV": "d2r_sdiv",
                      "INT_REM": "d2r_rem", "INT_SREM": "d2r_srem"}[mnem]
            self.binary_arith(out, get(0), get(1),
                              lambda a, b, s, h=helper:
                              f"{h}({a}, {b}, {s}u, {lit(self.cur['pc'])})",
                              max_size=8)

        elif mnem == "INT_LEFT":
            self.emit_shift(out, get(0), get(1), "left")
        elif mnem == "INT_RIGHT":
            self.emit_shift(out, get(0), get(1), "right")
        elif mnem == "INT_SRIGHT":
            self.emit_shift(out, get(0), get(1), "sar")

        elif mnem == "INT_NEGATE":
            self.unary(out, get(0), lambda a, s: f"(~{a})")
        elif mnem == "INT_2COMP":
            self.unary(out, get(0), lambda a, s: f"(0u - {a})")

        elif mnem == "INT_EQUAL":
            self.cmp_arith(out, get(0), get(1), "==")
        elif mnem == "INT_NOTEQUAL":
            self.cmp_arith(out, get(0), get(1), "!=")
        elif mnem == "INT_LESS":
            self.cmp_arith(out, get(0), get(1), "<")
        elif mnem == "INT_LESSEQUAL":
            self.cmp_arith(out, get(0), get(1), "<=")
        elif mnem == "INT_SLESS":
            self.scmp_arith(out, get(0), get(1), "<")
        elif mnem == "INT_SLESSEQUAL":
            self.scmp_arith(out, get(0), get(1), "<=")

        elif mnem == "INT_CARRY":
            self.emit_carry(out, get(0), get(1))
        elif mnem == "INT_SCARRY":
            self.emit_scarry(out, get(0), get(1))
        elif mnem == "INT_SBORROW":
            self.emit_sborrow(out, get(0), get(1))

        elif mnem == "INT_ZEXT":
            src = get(0)
            if out and src and out["size"] > 8 and src["size"] <= 8:
                self.unary(out, src, lambda a, s: f"((d2r_u128)({a}))")
            else:
                self.unary(out, src, lambda a, s: f"({a})")
        elif mnem == "INT_SEXT":
            src = get(0)
            ssize = src["size"] if src else 0
            if src and ssize > 8:
                self.trap("INT_SEXT-wide-input")
            elif out and out["size"] > 8:
                self.unary(out, src,
                           lambda a, s: f"d2r_sext128({a}, {ssize}u)")
            else:
                self.unary(out, src, lambda a, s: f"d2r_sext({a}, {ssize}u)")

        elif mnem == "SUBPIECE":
            self.emit_subpiece(out, get(0), get(1))
        elif mnem == "PIECE":
            self.emit_piece(out, get(0), get(1))

        elif mnem == "BOOL_NEGATE":
            self.unary(out, get(0), lambda a, s: f"(uint64_t)(({a}) == 0)")
        elif mnem in ("BOOL_AND", "BOOL_OR", "BOOL_XOR"):
            sym = {"BOOL_AND": "&", "BOOL_OR": "|", "BOOL_XOR": "^"}[mnem]
            self.binary_arith(out, get(0), get(1),
                              lambda a, b, s: f"(({a}) {sym} ({b}))")

        elif mnem == "POPCOUNT":
            ssize = get(0)["size"] if get(0) else 0
            fn = "d2r_popcount128" if ssize > 8 else "d2r_popcount"
            self.unary(out, get(0),
                       lambda a, s: f"(uint64_t){fn}({a}, {ssize}u)",
                       check_out=False)
        elif mnem == "LZCOUNT":
            ssize = get(0)["size"] if get(0) else 0
            if ssize > 8:
                self.trap("LZCOUNT-wide")
            else:
                self.unary(out, get(0),
                           lambda a, s: f"(uint64_t)d2r_lzcount({a}, {ssize}u)",
                           check_out=False)

        elif mnem in FLOAT_BINARY:
            self.emit_float_binary(mnem, out, get(0), get(1))
        elif mnem in FLOAT_UNARY:
            self.emit_float_unary(mnem, out, get(0))

        elif mnem == "INT2FLOAT":
            self.emit_int2float(out, get(0), signed=True)
        elif mnem == "UINT2FLOAT":
            self.emit_int2float(out, get(0), signed=False)
        elif mnem == "FLOAT2FLOAT":
            self.emit_float2float(out, get(0))
        elif mnem == "TRUNC":
            self.emit_trunc(out, get(0))

        elif mnem == "BRANCH":
            self.emit_branch(get(0), cond=None)
        elif mnem == "CBRANCH":
            self.emit_branch(get(0), cond=self.read(get(1)))
        elif mnem == "BRANCHIND":
            self.emit_branchind()
        elif mnem == "CALL":
            self.emit_call(get(0))
        elif mnem == "CALLIND":
            vector = self.swi_vector(get(0))
            if vector is not None:
                # `call [swi(n)]`: the software interrupt itself
                self.lines.append(
                    f"    d2r_interrupt(c, {lit(vector, 1)}, {lit(op['pc'])}, "
                    f"{lit(op['next'])});")
            else:
                self.lines.append(
                    f"    d2r_dispatch(c, (uint32_t)({self.read(get(0))}), "
                    f"{lit(op['pc'])});")
            self.emit_stop_guard()
        elif mnem == "RETURN":
            self.lines.append("    return;")

        elif mnem == "CALLOTHER":
            self.emit_callother(op, out)

        elif mnem == "PCODEFAIL":
            self.trap("PCODEFAIL")
            self.lines.append("    return;")

        else:
            self.trap(f"unsupported-op-{mnem}")

        self.finish_op(mnem)

    # ---- x87 TOP (DT-010) ---------------------------------------------------------

    def _st_index(self, vn: dict | None) -> int | None:
        if vn and vn["space"] == "register" and vn["size"] == 10:
            d = vn["offset"] - ST_OFF
            if 0 <= d < 0x80 and d % 0x10 == 0:
                return d // 0x10
        return None

    def track_x87_top(self, src: dict | None, dst: dict | None) -> None:
        """Ghidra pushes by rotating ST7<-ST6 ... ST1<-ST0 and pops by
        ST0<-ST1 ... ST6<-ST7. When the current instruction holds a complete
        rotation, the copy ST1<-ST0 (push) / ST6<-ST7 (pop) moves TOP."""
        s, d = self._st_index(src), self._st_index(dst)
        if s is None or d is None or (s, d) not in ((0, 1), (7, 6)):
            return
        copies = self._st_copies()
        if (s, d) == (0, 1) and all((i - 1, i) in copies for i in range(1, 8)):
            self.lines.append("    d2r_x87_top_add(c, -1);  /* x87 push */")
        elif (s, d) == (7, 6) and all((i + 1, i) in copies for i in range(7)):
            self.lines.append("    d2r_x87_top_add(c, 1);   /* x87 pop */")

    def _st_copies(self) -> set[tuple[int, int]]:
        first, last = self.insn[self.cur["pc"]]
        out = set()
        for o in self.ops[first:last + 1]:
            if o["op"] == "COPY" and o["inputs"] and o["out"]:
                s, d = self._st_index(o["inputs"][0]), self._st_index(o["out"][0])
                if s is not None and d is not None:
                    out.add((s, d))
        return out

    # ---- arithmetic helpers ----------------------------------------------------

    def unary(self, out: dict | None, src: dict | None, f,
              check_out: bool = True) -> None:
        size = out["size"] if out else 0
        if out and check_out and size > 16:
            self.trap(f"value-width-{size}")
            return
        self.assign(out, f(self.read(src), size))

    def _width_check(self, out: dict | None, a: dict | None, b: dict | None,
                     use_a_width: bool, max_size: int = 16) -> int:
        """Common width validation; returns the operation width or 0 on trap."""
        if out is None:
            return 0
        size = (a["size"] if (use_a_width and a) else out["size"])
        if size > max_size or (a and a["size"] != size) \
                or (b and b["size"] != size):
            self.trap("operand-width-mismatch" if size <= max_size
                      else f"value-width-{size}")
            return 0
        return size

    def binary_arith(self, out: dict | None, a: dict | None, b: dict | None,
                     f, max_size: int = 16) -> None:
        if not self._width_check(out, a, b, use_a_width=False,
                                 max_size=max_size):
            return
        self.assign(out, f(self.read(a), self.read(b), out["size"]))

    def cmp_arith(self, out: dict | None, a: dict | None, b: dict | None,
                  sym: str) -> None:
        """Unsigned/compare ops: operand width decides, out is 0/1."""
        if not self._width_check(out, a, b, use_a_width=True):
            return
        # algebraic identities valid for every x (kills -Wtype-limits from
        # the ubiquitous `cmp x, 0` pattern):
        #   x <u 0          == 0        x <=u max == 1
        if sym == "<" and b is not None and b["space"] == "const" \
                and _u(b["offset"], b["size"]) == 0:
            self.assign(out, "0u")
            return
        if sym == "<=" and b is not None and b["space"] == "const" \
                and b["size"] <= 8 \
                and _u(b["offset"], b["size"]) == mask(b["size"]):
            self.assign(out, "1u")
            return
        av, bv = self.read(a), self.read(b)
        self.assign(out, f"(uint64_t)(({av}) {sym} ({bv}))")

    def scmp_arith(self, out: dict | None, a: dict | None, b: dict | None,
                   sym: str) -> None:
        if not self._width_check(out, a, b, use_a_width=True, max_size=8):
            return
        size = a["size"]
        av, bv = self.read(a), self.read(b)
        self.assign(out, f"(uint64_t)((int64_t)d2r_sext({av}, {size}u) {sym} "
                         f"(int64_t)d2r_sext({bv}, {size}u))")

    def emit_shift(self, out: dict | None, a: dict | None, cnt: dict | None,
                   kind: str) -> None:
        """P-code shift semantics: count >= width gives 0 / sign fill (no UB).
        The count operand may have any width (x86 `shl r32, cl` shifts a
        4-byte value by a 1-byte count; `shld` mixes 8- and 4-byte)."""
        if out is None or a is None or cnt is None:
            self.trap("missing-operand")
            return
        size = out["size"]
        if a["size"] != size or size > 16 or cnt["size"] > 8:
            self.trap("operand-width-mismatch")
            return
        w = size * 8
        av, cv = self.read(a), self.read(cnt)
        if cnt["space"] == "const":
            n = _u(cnt["offset"], cnt["size"])
            if kind == "left":
                self.assign(out, "0u" if n >= w else f"(({av}) << {n}u)")
            elif kind == "right":
                self.assign(out, "0u" if n >= w else f"(({av}) >> {n}u)")
            elif size > 8:
                self.trap("INT_SRIGHT-wide")
            else:
                self.assign(out, f"((uint64_t)((int64_t)d2r_sext({av}, {size}u)"
                                 f" >> {min(n, w - 1)}u))")
            return
        if kind == "left":
            expr = f"(({cv}) >= {w}u ? 0u : (({av}) << ({cv})))"
        elif kind == "right":
            expr = f"(({cv}) >= {w}u ? 0u : (({av}) >> ({cv})))"
        elif size > 8:
            self.trap("INT_SRIGHT-wide")
            return
        else:  # sar: sign fill — clamp count to width-1
            expr = (f"((uint64_t)((int64_t)d2r_sext({av}, {size}u) >> "
                    f"(({cv}) < {w}u ? ({cv}) : {w - 1}u)))")
        self.assign(out, expr)

    # ---- instruction-level SHR OF correction (DT-013) ---------------------

    @staticmethod
    def _shift_const(expr: tuple | None, value: int) -> bool:
        return expr is not None and expr[0] == "const" and expr[2] == value

    @staticmethod
    def _shift_same_source(a: tuple, b: tuple) -> bool:
        # A memory rm operand is read twice before the raw value shift.
        # The caller verifies both LOADs precede the shift and no STORE
        # precedes it. Capture the value actually shifted, reusing that
        # existing LOAD; a later flag LOAD is not an original operand.
        return a == b or (a[0] == b[0] == "LOAD" and a[1:-1] == b[1:-1])

    def _shr_bytes_match(self, pc: int, nxt: int, source: tuple,
                         count_source: tuple, width: int,
                         is_shl: bool = False) -> bool:
        """Validate the SHR group-2 encoding when an image view is available.

        Without image bytes the complete raw-P-code pattern is the evidence.
        A supplied reader that cannot prove the instruction never falls back
        to pattern-only acceptance.
        """
        if self.m.code_reader is None:
            return True
        if not 1 <= nxt - pc <= 15:
            return False
        try:
            data = self.m.code_reader(pc, nxt - pc)
        except Exception:                                  # noqa: BLE001
            return False
        if data is None or len(data) != nxt - pc:
            return False
        pos = 0
        operand16 = address16 = False
        prefixes = set()
        while pos < len(data) and data[pos] in (0x26, 0x2E, 0x36, 0x3E,
                                               0x64, 0x65, 0x66, 0x67):
            prefix = data[pos]
            if prefix in prefixes:     # ambiguous/redundant prefix contexts
                return False
            prefixes.add(prefix)
            operand16 |= prefix == 0x66
            address16 |= prefix == 0x67
            pos += 1
        if pos + 2 > len(data):
            return False
        opcode, modrm = data[pos:pos + 2]
        if opcode not in (0xC0, 0xC1, 0xD2, 0xD3) \
                or ((modrm >> 3) & 7) != (4 if is_shl else 5):
            return False
        encoded_width = 8 if opcode in (0xC0, 0xD2) else 16 if operand16 else 32
        if width != encoded_width:
            return False
        mod, rm = modrm >> 6, modrm & 7
        if address16 and mod != 3:
            length = 1 + (2 if mod == 0 and rm == 6 or mod == 2 else
                          1 if mod == 1 else 0)
        else:
            length = _modrm_len(data, pos + 1)
        if not length:
            return False
        end = pos + 1 + length
        if mod == 3:
            offset = (4 * rm if width != 8 or rm < 4 else 4 * (rm - 4) + 1)
            if source[:3] != ("register", width // 8, offset):
                return False
        elif source[0] != "LOAD":
            return False
        if opcode in (0xC0, 0xC1):
            return (end + 1 == len(data) and count_source[0] == "const"
                    and count_source[2] == data[end])
        return (end == len(data)
                and count_source[:3] == ("register", 1, 4))

    def find_shr_of_fixes(self) -> None:
        """Recognize the defective SHR mux by per-instruction def/use data.

        COPY aliases and overwritten unique slots are resolved as immutable
        expression trees. Partial unique aliases, control flow, unexpected
        flag writes and unproved byte encodings decline the correction. The
        pattern is specific to SHR, not SHRD, SAR, SHL or a generic INT_RIGHT.
        """
        if self.m.language_id and "x86:LE:32" not in self.m.language_id:
            return
        flags = {CF_OFF, 0x202, 0x206, 0x207, OF_OFF}
        pure = {"INT_AND", "INT_OR", "INT_MULT", "INT_SUB", "INT_RIGHT",
                "INT_LEFT", "INT_XOR",
                "INT_EQUAL", "INT_NOTEQUAL", "INT_SLESS", "BOOL_NEGATE",
                "POPCOUNT"}
        for pc, (first, last) in self.insn.items():
            ops = self.ops[first:last + 1]
            if not any(o["op"] == "INT_OR" and o.get("out")
                       and o["out"][0].get("space") == "register"
                       and o["out"][0].get("offset") == OF_OFF for o in ops):
                continue
            if any(o["op"] not in pure | {"COPY", "LOAD", "STORE"} for o in ops):
                continue
            written_flags = [v["offset"] for o in ops for v in o.get("out", [])
                             if v and v.get("space") == "register"
                             and v.get("offset") in flags]
            if set(written_flags) != flags or len(written_flags) != len(flags):
                continue
            values: dict[tuple, tuple | None] = {}
            writes: list[tuple] = []
            candidates, sinks, stores = [], [], []

            def read(vn):
                if vn is None:
                    return None
                space, size, offset = vn["space"], vn["size"], vn["offset"]
                if space == "const":
                    return ("const", size, _u(offset, size))
                key = (space, offset, size)
                if key in values:
                    return values[key]
                if space == "register":
                    version = next((i for s, off, n, i in reversed(writes)
                                    if s == space and off < offset + size
                                    and offset < off + n), -1)
                    return ("register", size, offset, version)
                return None

            for index in range(first, last + 1):
                op = self.ops[index]
                out = op["out"][0] if op.get("out") else None
                args = [read(v) for v in op["inputs"]]
                expr = None
                if out and all(a is not None for a in args):
                    if op["op"] == "COPY" and len(args) == 1:
                        expr = args[0] if out["size"] == op["inputs"][0]["size"] else None
                    elif op["op"] == "LOAD" and len(args) == 2:
                        expr = ("LOAD", out["size"], *args, index)
                    elif op["op"] in pure:
                        expr = (op["op"], out["size"], *args)
                if op["op"] in ("INT_RIGHT", "INT_LEFT") and out \
                        and out["size"] in (1, 2, 4) \
                        and len(args) == 2 and args[0] is not None \
                        and args[1] is not None and args[1][0] == "INT_AND" \
                        and args[1][1] in (1, 2, 4) \
                        and out["size"] == op["inputs"][0]["size"]:
                    count = args[1]
                    source = count[2]
                    if self._shift_const(count[3], 31) and (
                            source[:3] == ("register", 1, 4) and source[3] == -1
                            or source[0] == "const"
                            and source[1] in (1, 2, 4)):
                        # (const count of any value: the reduced-OF fix's
                        # count>1 arm folds to the sink's own p-code OR —
                        # semantics-preserving — and the full-record
                        # succession needs result-based SF/ZF/PF for
                        # every count)
                        if out["space"] in ("register", "unique"):
                            candidates.append({"index": index, "operand": op["inputs"][0],
                                               "count": op["inputs"][1], "source": args[0],
                                               "count_expr": count, "count_source": source,
                                               "result": expr, "dest": out,
                                               "is_shl": op["op"] == "INT_LEFT",
                                               "stores_before": len(stores)})
                if op["op"] == "STORE":
                    stores.append((index, args))
                if out:
                    if out["space"] == "register" and out["offset"] in flags:
                        sinks.append((index, expr, out["offset"]))
                    space, offset, size = out["space"], out["offset"], out["size"]
                    for key in list(values):
                        if key[0] == space and key[1] < offset + size \
                                and offset < key[1] + key[2]:
                            del values[key]
                    values[(space, offset, size)] = expr
                    writes.append((space, offset, size, index))
            if len(candidates) != 1 or len(sinks) != 1:
                # DT-013 succession: the FULL shr flag record (all five
                # flag sinks) is the same defect family — Ghidra's SF/ZF
                # are count==1-approximations instead of result-based.
                # Validated full records repair SF/ZF/PF (result-based
                # when count != 0), keep the p-code CF (correct: last bit
                # shifted out), and keep the OF fallback arms.
                if len(candidates) == 1 and len(sinks) == 5:
                    offs = sorted(off for _s, _e, off in sinks)
                    if offs == sorted((CF_OFF, 0x202, 0x206, 0x207, OF_OFF)):
                        candidate = candidates[0]
                        if not candidate["stores_before"] \
                                and candidate["index"] < min(s for s, _e, _o
                                                             in sinks):
                            dest = candidate["dest"]
                            register_outputs = [
                                (index, v) for index in range(first, last + 1)
                                for v in self.ops[index].get("out", [])
                                if v and v.get("space") == "register"]
                            if all(v["offset"] in flags and v["size"] == 1
                                   or v == dest
                                   for _index, v in register_outputs):
                                size = dest["size"]
                                ok_enc = False
                                if dest["space"] == "register":
                                    offsets = ({0, 1, 4, 5, 8, 9, 12, 13}
                                               if size == 1
                                               else set(range(0, 32, 4)))
                                    ok_enc = (dest["offset"] in offsets
                                              and candidate["source"][:3]
                                              == ("register", size,
                                                  dest["offset"])
                                              and not stores)
                                elif (candidate["source"][0] == "LOAD"
                                      and len(stores) == 1
                                      and stores[0][0] > candidate["index"]
                                      and len(stores[0][1]) == 3
                                      and tuple(stores[0][1][:2])
                                          == candidate["source"][2:4]
                                      and stores[0][1][2]
                                          == candidate["result"]):
                                    ok_enc = True
                                if ok_enc and not candidate["is_shl"]:
                                    of_expr = next(
                                        (e for _s, e, off in sinks
                                         if off == OF_OFF), None)
                                    # Reject unrelated-operand / post-store LOAD
                                    # in SHR's OF mux if INT_SLESS is present.
                                    if of_expr is not None and of_expr[:2] == ("INT_OR", 1) and len(of_expr) == 4:
                                        cond = ("INT_EQUAL", 1, candidate["count_expr"], ("const", 1, 1))
                                        neg = ("BOOL_NEGATE", 1, cond)
                                        zero_arm = ("INT_MULT", 1, cond, ("const", 1, 0))
                                        arms = list(of_expr[2:])
                                        if zero_arm in arms:
                                            arms.remove(zero_arm)
                                            arm = arms[0]
                                            if arm[:3] == ("INT_MULT", 1, neg) and len(arm) == 4:
                                                sign = arm[3]
                                                if sign[:2] == ("INT_SLESS", 1) and len(sign) == 4:
                                                    if (sign[3] != ("const", size, 0)
                                                            or not self._shift_same_source(candidate["source"], sign[2])
                                                            or (sign[2][0] == "LOAD" and sign[2][-1] >= candidate["index"])):
                                                        ok_enc = False
                                if ok_enc:
                                    width = size * 8
                                    if self._shr_bytes_match(
                                            pc, ops[0]["next"],
                                            candidate["source"],
                                            candidate["count_source"], width,
                                            is_shl=candidate["is_shl"]):
                                        fix = {"operand": candidate["operand"],
                                               "count": candidate["count"],
                                               "width": width,
                                               "tag": f"shr_{candidate['index']}",
                                               "dest": dest,
                                               "is_shl": candidate["is_shl"],
                                               "full_record": True}
                                        for s, _e, flag_off in sinks:
                                            if flag_off == CF_OFF:
                                                continue  # p-code CF correct
                                            if flag_off == OF_OFF:
                                                # the existing reduced-OF
                                                # emit handles this sink
                                                # verbatim (its fallback
                                                # arms come from the
                                                # sink's own INT_OR inputs)
                                                self.shr_of_fixes[s] = {
                                                    "operand": candidate["operand"],
                                                    "count": candidate["count"],
                                                    "width": width,
                                                    "is_shl": candidate["is_shl"],
                                                    "tag": fix["tag"]}
                                                continue
                                            name = {0x202: "PF", 0x206: "ZF",
                                                    0x207: "SF"}[flag_off]
                                            self.shr_of_fixes[s] = dict(
                                                fix, flag=name)
                                        self.shr_of_snapshots[
                                            candidate["index"]] = dict(
                                            fix, captures=("count", "operand",
                                                           "of", "sf", "zf",
                                                           "pf"))
                continue
            candidate = candidates[0]
            sink, expr, _sink_off = sinks[0]
            if expr is None or expr[:2] != ("INT_OR", 1) or len(expr) != 4:
                continue
            if candidate["index"] >= sink or candidate["stores_before"]:
                continue
            count = candidate["count_expr"]
            condition = ("INT_EQUAL", 1, count, ("const", 1, 1))
            negative = ("BOOL_NEGATE", 1, condition)
            arms = list(expr[2:])
            zero_arm = ("INT_MULT", 1, condition, ("const", 1, 0))
            if zero_arm not in arms:
                continue
            arms.remove(zero_arm)
            arm = arms[0]
            if arm[:3] != ("INT_MULT", 1, negative) or len(arm) != 4:
                continue
            sign = arm[3]
            size = candidate["dest"]["size"]
            if sign[:2] != ("INT_SLESS", 1) or len(sign) != 4 \
                    or sign[3] != ("const", size, 0) \
                    or not self._shift_same_source(candidate["source"], sign[2]):
                continue
            if sign[2][0] == "LOAD" and sign[2][-1] >= candidate["index"]:
                continue
            dest = candidate["dest"]
            register_outputs = [(index, v) for index in range(first, last + 1)
                                for v in self.ops[index].get("out", [])
                                if v and v.get("space") == "register"]
            if any(v["offset"] in flags and (v["size"] != 1
                       or index <= candidate["index"])
                   or v["offset"] not in flags and v != dest
                   for index, v in register_outputs):
                continue
            if dest["space"] == "register":
                offsets = ({0, 1, 4, 5, 8, 9, 12, 13} if size == 1
                           else set(range(0, 32, 4)))
                if dest["offset"] not in offsets:
                    continue
                if candidate["source"][:3] != ("register", size, dest["offset"]) \
                        or stores:
                    continue
            elif not (candidate["source"][0] == "LOAD" and len(stores) == 1
                      and stores[0][0] > candidate["index"] and len(stores[0][1]) == 3
                      and tuple(stores[0][1][:2]) == candidate["source"][2:4]
                      and stores[0][1][2] == candidate["result"]):
                continue
            if dest["space"] == "unique" and any(
                    op["op"] == "LOAD" and (
                        not op.get("out") or op["out"][0]["size"] != size)
                    for op in ops):
                continue
            width = size * 8
            if not self._shr_bytes_match(pc, ops[0]["next"], candidate["source"],
                                         candidate["count_source"], width):
                continue
            fix = {"operand": candidate["operand"], "count": candidate["count"],
                   "width": width, "tag": f"shr_{candidate['index']}"}
            self.shr_of_fixes[sink] = fix
            self.shr_of_snapshots[candidate["index"]] = fix

    def find_integer_fixes(self) -> None:
        """Recognize x86 carry-in arithmetic and narrowing divide dataflow.

        This is deliberately separate from generic P-code arithmetic. Require
        the x86 language, complete CF/OF carry-in chains or both architectural
        quotient/remainder sinks, and (when supplied) matching image bytes.
        Unknown/partially aliased temporaries and control flow decline fixes.
        """
        if self.m.language_id != "x86:LE:32:default":
            return
        pure = {"COPY", "INT_ZEXT", "INT_SEXT", "INT_LEFT", "INT_OR",
                "PIECE", "SUBPIECE", "INT_ADD", "INT_SUB", "INT_CARRY",
                "INT_SCARRY", "INT_SBORROW", "INT_LESS", "BOOL_OR",
                "BOOL_XOR", "INT_SLESS", "INT_EQUAL", "INT_AND", "POPCOUNT",
                "INT_DIV", "INT_SDIV", "INT_REM", "INT_SREM"}
        reg = lambda off, n: ("register", n, off)
        const = lambda v, n: ("const", n, v)
        for pc, (first, last) in self.insn.items():
            ops = self.ops[first:last + 1]
            mnemonics = {o["op"] for o in ops}
            if not (mnemonics & {"INT_DIV", "INT_SDIV"} or
                    {"BOOL_XOR", "BOOL_OR"} <= mnemonics and
                    mnemonics & {"INT_SCARRY", "INT_SBORROW"}):
                continue
            if any(o["op"] not in pure | {"LOAD", "STORE"} for o in ops):
                continue
            values, records, writes, stores = {}, [], [], []
            memory_version = 0

            def read(v):
                key = (v["space"], v["offset"], v["size"])
                if v["space"] == "const":
                    return const(_u(v["offset"], v["size"]), v["size"])
                if key in values:
                    return values[key]
                if any(s == key[0] and off < key[1] + key[2]
                       and key[1] < off + n for s, off, n in writes):
                    return None
                return reg(v["offset"], v["size"]) if key[0] == "register" else None

            for index in range(first, last + 1):
                op = self.ops[index]
                args = tuple(read(v) for v in op["inputs"])
                out = op["out"][0] if op.get("out") else None
                expr = None
                if out and all(a is not None for a in args):
                    if op["op"] == "COPY" and len(args) == 1:
                        expr = args[0] if out["size"] == op["inputs"][0]["size"] else None
                    elif op["op"] == "LOAD":
                        expr = ("LOAD", out["size"], *args, memory_version)
                    else:
                        expr = (op["op"], out["size"], *args)
                records.append((index, op, args, expr))
                if op["op"] == "STORE":
                    stores.append((index, args))
                    memory_version += 1
                if out:
                    key = (out["space"], out["offset"], out["size"])
                    for old in list(values):
                        if old[0] == key[0] and old[1] < key[1] + key[2] \
                                and key[1] < old[1] + old[2]:
                            del values[old]
                    values[key] = expr
                    writes.append(key)

            divs = [r for r in records if r[1]["op"] in ("INT_DIV", "INT_SDIV")]
            if len(divs) == 1 and not stores:
                index, op, args, quotient = divs[0]
                signed = op["op"] == "INT_SDIV"
                sinks = [(i, o["out"][0], e) for i, o, a, e in records
                         if o.get("out") and o["out"][0]["space"] == "register"]
                if len(sinks) != 2 or len(args) != 2 or None in args:
                    continue
                n = sinks[0][1]["size"]
                if n not in (1, 2, 4):
                    continue
                dividend, divisor = args
                expected = reg(0, 2) if n == 1 else (
                    "INT_OR", 2*n,
                    ("INT_LEFT", 2*n, ("INT_ZEXT", 2*n, reg(8, n)), const(n*8, 4)),
                    ("INT_ZEXT", 2*n, reg(0, n)))
                remainder = ("INT_SREM" if signed else "INT_REM", 2*n, *args)
                if dividend != expected or divisor[:2] != (
                        "INT_SEXT" if signed else "INT_ZEXT", 2*n) \
                        or len(divisor) != 3 or divisor[2][1] != n \
                        or quotient[:2] != (op["op"], 2*n):
                    continue
                if [(v["offset"], v["size"], e) for _, v, e in sinks] != [
                        (0, n, ("SUBPIECE", n, quotient, const(0, 4))),
                        (1 if n == 1 else 8, n,
                         ("SUBPIECE", n, remainder, const(0, 4)))]:
                    continue
                if sinks[0][0] <= index or any(i < index for i, _, _ in sinks):
                    continue
                if not self._integer_bytes_match(pc, ops[0]["next"],
                                                 "idiv" if signed else "div", n,
                                                 divisor[2]):
                    continue
                self.integer_div_guards[index] = {"size": n, "signed": signed}
                continue

            # The first arithmetic stage is a+b / a-b. The second adds /
            # subtracts the saved incoming CF; both flag chains must agree.
            for index, op, args, stage in records:
                if op["op"] not in ("INT_ADD", "INT_SUB") or stage is None:
                    continue
                n = op["out"][0]["size"]
                if n not in (1, 2, 4) or len(args) != 2:
                    continue
                a, b = args
                if a[1] != n or b[1] != n:
                    continue
                carry = reg(CF_OFF, 1) if n == 1 else ("INT_ZEXT", n, reg(CF_OFF, 1))
                result = (op["op"], n, stage, carry)
                finals = [r for r in records if r[3] == result]
                if len(finals) != 1:
                    continue
                sink, final, _, _ = finals[0]
                add = op["op"] == "INT_ADD"
                cfop, ofop = ("INT_CARRY", "INT_SCARRY") if add else ("INT_LESS", "INT_SBORROW")
                cf = ("BOOL_OR", 1, (cfop, 1, a, b), (cfop, 1, stage, carry))
                of = ("BOOL_XOR", 1, (ofop, 1, a, b), (ofop, 1, stage, carry))
                if values.get(("register", CF_OFF, 1)) != cf \
                        or values.get(("register", OF_OFF, 1)) != of:
                    continue
                dest = final["out"][0]
                nonflags = [(i, o["out"][0]) for i, o, _, _ in records
                            if o.get("out") and o["out"][0]["space"] == "register"
                            and o["out"][0]["offset"] not in
                            {CF_OFF, OF_OFF, 0x202, 0x206, 0x207}]
                if dest["space"] == "register":
                    if a != reg(dest["offset"], n) or nonflags != [(sink, dest)] or stores:
                        continue
                elif not (a[0] == "LOAD" and a[-1] == 0 and not nonflags
                          and len(stores) == 1 and stores[0][0] > sink
                          and stores[0][1] == (*a[2:4], result)):
                    continue
                if not self._integer_bytes_match(pc, ops[0]["next"],
                                                 "adc" if add else "sbb", n, b, a):
                    continue
                carry_vn = final["inputs"][1]
                # Snapshot only a saved CF already defined at the first
                # stage, with no overlapping redefinition before its use.
                def overlaps(v):
                    return v["space"] == carry_vn["space"] and (
                        v["offset"] < carry_vn["offset"] + carry_vn["size"]
                        and carry_vn["offset"] < v["offset"] + v["size"])
                definitions = [(i, e) for i, o, _, e in records
                               if any(overlaps(v) for v in o.get("out", []))
                               and i < sink]
                if not definitions or definitions[-1][0] >= index \
                        or definitions[-1][1] != carry:
                    continue
                # At the first arithmetic stage a/b are still original;
                # the saved CF varnode used by the final stage is available.
                fix = {"a": op["inputs"][0], "b": op["inputs"][1],
                       "carry": final["inputs"][1], "add": add,
                       "tag": f"integer_{index}"}
                self.integer_snapshots[index] = fix
                self.integer_af_fixes[sink] = fix

    def _integer_bytes_match(self, pc, nxt, kind, size, source, dest=None):
        """Conservative encoding check; unsupported prefixes/forms decline."""
        if self.m.code_reader is None:
            return True
        if not 1 <= nxt - pc <= 15:
            return False
        try:
            data = self.m.code_reader(pc, nxt - pc)
        except Exception:                                  # noqa: BLE001
            return False
        if data is None or len(data) != nxt - pc:
            return False
        pos = int(bool(data) and data[0] == 0x66)
        if pos + 2 > len(data):
            return False
        opcode, modrm = data[pos:pos + 2]
        if size != (1 if opcode & 1 == 0 else 2 if pos else 4):
            return False
        base = 0x10 if kind == "adc" else 0x18
        if kind in ("adc", "sbb") and opcode in (base + 4, base + 5):
            immediate = data[pos + 1:]
            return (len(immediate) == size and dest == ("register", size, 0)
                    and source == ("const", size, int.from_bytes(immediate, "little")))
        length = _modrm_len(data, pos + 1)
        if not length:
            return False
        register = lambda r: ("register", size, 4*r if size != 1 or r < 4 else 4*(r-4)+1)
        rm = register(modrm & 7) if modrm >> 6 == 3 else None
        def matches(expr, encoded):
            return expr == encoded if encoded is not None else expr[0] == "LOAD"
        end = pos + 1 + length
        if kind in ("adc", "sbb") and opcode in (0x80, 0x81, 0x83):
            immediate = data[end:]
            return ((modrm >> 3) & 7 == (2 if kind == "adc" else 3)
                    and len(immediate) == (1 if opcode == 0x83 else size)
                    and matches(dest, rm) and source == ("const", size,
                        _u(int.from_bytes(immediate, "little", signed=opcode == 0x83), size)))
        if end != len(data):
            return False
        if kind in ("div", "idiv"):
            return opcode in (0xF6, 0xF7) and (modrm >> 3) & 7 == (
                7 if kind == "idiv" else 6) and matches(source, rm)
        if opcode not in range(base, base + 4):
            return False
        r = register((modrm >> 3) & 7)
        return (matches(dest, r) and matches(source, rm)) if opcode & 2 else (
            matches(dest, rm) and matches(source, r))

    def emit_integer_guard(self, op, fix):
        """Check the mathematical quotient before *any* architectural write.

        Signed magnitudes use unsigned subtraction, including wide MIN/-1;
        do not depend on generic P-code's intentionally wrapping SDIV policy.
        """
        n, signed = fix["size"], fix["signed"]
        wide_mask = mask_lit(2*n) or "UINT64_MAX"
        tag = f"divide_{self.cur_index}"
        a, b = (self.read(v) for v in op["inputs"])
        self.lines.extend([f"    uint64_t {tag}_a = {a}, {tag}_b = {b};",
                           f'    if (!{tag}_b) d2r_trap("divide-by-zero", {lit(op["pc"])});'])
        if signed:
            self.lines.extend([
                f"    uint64_t {tag}_an = {tag}_a >> {n*16-1}u, {tag}_bn = {tag}_b >> {n*16-1}u;",
                f"    uint64_t {tag}_am = {tag}_an ? ((0u - {tag}_a) & {wide_mask}) : {tag}_a;",
                f"    uint64_t {tag}_bm = {tag}_bn ? ((0u - {tag}_b) & {wide_mask}) : {tag}_b;",
                f"    if ({tag}_am / {tag}_bm > (({tag}_an != {tag}_bn) ? {lit(1 << (n*8-1))} : {lit((1 << (n*8-1))-1)}))",
            ])
        else:
            self.lines.append(f"    if ({tag}_a / {tag}_b > {lit((1 << (n*8))-1)})")
        self.lines.append(f'        d2r_trap("divide-quotient-overflow", {lit(op["pc"])});')

    def emit_carry(self, out: dict | None, a: dict | None, b: dict | None) -> None:
        if not self._width_check(out, a, b, use_a_width=True):
            return
        av, bv = self.read(a), self.read(b)
        if a["size"] >= 8:
            expr = f"(uint64_t)((({av}) + ({bv})) < ({av}))"
        else:
            expr = f"(uint64_t)((({av}) + ({bv})) >> {a['size'] * 8}u)"
        self.assign(out, expr)
        self.emit_af(out, av, bv, "+", a["size"])

    def _overflow(self, out, a, b, add: bool) -> None:
        if not self._width_check(out, a, b, use_a_width=True):
            return
        size = a["size"]
        av, bv = self.read(a), self.read(b)
        op = "+" if add else "-"
        m = mask_lit(size)
        res = f"(({av}) {op} ({bv}))" if m is None \
            else f"((({av}) {op} ({bv})) & {m})"
        lhs = f"(~({av} ^ {bv}))" if add else f"({av} ^ {bv})"
        self.assign(out, f"(uint64_t)((({lhs} & ({av} ^ {res})) "
                         f">> {size * 8 - 1}u) & 1u)")
        self.emit_af(out, av, bv, op, size)

    def emit_af(self, out: dict | None, av: str, bv: str, op: str,
                size: int) -> None:
        """Ghidra's x86 Sleigh never writes AF, so pushfd/lahf would expose a
        stale bit. Where AF is architecturally defined — add/sub/cmp/inc/
        dec/neg, whose CF/OF come from INT_CARRY / INT_SCARRY /
        INT_SBORROW — derive it from the same operands: AF = bit 4 of
        a ^ b ^ (a op b)."""
        if out is None or size > 8 or out["space"] != "register" \
                or out["offset"] not in (CF_OFF, OF_OFF) or self.af_dead():
            return
        written = f"c, {lit(out['offset'])}, 1u)"
        if written in av or written in bv:      # operand was just overwritten
            return
        self.lines.append(f"    d2r_reg_put(c, {lit(AF_OFF)}, 1u, (uint64_t)"
                          f"(((({av}) ^ ({bv}) ^ (({av}) {op} ({bv}))) >> 4) "
                          f"& 1u));  /* AF */")

    def emit_scarry(self, out, a, b) -> None:
        self._overflow(out, a, b, add=True)

    def emit_sborrow(self, out, a, b) -> None:
        self._overflow(out, a, b, add=False)

    def emit_subpiece(self, out: dict | None, a: dict | None,
                      pos: dict | None) -> None:
        if out is None or a is None or pos is None:
            self.trap("missing-operand")
            return
        if out["size"] > 16 or a["size"] > 16:
            self.trap(f"value-width-{max(out['size'], a['size'])}")
            return
        av = self.read(a)
        cw = 16 if a["size"] > 8 else 8          # container width in bytes
        if pos["space"] == "const":
            n = _u(pos["offset"], pos["size"])
            self.assign(out, "0u" if n >= a["size"]
                        else f"(({av}) >> {8 * n}u)" if n else f"({av})")
            return
        pv = self.read(pos)
        self.assign(out, f"(({pv}) < {cw}u ? (({av}) >> (({pv}) * 8u)) : 0u)")

    def emit_piece(self, out: dict | None, hi: dict | None,
                   lo: dict | None) -> None:
        if out is None or hi is None or lo is None:
            self.trap("missing-operand")
            return
        if out["size"] > 16:
            self.trap(f"value-width-{out['size']}")
            return
        cast = "(d2r_u128)" if out["size"] > 8 else ""
        self.assign(out, f"(({cast}({self.read(hi)}) << {lo['size'] * 8}u) "
                         f"| ({self.read(lo)}))")

    # ---- LOAD / STORE -------------------------------------------------------------

    def emit_load(self, out: dict | None, space_vn: dict | None,
                  addr_vn: dict | None) -> None:
        space = self.mem_space(space_vn)
        if space != "ram":
            self.trap(f"LOAD-space-{space}")
            return
        if out is None:
            return
        addr = self.addr_expr(addr_vn)
        pc = lit(self.cur["pc"])
        size = out["size"]
        if size <= 8:
            self.assign(out, f"d2r_load(c->mem, {addr}, {size}u, {pc})")
        elif size <= 16:
            self.assign(out, f"d2r_load128(c->mem, {addr}, {size}u, {pc})")
        else:
            loc = self.big_loc(out)
            if loc is None:
                return
            if loc[0] == "u":
                self.lines.append(
                    f"    d2r_loadbuf(c->mem, {addr}, {loc[1]}, {size}u, {pc});")
            else:
                self.lines.append(
                    f"    {{ uint8_t b[{size}]; "
                    f"d2r_loadbuf(c->mem, {addr}, b, {size}u, {pc}); "
                    f"{self.big_store(loc, size, 'b')} }}")

    def emit_store(self, space_vn: dict | None, addr_vn: dict | None,
                   val_vn: dict | None) -> None:
        space = self.mem_space(space_vn)
        if space != "ram":
            self.trap(f"STORE-space-{space}")
            return
        if val_vn is None:
            self.trap("missing-operand")
            return
        addr = self.addr_expr(addr_vn)
        pc = lit(self.cur["pc"])
        size = val_vn["size"]
        if size <= 8:
            self.lines.append(
                f"    d2r_store(c->mem, {addr}, {size}u, "
                f"{self.read(val_vn)}, {pc});")
        elif size <= 16:
            self.lines.append(
                f"    d2r_store128(c->mem, {addr}, {size}u, "
                f"{self.read(val_vn)}, {pc});")
        else:
            loc = self.big_loc(val_vn)
            if loc is None:
                return
            self.lines.append(
                f"    {{ uint8_t b[{size}]; "
                f"{self.big_fetch(loc, size, 'b')} "
                f"d2r_storebuf(c->mem, {addr}, b, {size}u, {pc}); }}")

    # ---- float family --------------------------------------------------------------

    def x87_encoding(self, op: dict | None = None) -> bytes:
        """Only image-backed instruction bytes justify instruction semantics.
        `op` reads a specific instruction's bytes (the FIST scratch audit
        validates sibling pairs in other instructions); default is the
        instruction being emitted."""
        cur = op if op is not None else self.cur
        if self.m.code_reader is None or cur is None:
            return b""
        try:
            n = cur["next"] - cur["pc"]
            if not 1 <= n <= 15:
                return b""
            data = bytes(self.m.code_reader(cur["pc"], n) or b"")
            if len(data) != n:
                return b""
            while data and data[0] in (0x9b, 0x26, 0x2e, 0x36, 0x3e,
                                      0x64, 0x65, 0x66, 0x67):
                data = data[1:]
            return data
        except Exception:
            return b""

    def x87_fist_round(self, op: dict | None = None) -> bool:
        data = self.x87_encoding(op)
        if len(data) < 2 or data[1] >= 0xc0:
            return False
        group = (data[1] >> 3) & 7
        return (data[0] == 0xdb and group in (2, 3) or
                data[0] == 0xdf and group in (2, 3, 7))

    def x87_fisttp_width(self) -> int | None:
        """Image-backed FISTTP memory forms; no inference from TRUNC alone."""
        data = self.x87_encoding()
        if len(data) < 2 or data[1] >= 0xc0 or (data[1] >> 3) & 7 != 1:
            return None
        return {0xdf: 2, 0xdb: 4, 0xdd: 8}.get(data[0])

    def x87_fist_trunc_after(self, idx: int) -> int | None:
        """Op index of the TRUNC folding with the image-backed FIST ROUND
        at `idx`, else None. Shape: ROUND (frndint) -> optional x87
        stack-shuffle COPYs (FISTP's pop: ST1->ST0 ... ST7->ST6, register
        moves that never touch the ROUND temporary) -> TRUNC, all within
        the ROUND's instruction. Any other op between the endpoints, or
        an unvalidated pair, declines the fold (fp80-unrecognized-FIST-
        dataflow stays the answer for shapes this machine cannot prove)."""
        first, last = self.insn[self.ops[idx]["pc"]]
        j = idx
        while True:
            j += 1
            if j > last:
                return None
            o = self.ops[j]
            if o["op"] == "TRUNC":
                return j if self.x87_fist_pair(self.ops[idx], o) else None
            if o["op"] != "COPY":
                return None

    def x87_fist_round_before(self, idx: int) -> int | None:
        """Mirror of x87_fist_trunc_after scanning backward from a TRUNC:
        the ROUND feeding it must sit in the same instruction with only
        stack-shuffle COPYs in between, and x87_fist_pair must accept the
        pair. Returns the ROUND's op index, else None."""
        first, _last = self.insn[self.ops[idx]["pc"]]
        j = idx
        while True:
            j -= 1
            if j < first:
                return None
            o = self.ops[j]
            if o["op"] in ("ROUND", "FLOAT_ROUND"):
                return j if self.x87_fist_pair(o, self.ops[idx]) else None
            if o["op"] != "COPY":
                return None

    def x87_fist_pair(self, rounding: dict, trunc: dict) -> bool:
        """Validate the endpoint pair of an image-backed FIST fold: a
        ROUND temporary (10-byte unique) consumed by exactly one TRUNC of
        the encoded width, same instruction, with no other use/write of
        that temporary between the endpoints. Whether the temporary stays
        private for the whole function is the caller's audit
        (x87_fist_scratch): Ghidra rotates one conversion-scratch unique
        offset through every FISTP body of a function, so a function with
        k FISTP sites shows k sequential valid pairs on the same unique —
        each pair lives wholly inside its own instruction and lifted
        instructions execute atomically, so sequential reuse never aliases
        a live value. Locating the endpoints is the caller's scan
        (x87_fist_trunc_after / x87_fist_round_before); only stack-shuffle
        COPYs can sit between them, and those never touch the temporary."""
        if not self.x87_fist_round(rounding) or rounding["pc"] != trunc["pc"]:
            return False
        if rounding["op"] not in ("ROUND", "FLOAT_ROUND") or trunc["op"] != "TRUNC":
            return False
        outs = rounding.get("out", [])
        if len(outs) != 1 or outs[0]["space"] != "unique":
            return False
        if trunc["inputs"] != outs or len(rounding["inputs"]) != 1:
            return False
        data = self.x87_encoding(rounding)
        width = 4 if data[0] == 0xdb else 8 if (data[1] >> 3) & 7 == 7 else 2
        if (rounding["inputs"][0]["size"] != 10 or outs[0]["size"] != 10 or
            len(trunc.get("out", [])) != 1 or trunc["out"][0]["size"] != width):
            return False
        return True

    def x87_fist_scratch(self, tmp: dict | None) -> bool:
        """Whole-function audit of a fold's ROUND temporary: every use or
        write must be an endpoint of a validated same-instruction
        ROUND->TRUNC pair, ROUND and TRUNC counts must match, and no other
        op may touch the temporary between a pair's endpoints (or at all
        outside pairs). k=1 is the original single-use rule; k>1 accepts
        the rotating conversion scratch real multi-FISTP functions use
        (e.g. four FISTP sites sharing one unique offset). Any orphan — a
        non-endpoint touch, an unpairable ROUND or TRUNC — declines, and
        the fold stays rejected: unprovable shapes keep their trap."""
        if not tmp or tmp.get("space") != "unique":
            return False

        def touches(op: dict) -> bool:
            return any(v.get("space") == "unique" and
                       v["offset"] < tmp["offset"] + tmp["size"] and
                       tmp["offset"] < v["offset"] + v["size"]
                       for v in op.get("inputs", []) + op.get("out", []))

        rounds: list[int] = []
        truncs: set[int] = set()
        for i, op in enumerate(self.ops):
            if not touches(op):
                continue
            if (op["op"] in ("ROUND", "FLOAT_ROUND") and
                    op.get("out") and op["out"][0] == tmp):
                rounds.append(i)
            elif op["op"] == "TRUNC" and tmp in op.get("inputs", []):
                truncs.add(i)
            else:
                return False
        if not rounds or len(rounds) != len(truncs):
            return False
        seen: set[int] = set()
        for i in rounds:
            j = self.x87_fist_trunc_after(i)
            if j is None or j not in truncs or j in seen:
                return False
            if not self.x87_fist_pair(self.ops[i], self.ops[j]):
                return False
            for k in range(i + 1, j):
                if touches(self.ops[k]):
                    return False
            seen.add(j)
        return len(seen) == len(truncs)

    def x87_fist_foldable(self, idx: int) -> bool:
        """The ROUND at `idx` folds: a validated pair plus a clean
        whole-function scratch audit."""
        o = self.ops[idx]
        if not o.get("out"):
            return False
        return self.x87_fist_scratch(o["out"][0])

    def emit_fp80_compare(self, mnem: str, out: dict, a: dict, b: dict) -> None:
        data = self.x87_encoding()
        # Bare P-code comparisons use quiet semantics. Image-backed FCOM
        # raises IE for QNaN, whereas FUCOM raises IE only for SNaN.
        signaling = (len(data) >= 2 and (
            (data[0] in (0xd8, 0xdc) or data[0] in (0xda, 0xde) and data[1] < 0xc0) and (data[1] >> 3) & 7 in (2, 3) or
            data[:2] == b"\xde\xd9" or
            data[0] in (0xdb, 0xdf) and 0xf0 <= data[1] <= 0xf7))
        self.lines.append("    { uint32_t xf = 0;")
        self.lines.append(f"    d2r_fp80_cmp xc = d2r_fp80_compare("
                          f"d2r_fp80_from_bits({self.read(a)}), "
                          f"d2r_fp80_from_bits({self.read(b)}), {int(signaling)}, &xf);")
        self.lines.append("    d2r_x87_exc_or(c, xf); c->reg[D2R_X87_REG_C1] = 0;")
        expr = {"FLOAT_EQUAL": "xc == D2R_FP80_EQ",
                "FLOAT_NOTEQUAL": "xc != D2R_FP80_EQ",
                "FLOAT_LESS": "xc == D2R_FP80_LT",
                "FLOAT_LESSEQUAL": "xc == D2R_FP80_LT || xc == D2R_FP80_EQ",
                "FLOAT_NAN": "xc == D2R_FP80_UNORDERED"}[mnem]
        self.assign(out, f"(uint64_t)({expr})")
        self.lines.append("    }")

    def fval(self, vn: dict) -> tuple[str, str] | None:
        """(C value expression, C type) of a float varnode."""
        size = vn["size"]
        if size == 4:
            return f"d2r_bits2f((uint32_t)({self.read(vn)}))", "float"
        if size == 8:
            return f"d2r_bits2d({self.read(vn)})", "double"
        if size == 10:
            if self.x87 == "fp80":
                self.trap("fp80-unsupported-operation")
                return None
            return f"d2r_f80_to_d({self.read(vn)})", "double"
        self.trap(f"float-width-{size}")
        return None

    def fenc(self, out: dict, expr: str) -> None:
        """Store a C float/double expression into a float varnode."""
        size = out["size"]
        if size == 4:
            self.assign(out, f"d2r_f2bits((float)({expr}))")
        elif size == 8:
            self.assign(out, f"d2r_d2bits((double)({expr}))")
        elif size == 10:
            if self.x87 == "fp80":
                self.trap("fp80-unsupported-result-conversion")
                return
            self.assign(out, f"d2r_d_to_f80((double)({expr}))")
        else:
            self.trap(f"float-width-{size}")

    def emit_float_binary(self, mnem: str, out: dict | None, a: dict | None,
                          b: dict | None) -> None:
        if out is None or a is None or b is None:
            self.trap("missing-operand")
            return
        self.uses_float = True
        if self.x87 == "fp80" and a["size"] == b["size"] == 10:
            if FLOAT_BINARY[mnem] in "+-*/":
                self.emit_farith("+-*/".index(FLOAT_BINARY[mnem]), out, a, b)
            else:
                self.emit_fp80_compare(mnem, out, a, b)
            return
        av, bv = self.fval(a), self.fval(b)
        if av is None or bv is None:
            return
        sym = FLOAT_BINARY[mnem]
        if sym in "+-*/":
            self.emit_farith("+-*/".index(sym), out, a, b)
        else:
            self.assign(out, f"(uint64_t)(({av[0]}) {sym} ({bv[0]}))")

    def emit_farith(self, opn: int, out: dict, a: dict, b: dict) -> None:
        """add/sub/mul/div/sqrt with x86 NaN results (DT-011). Single
        precision stays single (SSE ss); double and x87 (computed in
        double, 53-bit PC) go through the double helper."""
        if self.x87 == "fp80" and a["size"] == b["size"] == out["size"] == 10:
            name = ("add", "sub", "mul", "div", "sqrt")[opn]
            args = self.read(a) + (", " + self.read(b) if opn != 4 else "")
            self.assign(out, f"d2r_x87_{name}_x(c, {args})")
            return
        if a["size"] == 4 and b["size"] == 4 and out["size"] == 4:
            self.assign(out, f"d2r_farith32({opn}, (uint32_t)({self.read(a)}), "
                             f"(uint32_t)({self.read(b)}))")
            return
        def d64(vn):
            if vn["size"] == 8:
                return self.read(vn)
            v = self.fval(vn)
            return f"d2r_d2bits((double)({v[0]}))" if v else "0u"
        expr = f"d2r_farith64({opn}, {d64(a)}, {d64(b)})"
        if out["size"] == 8:
            self.assign(out, expr)
        else:
            self.fenc(out, f"d2r_bits2d({expr})")

    def emit_float_unary(self, mnem: str, out: dict | None,
                         a: dict | None) -> None:
        if out is None or a is None:
            self.trap("missing-operand")
            return
        self.uses_float = True
        if self.x87 == "fp80" and a["size"] == 10:
            raw = self.read(a)
            if mnem == "FLOAT_NAN":
                self.emit_fp80_compare(mnem, out, a, a)
                return
            if out["size"] == 10:
                if mnem in ("ROUND", "FLOAT_ROUND"):
                    if self.x87_fisttp_width() is not None:
                        self.trap("fp80-unrecognized-FISTTP-dataflow")
                        return
                    idx = self.cur_index
                    folded = self.x87_fist_foldable(idx)
                    if self.x87_fist_round() and not folded:
                        self.trap("fp80-unrecognized-FIST-dataflow")
                        return
                    self.assign(out, raw if folded else f"d2r_x87_rndint_x(c, {raw})")
                    return
                if mnem in ("FLOAT_CEIL", "FLOAT_FLOOR"):
                    rc = 2 if mnem == "FLOAT_CEIL" else 1
                    self.lines.append("    { uint32_t xf = 0;")
                    self.lines.append(f"    d2r_fp80 xr = d2r_fp80_round_int(d2r_fp80_from_bits({raw}), (d2r_fp80_ctl){{64, {rc}}}, &xf);")
                    self.lines.append("    d2r_x87_exc_or(c, xf); c->reg[D2R_X87_REG_C1] = (xf & D2R_FP80_C1) != 0;")
                    self.assign(out, "d2r_fp80_to_bits(xr)")
                    self.lines.append("    }")
                    return
                if mnem in ("FLOAT_NEG", "FLOAT_ABS", "FLOAT_SQRT"):
                    name = {"FLOAT_NEG": "neg", "FLOAT_ABS": "abs", "FLOAT_SQRT": "sqrt_x"}[mnem]
                    if name in ("neg", "abs"):
                        self.lines.append("    c->reg[D2R_X87_REG_C1] = 0;")
                    self.assign(out, f"d2r_x87_{name}({('c, ' if name == 'sqrt_x' else '')}{raw})")
                    return
        av = self.fval(a)
        if av is None:
            return
        v, t = av
        if mnem == "FLOAT_NAN":
            self.assign(out, f"(uint64_t)(({v}) != ({v}))")
        elif mnem == "FLOAT_SQRT":
            self.emit_farith(4, out, a, a)
        elif mnem == "FLOAT_NEG":
            self.fenc(out, f"-({v})")
        elif mnem in ("FLOAT_ROUND", "ROUND"):
            # x87 (10-byte) follows FPUControlWord.RC (FRNDINT, FIST);
            # SSE widths follow MXCSR.RC — round-to-nearest-even by default
            fn = "d2r_x87_round" if a["size"] == 10 else "d2r_sse_round"
            self.fenc(out, f"{fn}(c, (double)({v}))")
        else:
            fn = FLOAT_UNARY[mnem][0 if t == "float" else 1]
            self.fenc(out, f"{fn}({v})")

    def emit_int2float(self, out: dict | None, a: dict | None,
                       signed: bool) -> None:
        if out is None or a is None:
            self.trap("missing-operand")
            return
        self.uses_float = True
        if a["size"] > 8:
            self.trap(f"int-width-{a['size']}")
            return
        av = self.read(a)
        core = (f"(int64_t)d2r_sext({av}, {a['size']}u)" if signed
                else f"({av})")
        if self.x87 == "fp80" and out["size"] == 10:
            # FILD is exact for every width (no guest PC rounding) and
            # clears C1. Signed inputs use d2r_x87_from_int; unsigned
            # inputs (UINT2FLOAT) can exceed the int63 range, so the exact
            # 80-bit pattern is computed inline from the zero-extended
            # value (same integer construction as d2r_x87_from_int).
            self.lines.append("    c->reg[D2R_X87_REG_C1] = 0;")
            if signed:
                self.assign(out, f"d2r_x87_from_int({core})")
            else:
                self.lines.append(f"    {{ uint64_t uv = (uint64_t)({core});")
                self.lines.append("      unsigned lz = uv ? (unsigned)"
                                  "__builtin_clzll(uv) : 0u;")
                self.lines.append("      d2r_u128 fv = uv ? "
                                  "d2r_x87_pack((uint32_t)(16383u + 63u - lz)"
                                  ", uv << lz) : (d2r_u128)0u;")
                self.assign(out, "fv")
                self.lines.append("    }")
            return
        t = "float" if out["size"] == 4 else "double"
        self.fenc(out, f"({t}){core}")

    def emit_float2float(self, out: dict | None, a: dict | None) -> None:
        if out is None or a is None:
            self.trap("missing-operand")
            return
        self.uses_float = True
        if a["size"] == out["size"]:                # bit-identical resize
            self.copy(a, out)
            return
        if self.x87 == "fp80":
            if a["size"] in (4, 8) and out["size"] == 10:
                self.assign(out, f"d2r_x87_from_f{a['size'] * 8}_x(c, {self.read(a)})")
                return
            if a["size"] == 10 and out["size"] in (4, 8):
                self.assign(out, f"d2r_x87_to_f{out['size'] * 8}_x(c, {self.read(a)})")
                return
        av = self.fval(a)
        if av is not None:
            self.fenc(out, av[0])

    def emit_trunc(self, out: dict | None, a: dict | None) -> None:
        if out is None or a is None:
            self.trap("missing-operand")
            return
        self.uses_float = True
        if self.x87 == "fp80" and self.x87_fisttp_width() is not None:
            # Only the direct ST0 TRUNC template is supported. Stack rotation
            # and the destination store remain in the supplied P-code.
            if self._st_index(a) != 0 or out["size"] != self.x87_fisttp_width():
                self.trap("fp80-unrecognized-FISTTP-dataflow")
                return
            self.assign(out, f"d2r_x87_trunc_x(c, {self.read(a)}, {out['size']}u)")
            self.lines.append("    c->reg[D2R_X87_REG_C1] = 0;")
            return
        if out["size"] > 8:
            self.trap(f"TRUNC-width-{a['size']}-{out['size']}")
            return
        if self.x87 == "fp80" and a["size"] == 10 and out["size"] in (2, 4, 8):
            rb = self.x87_fist_round_before(self.cur_index)
            direct = (rb is not None and
                      self.x87_fist_scratch(self.ops[rb]["out"][0]))
            name = "fist" if direct else "trunc"
            self.assign(out, f"d2r_x87_{name}_x(c, {self.read(a)}, {out['size']}u)")
            return
        av = self.fval(a)
        if av is None:
            return
        conv = "d2r_trunc_f" if av[1] == "float" else "d2r_trunc_d"
        self.assign(out, f"(uint64_t){conv}({av[0]})")

    # ---- CALLOTHER (named userops) ---------------------------------------------------

    X87_USEROPS = {                 # name -> (arity, C expression template)
        "f2xm1": (1, "(exp2({0}) - 1.0)"),
        "fsin": (1, "sin({0})"),
        "fcos": (1, "cos({0})"),
        "fptan": (1, "tan({0})"),
        "fpatan": (2, "atan2({0}, {1})"),
        "fscale": (2, "d2r_fscale({0}, {1})"),
        "log2": (1, "log2({0})"),
    }

    def emit_callother(self, op: dict, out: dict | None) -> None:
        ins = op["inputs"]
        name = self.callother_name(ins[0] if ins else None)
        args = ins[1:]
        pc = lit(op["pc"])
        if name in ("LOCK", "XACQUIRE"):
            self.lines.append("    d2r_lock_begin();")
        elif name in ("UNLOCK", "XRELEASE"):
            self.lines.append("    d2r_lock_end();")
        elif name.startswith("cpuid") and out is not None and args:
            self.assign(out, f"(uint64_t)d2r_cpuid(c, (uint32_t)"
                             f"({self.read(args[0])}), {pc})")
        elif name == "rdtsc" and out is not None:
            self.assign(out, "d2r_rdtsc()")
        elif name in self.X87_USEROPS and out is not None \
                and len(args) == self.X87_USEROPS[name][0]:
            self.uses_float = True
            if self.x87 == "fp80" and name == "fscale" and out["size"] == 10 and len(args) == 2 and all(a["size"] == 10 for a in args):
                self.assign(out, f"d2r_x87_fscale(c, {self.read(args[0])}, {self.read(args[1])})")
                return
            if self.x87 == "fp80" and name in ("f2xm1", "log2") \
                    and out["size"] == 10 and len(args) == 1 \
                    and args[0]["size"] == 10:
                # Ghidra's pure userops: FYL2X's ST1 multiply and pop are
                # surrounding p-code. Oracle-scoped fp80 implementations
                # (fp80 -> binary64 -> libm -> fp80; see fp80.c and
                # docs/reversing/FP80.md).
                fn = "d2r_x87_f2xm1_x" if name == "f2xm1" \
                    else "d2r_x87_log2_x"
                self.assign(out, f"{fn}(c, {self.read(args[0])})")
                return
            vals = [self.fval(a) for a in args]
            if all(v is not None for v in vals):
                tmpl = self.X87_USEROPS[name][1]
                self.fenc(out, tmpl.format(*(f"(double)({v[0]})"
                                              for v in vals)))
        elif name == "swi":
            # INT n: `swi` yields the handler address, the CALLIND through
            # it raises the exception (see emit_op CALLIND / swi_vector).
            n = args[0]["offset"] & 0xFF if args \
                and args[0]["space"] == "const" else None
            if n is None or (out is not None and out["space"] != "unique"):
                self.trap("INT?-swi")
                if out is not None:
                    self.assign(out, "0u")
            elif n in SWI_SYSTEM_SERVICE_VECTORS:
                self.trap(f"INT{n}-system-service")
                if out is not None:
                    self.assign(out, "0u")
            elif out is None:
                # no handler address to call through: the userop is the
                # whole interrupt (hand-written / reduced p-code)
                self.lines.append(
                    f"    d2r_interrupt(c, {lit(n, 1)}, {pc}, "
                    f"{lit(op['next'])});")
            else:
                self.swi_defs[(self.cur["pc"], out["offset"])] = \
                    (n, self.cur_index)
                self.assign(out, lit(SWI_VECTOR_BASE | n, 4))
        elif name in ("in", "out"):
            # Port I/O at IOPL 0 faults (#GP) before any state changes:
            # Windows raises EXCEPTION_PRIV_INSTRUCTION; the destination of
            # a faulting IN keeps its value.
            self.lines.append(f"    d2r_privileged(c, {pc}, "
                              f"{lit(op['next'])});")
        elif name == "segment" and out is not None and len(args) == 2 \
                and self.segment_base(args[0]) is not None:
            # 16-bit effective address in a 32-bit flat process: segment
            # base (zero, or the TEB for FS) plus the zero-extended offset
            base = self.segment_base(args[0])
            self.assign(out, f"(uint64_t)(uint32_t)({base}"
                             f"(uint32_t)({self.read(args[1])}))")
        else:
            self.hook(f'd2r_callother("{name}", {pc});')
            if out is not None:
                self.assign(out, "0u")

    def segment_base(self, seg_vn: dict | None) -> str | None:
        """C prefix adding the base of the segment whose selector register
        is `seg_vn` ("" for the flat segments), or None when the base is not
        a fixed property of a 32-bit Windows process."""
        if seg_vn is None or seg_vn["space"] != "register" \
                or seg_vn["size"] != 2:
            return None
        if seg_vn["offset"] in FLAT_SEGMENT_REGS:
            return ""
        if seg_vn["offset"] == FS_SEGMENT_REG:
            return f"(uint32_t)d2r_reg_get(c, {lit(FS_BASE_OFF)}, 4u) + "
        return None

    def swi_vector(self, target_vn: dict | None) -> int | None:
        """Interrupt vector when `target_vn` (a CALLIND target) is the
        still-live result of a swi(n) in the same instruction, else None."""
        if target_vn is None or target_vn["space"] != "unique":
            return None
        hit = self.swi_defs.get((self.cur["pc"], target_vn["offset"]))
        if hit is None:
            return None
        vector, def_index = hit
        for k in range(def_index + 1, self.cur_index):
            for o in self.ops[k]["out"] or ():
                if o["space"] == "unique" and o["offset"] < \
                        target_vn["offset"] + target_vn["size"] and \
                        target_vn["offset"] < o["offset"] + o["size"]:
                    return None            # redefined: a real indirect call
        return vector

    def callother_name(self, id_vn: dict | None) -> str:
        if id_vn and id_vn["space"] == "const":
            return self.m.userops.get(id_vn["offset"],
                                      f"userop_{id_vn['offset']}")
        self.trap("CALLOTHER-name")
        return "userop_?"

    # ---- control flow -----------------------------------------------------------------

    def first_index(self, pc: int) -> int:
        """Op-list index of the first op at instruction address `pc`."""
        if pc not in self.insn:
            raise LiftError(f"no op at pc {pc:#x}")
        return self.insn[pc][0]

    def transfer_stmt(self, value: int) -> str:
        """Statement transferring control to ram address `value`: a goto for
        in-body instructions, else a tail call / table dispatch + return."""
        if value in self.insn:
            return f"goto {self.label_at(self.first_index(value))};"
        pc = lit(self.cur["pc"])
        if self.m.is_lifted(value, self.selected):
            return (f"{{ if (!d2r_guest_admit(c, {self.m.cname_of(value)})) return; "
                    f"{self.m.cname_of(value)}(c); return; }}")
        return f"{{ d2r_dispatch(c, {self._reloc_target_expr(value)}, {pc}); return; }}"

    def fallthrough_stmt(self, pc: int) -> str | None:
        """What follows the last op of instruction `pc` when it does not
        branch away: None if the next listed op is the architectural
        successor, else an explicit goto / out-of-body transfer."""
        _, last = self.insn[pc]
        nxt = self.ops[last]["next"]
        following = self.ops[last + 1]["pc"] if last + 1 < len(self.ops) \
            else None
        if following == nxt:
            return None
        if nxt in self.insn:
            return f"goto {self.label_at(self.first_index(nxt))};"
        if following is not None and following > nxt \
                and self.m.gap_is_nops(nxt, following):
            return None                      # only NOP padding in between
        self.fallouts.append(nxt)
        return self.transfer_stmt(nxt)

    def rel_target(self, value: int, size: int) -> str | None:
        """p-code-relative destination: op index = current + offset, within
        the current instruction; one past its last op means fall through."""
        dest = self.cur_index + _sext(_u(value, size), size)
        first, last = self.insn[self.cur["pc"]]
        if first <= dest <= last:
            return f"goto {self.label_at(dest)};"
        if dest == last + 1:
            stmt = self.fallthrough_stmt(self.cur["pc"])
            if stmt is None:
                return f"goto {self.label_at(last + 1)};"
            return stmt
        return None

    def emit_branch(self, target_vn: dict | None, cond: str | None) -> None:
        t = target_vn
        if t is None or t["space"] not in ("ram", "const"):
            # computed BRANCH behaves like BRANCHIND
            stmt = (f"{{ d2r_dispatch(c, (uint32_t)({self.read(t)}), "
                    f"{lit(self.cur['pc'])}); return; }}")
        elif t["space"] == "ram":
            stmt = self.transfer_stmt(t["offset"])
        else:
            stmt = self.rel_target(t["offset"], t["size"])
            if stmt is None:
                self.trap("relative-branch-out-of-range")
                return
        if cond is None:
            self.lines.append(f"    {stmt}")
        else:
            self.lines.append(f"    if (({cond}) != 0) {stmt}")

    def emit_branchind(self) -> None:
        pc = self.cur["pc"]
        targets = self.jt_targets.get(pc)
        if targets:
            self.emit_jumptable_switch(pc, targets)
            return
        t = self.cur["inputs"][0] if self.cur["inputs"] else None
        self.lines.append(
            f"    d2r_dispatch(c, (uint32_t)({self.read(t)}), {lit(pc)});")
        self.lines.append("    return;")

    def emit_jumptable_switch(self, pc: int, targets: list[int]) -> None:
        """BRANCHIND with recovered targets: switch over known destinations;
        anything else still goes through the dispatcher (never a silent
        miss: the table may be incomplete)."""
        if self.m.reloc_base is not None:
            base = self.m.reloc_base
            end = base + self.m.reloc_mapped_size
            self.lines.append(
                f"    {{ uint32_t _d2r_jt = (uint32_t)("
                f"{self.read(self.cur['inputs'][0])}); "
                f"switch ((uint32_t)(_d2r_jt - d2r_mod_base(c))) {{")
            for t in sorted(set(targets)):
                if not (base <= t < end):
                    raise LiftError(
                        f"relocatable jump-table target {t:#010x} outside module range")
                self.lines.append(
                    f"    case {lit(t - base, 4)}: {self.transfer_stmt(t)}")
            self.lines.append(
                f"    default: d2r_dispatch(c, _d2r_jt, {lit(pc)}); return;")
            self.lines.append("    } }")
            return
        self.lines.append(f"    switch ((uint32_t)("
                          f"{self.read(self.cur['inputs'][0])})) {{")
        for t in sorted(set(targets)):
            self.lines.append(f"    case {lit(t, 4)}: {self.transfer_stmt(t)}")
        self.lines.append(f"    default: d2r_dispatch(c, (uint32_t)("
                          f"{self.read(self.cur['inputs'][0])}), {lit(pc)}); "
                          f"return;")
        self.lines.append("    }")

    def emit_stop_guard(self) -> None:
        self.lines.append("    if (d2r_guest_stopped(c)) return;")

    def emit_call(self, target_vn: dict | None) -> None:
        pc = lit(self.cur["pc"])
        if target_vn is None:
            self.trap("missing-operand")
            return
        if target_vn["space"] == "ram":
            value = target_vn["offset"]
            if self.m.is_lifted(value, self.selected):
                self.lines.append(f"    if (!d2r_guest_admit(c, {self.m.cname_of(value)})) return;")
                self.lines.append(f"    {self.m.cname_of(value)}(c);")
            else:
                self.lines.append(
                    f"    d2r_call_extern(c, {self._reloc_target_expr(value)}, {pc});")
        elif target_vn["space"] == "const":
            self.trap("CALL-pcode-relative")
        else:
            self.lines.append(
                f"    d2r_dispatch(c, (uint32_t)({self.read(target_vn)}), {pc});")

        self.emit_stop_guard()

    # ---- flag liveness (LIFTER.md §11) --------------------------------------------

    def _fall_succ(self, last: int) -> int | None:
        """Op index control reaches when instruction-final op `last` falls
        through; None when it leaves the body (mirrors fallthrough_stmt)."""
        nxt = self.ops[last]["next"]
        following = self.ops[last + 1]["pc"] if last + 1 < len(self.ops) \
            else None
        if following == nxt:
            return last + 1
        if nxt in self.insn:
            return self.insn[nxt][0]
        if following is not None and following > nxt \
                and self.m.gap_is_nops(nxt, following):
            return last + 1
        return None

    def _flow(self, i: int) -> tuple[list[int], list[tuple[str, int | None]]]:
        """(successor op indices, exits) of op i, exactly as emitted. An exit
        is ('ret', None), ('tail', target) or ('any', None)."""
        op = self.ops[i]
        name = OP_ALIASES.get(op["op"], op["op"])
        first, last = self.insn[op["pc"]]
        succ: list[int] = []
        exits: list[tuple[str, int | None]] = []

        def fall_from(k: int) -> None:      # k: last op of an instruction
            s = self._fall_succ(k)
            if s is not None:
                succ.append(s)
            else:
                exits.append(("tail", self.ops[k]["next"]))

        def cont() -> None:
            if i < last:
                succ.append(i + 1)
            else:
                fall_from(i)

        if name in ("BRANCH", "CBRANCH"):
            t = op["inputs"][0] if op["inputs"] else None
            if t is None or t["space"] not in ("ram", "const"):
                exits.append(("any", None))
            elif t["space"] == "ram":
                if t["offset"] in self.insn:
                    succ.append(self.insn[t["offset"]][0])
                else:
                    exits.append(("tail", t["offset"]))
            else:
                dest = i + _sext(_u(t["offset"], t["size"]), t["size"])
                if first <= dest <= last:
                    succ.append(dest)
                elif dest == last + 1:
                    fall_from(last)
                else:                      # loud trap, then the next op
                    exits.append(("any", None))
                    if name == "BRANCH":
                        cont()
            if name == "CBRANCH":
                cont()
        elif name == "BRANCHIND":
            for t in sorted(set(self.jt_targets.get(op["pc"]) or ())):
                if t in self.insn:
                    succ.append(self.insn[t][0])
                else:
                    exits.append(("tail", t))
            exits.append(("any", None))            # default: dispatcher
        elif name in ("RETURN", "PCODEFAIL"):
            exits.append(("ret", None))
        else:
            cont()
        return succ, exits

    def _af_written(self, op: dict) -> bool:
        """True when emit_op synthesizes an AF write for `op` (emit_af and
        the and/or/xor OF-clear rule)."""
        name = OP_ALIASES.get(op["op"], op["op"])
        out = op["out"][0] if op["out"] else None
        if out is None or out["space"] != "register":
            return False
        ins = op["inputs"]
        if name == "COPY":
            return (out["offset"] == OF_OFF and bool(ins)
                    and ins[0]["space"] == "const" and ins[0]["offset"] == 0)
        if name not in ("INT_CARRY", "INT_SCARRY", "INT_SBORROW") \
                or out["offset"] not in (CF_OFF, OF_OFF) or len(ins) < 2:
            return False
        a, b = ins[0], ins[1]
        if a is None or b is None or a["size"] != b["size"] or a["size"] > 8:
            return False
        return not any(v["space"] == "register" and v["offset"] == out["offset"]
                       and v["size"] == 1 for v in (a, b))

    def _flag_facts(self, summary: bool):
        """Per-op (uses, defs) flag masks. Emission mode adds the reads and
        writes the lifter itself synthesizes (DT-013 snapshot, carry-in AF);
        summary mode over-approximates the DT-013 OF read instead of running
        the full pattern match."""
        n = len(self.ops)
        uses, defs = [0] * n, [0] * n
        shr_insns: set[int] = set()
        if summary:
            for i, op in enumerate(self.ops):
                o = op["out"][0] if op["out"] else None
                if op["op"] == "INT_OR" and o and o["space"] == "register" \
                        and o["offset"] == OF_OFF:
                    shr_insns.add(op["pc"])
        for i, op in enumerate(self.ops):
            name = OP_ALIASES.get(op["op"], op["op"])
            u = 0
            for v in op["inputs"]:
                u |= flag_mask(v)
            if name == "CALL":
                t = op["inputs"][0] if op["inputs"] else None
                u |= self.m.flag_reads(t["offset"] if t and t["space"] == "ram"
                                       else None)
            elif name == "CALLIND":
                u |= ALL_FLAGS
            d = 0
            for v in op["out"] or ():
                d |= flag_mask(v)
            if self._af_written(op):
                d |= AF_BIT
            if summary and op["pc"] in shr_insns \
                    and i == self.insn[op["pc"]][0]:
                u |= OF_BIT
            # an alt entry can be entered from the dispatcher with the
            # dispatch-time flag state: its live-in is ALL_FLAGS, so
            # every flag def upstream stays live (an elided def would
            # leave a stale image exactly where the resumed path reads
            # — observed on d2cmp 0x6fe20070 seed 1, refresh-28 era).
            # Emission mode ONLY: the call-site summary keeps its
            # path-read semantics (a direct CALL of the alt entry reads
            # only what that path reads).
            if not summary and op["pc"] in self.alt_starts:
                u |= ALL_FLAGS
            uses[i], defs[i] = u, d
        if not summary:
            for idx in self.shr_of_snapshots:
                uses[idx] |= OF_BIT
                if self.shr_of_snapshots[idx].get("full_record"):
                    uses[idx] |= (1 << (0x207 - FLAG_LO)) \
                        | (1 << (0x206 - FLAG_LO)) | (1 << (0x202 - FLAG_LO))
            for idx, fix in self.integer_snapshots.items():
                for k in ("a", "b", "carry"):
                    uses[idx] |= flag_mask(fix[k])
            for idx in self.integer_af_fixes:
                defs[idx] |= AF_BIT
        return uses, defs

    def _solve_flags(self, summary: bool) -> tuple[list[int], list[int]]:
        """Backward may-liveness of the flag bytes: (live_in, live_out) per
        op. Emitted code keeps every flag live at all of its own exits
        (callers, tail callees, dispatch targets and difftest observe them);
        summary mode instead reads nothing at RETURN and the callee's summary
        at a tail transfer."""
        n = len(self.ops)
        uses, defs = self._flag_facts(summary)
        succs: list[list[int]] = []
        exit_masks: list[int] = []
        for i in range(n):
            succ, exits = self._flow(i)
            succs.append(succ)
            m = 0
            for kind, target in exits:
                if not summary or kind == "any":
                    m = ALL_FLAGS
                    break
                if kind == "tail":
                    m |= self.m.flag_reads(target)
            exit_masks.append(m)
        live_in = [0] * n
        live_out = [0] * n
        changed = True
        while changed:
            changed = False
            for i in range(n - 1, -1, -1):
                out = exit_masks[i]
                for s in succs[i]:
                    out |= live_in[s]
                live_out[i] = out
                v = (out & ~defs[i]) | uses[i]
                if v != live_in[i]:
                    live_in[i] = v
                    changed = True
        return live_in, live_out

    def flag_live_in(self, summary: bool = True) -> list[int]:
        return self._solve_flags(summary)[0] if self.ops else []

    def flag_dead(self, dst: dict | None, value: str = "") -> bool:
        """True when writing `value` to flag register `dst` at the current op
        is dead: no path reads that flag before it is redefined. Values with
        side effects (memory access, division trap) are always emitted."""
        if self.flag_live_out is None or dst is None \
                or dst["space"] != "register":
            return False
        m = flag_mask(dst)
        if not m or dst["size"] != 1:
            return False
        if any(h in value for h in EFFECT_HELPERS):
            return False
        return not (self.flag_live_out[self.cur_index] & m)

    def af_dead(self) -> bool:
        return self.flag_live_out is not None \
            and not (self.flag_live_out[self.cur_index] & AF_BIT)

    # ---- analysis + driver -------------------------------------------------------------

    def analyze(self) -> None:
        """Dense unique map and opcode histogram.

        Unique varnodes may overlap (Sleigh turns truncations into narrower
        varnodes at offset+k), so the remap packs *clusters* of overlapping
        [offset, offset+size) intervals, keeping every intra-cluster offset:
        aliasing behaves exactly as in Ghidra's sparse unique space."""
        spans: dict[int, int] = {}                # offset -> widest end
        for op in self.ops:
            self.op_hist[op["op"]] += 1
            for vn in op["inputs"] + (op.get("out") or []):
                if vn and vn.get("space") == "unique":
                    o = vn["offset"]
                    spans[o] = max(spans.get(o, o), o + vn["size"])
        dense = 0
        cl_start = cl_end = None
        cl_base = 0
        for off in sorted(spans):
            if cl_end is None or off >= cl_end:   # new cluster
                if cl_end is not None:
                    dense = cl_base + (cl_end - cl_start)
                cl_start, cl_end, cl_base = off, spans[off], dense
            else:
                cl_end = max(cl_end, spans[off])
            self.umap[off] = cl_base + (off - cl_start)
        if cl_end is not None:
            dense = cl_base + (cl_end - cl_start)
        self.u_size = dense

    def emit(self) -> str:
        self.analyze()
        self.find_shr_of_fixes()
        self.find_integer_fixes()
        if self.m.elide_dead_flags and self.ops:
            self.flag_live_out = self._solve_flags(summary=False)[1]
        header: list[str] = [
            f"/* ---- {self.f.get('name', '?')} @ {self.f['entry']:#010x} "
            f"(size {self.f.get('size', 0)} bytes, "
            f"{len(self.ops)} p-code ops) ---- */",
        ]
        entry = self.f["entry"]
        predicate = self.m.crt_overrides.get(entry)
        lifted_name = f"l_{entry:08x}" if predicate else self.cname
        alts = [a for a in self.m.alt_entries_of(entry) if a in self.insn]
        if alts:
            body_name = f"b_{entry:08x}"
            header.append(f"static void {body_name}(d2r_cpu *c, uint32_t at) {{")
        else:
            header.append(f"void {lifted_name}(d2r_cpu *c) {{")
        header.append("    (void)c;")
        decls: list[str] = []
        segments: list[list[str]] = []
        prologue: list[str] = ["    if (d2r_guest_stopped(c)) return;"]
        self.lines = prologue
        if alts:
            # shared-state transfer (LIFTER.md §2): other bodies enter this
            # one at instruction boundaries; all state lives in `c`
            prologue.append("    switch (at) {")
            for a in alts:
                prologue.append(f"    case {lit(a, 4)}: goto "
                                f"{self.label_at(self.first_index(a))};")
            prologue.append("    default: break;")
            prologue.append("    }")
        if self.ops and self.ops[0]["pc"] != entry:
            # body chunk below the entry: execution starts at the entry
            self.cur = self.ops[0]
            if entry in self.insn:
                prologue.append(f"    goto {self.label_at(self.first_index(entry))};")
            else:
                self.trap("entry-not-in-body")
                prologue.append("    return;")
        for idx, op in enumerate(self.ops):
            self.cur_index = idx
            seg: list[str] = []
            self.lines = seg
            seg.append(f"    /* {op['pc']:08x}.{op['seq']:03d} {op['op']} */")
            self.cur = op
            if self.x87 == "fp80" and idx == self.insn[op["pc"]][0]:
                encoding = self.x87_encoding()
                if encoding in (b"\xdb\xe2", b"\xdb\xe3"):
                    seg.append("    c->reg[D2R_REG_X87_EXC] = 0; d2r_reg_put(c, D2R_REG_FPUSW, 2, d2r_reg_get(c, D2R_REG_FPUSW, 2) & ~0x80ffu);")
            integer = self.integer_snapshots.get(idx)
            if integer is not None:
                tag = integer["tag"]
                for name in ("a", "b", "carry"):
                    seg.append(f"    uint64_t {tag}_{name} = {self.read(integer[name])};")
            guard = self.integer_div_guards.get(idx)
            if guard is not None:
                self.emit_integer_guard(op, guard)
            snapshot = self.shr_of_snapshots.get(idx)
            if snapshot is not None:
                self.cur = op
                tag = snapshot["tag"]
                seg.append(f"    uint64_t {tag}_count = {self.read(snapshot['count'])}; "
                           "/* DT-013: capture before destination aliases CL */")
                seg.append(f"    uint64_t {tag}_operand = {self.read(snapshot['operand'])};")
                seg.append(f"    uint64_t {tag}_of = d2r_reg_get(c, {lit(OF_OFF)}, 1u);")
                if snapshot.get("full_record"):
                    for name, off in (("sf", 0x207), ("zf", 0x206),
                                      ("pf", 0x202)):
                        seg.append(f"    uint64_t {tag}_{name} = "
                                   f"d2r_reg_get(c, {lit(off)}, 1u);")
            self.emit_op(op)
            integer = self.integer_af_fixes.get(idx)
            if integer is not None and not self.af_dead():
                tag = integer["tag"]
                sym = "+" if integer["add"] else "-"
                seg.append(f"    d2r_reg_put(c, {lit(AF_OFF)}, 1u, "
                           f"(({tag}_a ^ {tag}_b ^ ({tag}_a {sym} {tag}_b "
                           f"{sym} {tag}_carry)) >> 4u) & 1u); /* carry-in AF */")
            first, last = self.insn[op["pc"]]
            if idx == last and OP_ALIASES.get(op["op"], op["op"]) \
                    not in self.TERMINAL:
                self.cur = op
                stmt = self.fallthrough_stmt(op["pc"])
                if stmt is not None:
                    seg.append(f"    {stmt}  /* fall-through */")
            segments.append(seg)
        if not self.ops:
            prologue.append("    return;")
        self.lines = []
        body: list[str] = list(prologue)
        for idx, seg in enumerate(segments):
            if idx in self.labels:
                op = self.ops[idx]
                body.append(f"L{op['pc']:08x}_{op['seq']:03d}:;")
            body.extend(seg)
        # declare the unique file only when the body actually touches it
        if self.u_size and any("&u[" in ln for ln in body):
            decls.append(
                f"    uint8_t u[{self.u_size}] = {{0}}; "
                f"/* unique file: {len(self.umap)} temps, dense */")
        # (void)-cast snapshot captures whose consumer was elided (dead-flag
        # analysis can drop the guard that reads them) — keeps -Wall clean
        used = "\n".join(body)
        for snapshot in self.shr_of_snapshots.values():
            tag = snapshot["tag"]
            names = ["count", "operand", "of"] + (
                ["sf", "zf", "pf"] if snapshot.get("full_record") else [])
            extra = "".join(f"    (void){tag}_{n};"
                            for n in names
                            if used.count(f"{tag}_{n}") <= 1)
            if extra:
                body.append(extra)
        for snapshot in self.integer_snapshots.values():
            tag = snapshot["tag"]
            if used.count(f"{tag}_") <= 3:
                body.append(f"    (void){tag}_a; (void){tag}_b; "
                            f"(void){tag}_carry;")
        tail: list[str] = ["}"]
        if alts:
            for a in [entry] + alts:
                name = lifted_name if a == entry else self.m.cname_of(a)
                tail.append(f"void {name}(d2r_cpu *c) "
                            f"{{ {body_name}(c, {lit(a, 4)}); }}")
        if predicate:
            tail.append(f"void {self.cname}(d2r_cpu *c) "
                        f"{{ if (d2r_guest_stopped(c)) return; "
                        f'if (c->session) {{ d2r_trap("cooperative CRT replacement unaudited", {lit(entry)}); return; }} '
                        f"int handled = {predicate}(c); "
                        f"if (d2r_guest_stopped(c)) return; "
                        f"if (!handled) {lifted_name}(c); }}")
        return "\n".join(header + decls + body + tail) + "\n"


# --------------------------------------------------------------------------
# Translation-unit emission
# --------------------------------------------------------------------------

# fp80-standalone support preamble: types copied from d2r/fp80.h (guard
# substrings below must match the live header or emission fails loudly),
# x87 register-offset macros and static inline helpers extracted verbatim
# from the live header, and every needed function definition extracted
# verbatim from runtime/src/fp80.c as `static` — so an emitted TU carries
# the runtime's own tested semantics and links without fp80.o.
FP80_TYPES_SANITY = ("uint16_t se;  /* sign << 15 | biased exponent (15 bits)      */",
                     "D2R_FP80_RC_NEAREST = 0", "D2R_FP80_PC_64 = 64",
                     "D2R_FP80_IE = 0x0001", "D2R_FP80_PE = 0x0020",
                     "D2R_FP80_C1 = 0x0200", "D2R_FP80_UNORDERED",
                     "D2R_FP80_UNSUPPORTED")

FP80_TYPES_TEMPLATE = """\
/* ---- standalone fp80 support (types from d2r/fp80.h) ------------------- */
typedef struct {
    uint64_t sig; /* significand, J bit at 63                    */
    uint16_t se;  /* sign << 15 | biased exponent (15 bits)      */
} d2r_fp80;

#define D2R_FP80_BIAS    16383
#define D2R_FP80_EXP_MAX 0x7FFF

enum { D2R_FP80_RC_NEAREST = 0, D2R_FP80_RC_DOWN = 1,
       D2R_FP80_RC_UP = 2, D2R_FP80_RC_ZERO = 3 };

enum { D2R_FP80_PC_24 = 24, D2R_FP80_PC_53 = 53, D2R_FP80_PC_64 = 64 };

typedef struct {
    uint8_t prec; /* 24, 53 or 64 */
    uint8_t rc;   /* D2R_FP80_RC_* */
} d2r_fp80_ctl;

enum {
    D2R_FP80_IE = 0x0001, D2R_FP80_DE = 0x0002, D2R_FP80_ZE = 0x0004,
    D2R_FP80_OE = 0x0008, D2R_FP80_UE = 0x0010, D2R_FP80_PE = 0x0020,
    D2R_FP80_C1 = 0x0200
};

typedef enum {
    D2R_FP80_ZERO, D2R_FP80_SUBNORMAL, D2R_FP80_NORMAL, D2R_FP80_INF,
    D2R_FP80_QNAN, D2R_FP80_SNAN,
    D2R_FP80_UNSUPPORTED
} d2r_fp80_class;

typedef enum { D2R_FP80_LT, D2R_FP80_EQ, D2R_FP80_GT,
               D2R_FP80_UNORDERED } d2r_fp80_cmp;
"""

# static inline helpers of d2r/fp80.h emitted fp80 code may reference;
# extracted from the live header (never re-typed here).
FP80_HDR_INLINES = ("d2r_x87_pack", "d2r_x87_from_int", "d2r_x87_neg",
                    "d2r_x87_abs", "d2r_x87_exc_or")


def _strip_c_comments(text: str) -> str:
    """Blank out /*...*/ and //... comments, preserving line structure."""
    out: list[str] = []
    i, n = 0, len(text)
    while i < n:
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j) + " ")
            i = j
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        else:
            out.append(text[i])
            i += 1
    return "".join(out)


def _extract_c_definitions(text: str) -> dict[str, tuple[str, int, int]]:
    """Top-level function definitions of a uniformly formatted C file:
    the signature starts at column 0 (no leading space, not a preprocessor
    or `}` line). A candidate is a definition only when a `{` opens before
    a `;` terminates the statement — wrapped prototypes (first line ending
    in a comma) are skipped at that point. Returns name -> (source text,
    first line, last line)."""
    lines = text.split("\n")
    line_nc = _strip_c_comments(text).split("\n")
    defs: dict[str, tuple[str, int, int]] = {}
    i, n = 0, len(lines)
    while i < n:
        nc = line_nc[i]
        if (nc and not nc[0].isspace() and nc[0] not in "#};" and
                "(" in nc and not nc.rstrip().endswith(";")):
            m = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*\(", nc)
            if m:
                # walk the signature: a `{` before any `;` makes it a def
                j, is_def = i, False
                while j < n:
                    head = line_nc[j]
                    b, s = head.find("{"), head.find(";")
                    if b >= 0 and (s < 0 or b < s):
                        is_def = True
                        break
                    if s >= 0:
                        break
                    j += 1
                if is_def:
                    depth = 0
                    while j < n:
                        depth += (line_nc[j].count("{") -
                                  line_nc[j].count("}"))
                        if depth <= 0:
                            break
                        j += 1
                    if j < n and depth == 0:
                        defs[m.group(1)] = ("\n".join(lines[i:j + 1]), i, j)
                        i = j + 1
                        continue
        i += 1
    return defs


_FP80_HDR_PATH = (Path(__file__).resolve().parents[2] /
                  "runtime/include/d2r/fp80.h")
_FP80_SRC_PATH = (Path(__file__).resolve().parents[2] / "runtime/src/fp80.c")


def fp80_standalone_preamble(bodies: list[str]) -> str:
    """Generated support preamble for x87="fp80-standalone" TUs: everything
    the emitted fp80 code references, sourced from the live runtime files.
    Function definitions are extracted verbatim from runtime/src/fp80.c and
    emitted as `static`, so the TU is link-self-contained (no fp80.o) while
    remaining bit-identical to the tested runtime semantics. The needed set
    is the call closure over the final generated text (comments stripped),
    so no extracted helper is ever unused (-Werror safe)."""
    try:
        hdr = _FP80_HDR_PATH.read_text()
        src = _FP80_SRC_PATH.read_text()
    except OSError as exc:
        raise LiftError(f"fp80-standalone needs the runtime fp80 sources "
                        f"({exc})") from exc
    for needle in FP80_TYPES_SANITY:
        if needle not in hdr:
            raise LiftError("runtime/include/d2r/fp80.h drifted from the "
                            "fp80-standalone type template; refresh "
                            "FP80_TYPES_TEMPLATE in pcodelift.py")
    hdr_defs = _extract_c_definitions(hdr)
    src_defs = _extract_c_definitions(src)
    defined = set(hdr_defs) | set(src_defs)
    word = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\b")
    refs = {m for m in word.findall(
        _strip_c_comments("\n".join(bodies))) if m in defined}
    need: set[str] = set(refs)
    todo = sorted(refs)
    while todo:
        cur = todo.pop()
        body = hdr_defs[cur][0] if cur in hdr_defs else src_defs[cur][0]
        for ref in word.findall(_strip_c_comments(body)):
            if ref in defined and ref not in need:
                need.add(ref)
                todo.append(ref)
    parts: list[str] = [FP80_TYPES_TEMPLATE]
    parts += re.findall(r"^#define D2R_X87_REG_\w+\s+0x[0-9A-Fa-f]+u?\s*$",
                        hdr, re.M)
    # prologue of fp80.c (internal typedefs/defines) up to the first
    # definition, minus the d2r/fp80.h include (our static definitions
    # replace the header's extern declarations)
    first = min((span[1] for span in src_defs.values()), default=0)
    for line in src.split("\n")[:first]:
        if line.startswith("#include") and "fp80.h" in line:
            continue
        parts.append(line)
    parts.append("")
    for name in sorted(n for n in need if n in src_defs):
        sig = src_defs[name][0].split("{", 1)[0].strip()
        parts.append(f"static {sig};" if not sig.startswith("static")
                     else f"{sig};")
    for name in sorted(n for n in need if n in hdr_defs):
        sig = hdr_defs[name][0].split("{", 1)[0].strip()
        parts.append(f"static {sig};" if not sig.startswith("static")
                     else f"{sig};")
    for name in sorted(n for n in need if n in hdr_defs):
        parts.append(hdr_defs[name][0])
    for name in sorted(n for n in need if n in src_defs):
        body = src_defs[name][0]
        parts.append(body if body.startswith("static") else "static " + body)
        parts.append("")
    return "\n".join(parts) + "\n"


def emit_tu(module: Module, selected: set[int],
            liftd: dict[int, FuncLifter],
            proto_entries: set[int] | None = None) -> str:
    """One TU: prototypes, lifted function bodies. `proto_entries` widens the
    prototype set (chunked mode: every TU declares all lifted functions so
    cross-chunk CALLs compile)."""
    entries = sorted(liftd)
    protos = module.entry_names(selected if proto_entries is None
                                else proto_entries)
    if module.cooperative_exit:
        if module.crt_overrides:
            raise LiftError("cooperative CRT replacements remain unaudited")
        # Conservative first gate: reject every userop (including LOCK), not
        # just a syntactically balanced bracket. Branches/callees can cross it.
        if any(op["op"] == "CALLOTHER" for lf in liftd.values() for op in lf.ops):
            raise LiftError("cooperative CALLOTHER/LOCK paths require an audit")
    bodies = [liftd[e].emit() for e in entries]   # run first: sets uses_float
    if module.cooperative_exit and any(lf.trapped or lf.hooked for lf in liftd.values()):
        raise LiftError("cooperative diagnostic-hook paths require an audit")
    parts: list[str] = []
    parts.append("/* Generated by d2-recomp tools/recomp/pcodelift.py — do not edit.")
    parts.append(f"   Source: {module.binary} ({module.language_id}, image base "
                 f"{module.image_base:#010x}).")
    parts.append("   Model: d2r_cpu context, flat arena memory, emulated stack,")
    parts.append("   native C calls; see docs/reversing/LIFTER.md.               */")
    parts.append('#include "d2r/cpu.h"')
    parts.append("#include <string.h>")
    if any(e in module.crt_overrides for e in entries):
        parts.append('#include "d2r/crt_native.h"')
    if any(lf.x87 == "fp80" for lf in liftd.values()):
        # A TU containing any fp80-standalone function carries the extracted
        # support preamble instead of the header include: its `static`
        # definitions satisfy fp80 and standalone functions alike, and the
        # TU links without runtime/src/fp80.o.
        if any(getattr(lf, "fp80_standalone", False) for lf in liftd.values()):
            parts.append(fp80_standalone_preamble(bodies))
        else:
            parts.append('#include "d2r/fp80.h"')
    if any(lf.uses_float for lf in liftd.values()):
        parts.append("#include <math.h>")
    used: set[str] = set()
    for lf in liftd.values():
        used |= lf.wide_helpers
    wide = wide_preamble(used)
    if wide:                     # only for TUs that lowered wide varnodes
        parts.append(wide)
    parts.append("")
    for e in protos:
        parts.append(f"void {module.cname_of(e)}(d2r_cpu *c);")
    parts.append("")
    for body in bodies:
        parts.append(body)
        parts.append("")
    if module.cooperative_exit:
        # Bake the emitter version into each object; recompiling old generated
        # source against a newer runtime must not silently upgrade its claim.
        parts.append('_Static_assert(D2R_COOPERATIVE_ABI == 1u, "regenerate cooperative code for this ABI");')
        for e in module.entry_names(set(entries)):
            name = module.cname_of(e)
            parts.append(f"const d2r_guest_certificate d2r_coop_{name} = "
                         f"{{ {name}, 1u }};")
    return "\n".join(parts)


def emit_targets_tu(module: Module, selected: set[int]) -> str:
    """The {addr -> fn} dispatch table consumed by d2r_dispatch()."""
    parts: list[str] = []
    parts.append("/* Generated by d2-recomp tools/recomp/pcodelift.py — do not edit.")
    parts.append("   Dispatch table: sorted by address for d2r_find_target(). */")
    parts.append('#include "d2r/cpu.h"')
    parts.append("")
    entries = module.entry_names(selected)
    for e in entries:
        parts.append(f"void {module.cname_of(e)}(d2r_cpu *c);")
    parts.append("")
    parts.append("const d2r_target g_d2r_targets[] = {")
    for e in entries:
        parts.append(f"    {{ {e:#010x}u, {module.cname_of(e)} }},")
    parts.append("};")
    parts.append("")
    parts.append(f"const uint32_t g_d2r_target_count = "
                 f"{len(entries)}u;")
    parts.append("")
    return "\n".join(parts)


def emit_image_tu(pe_path: str, max_bytes: int) -> tuple[str, int, int]:
    """Harness: PE sections as const arrays + a mapper into d2r_memory."""
    from pe import PEImage, PEError              # tools/recomp/pe.py
    try:
        pe = PEImage.from_file(pe_path)
    except PEError as exc:
        raise LiftError(f"{pe_path}: {exc}") from exc

    parts: list[str] = []
    parts.append("/* Generated by d2-recomp tools/recomp/pcodelift.py — do not edit.")
    parts.append(f"   Section images of {Path(pe_path).name} "
                 f"(base {pe.image_base:#010x}) for the test harness. */")
    parts.append('#include "d2r/cpu.h"')
    parts.append("")
    total = 0
    mapped = 0
    for i, s in enumerate(sorted(pe.sections, key=lambda s: s.vaddr)):
        if not s.rawsize:
            continue                              # BSS: the arena is zeroed
        if total + s.rawsize > max_bytes:
            raise LiftError(f"section {s.name} exceeds --max-image-bytes "
                            f"({max_bytes}); raise it to map full images")
        data = pe.data[s.rawptr:s.rawptr + s.rawsize]
        total += len(data)
        mapped += 1
        parts.append(f"static const uint8_t d2r_sec_{i}[{len(data)}u] = {{")
        for off in range(0, len(data), 20):
            chunk = data[off:off + 20]
            parts.append("    " + "".join(f"0x{b:02X}," for b in chunk))
        parts.append("};")
        parts.append("")
    parts.append("void d2r_image_map(d2r_memory *mem) {")
    for i, s in enumerate(sorted(pe.sections, key=lambda s: s.vaddr)):
        if not s.rawsize:
            continue
        va = pe.image_base + s.vaddr
        parts.append(f"    d2r_mem_write_proto_seed(mem, {va:#010x}u, "
                     f"d2r_sec_{i}, {s.rawsize}u, 0);")
    parts.append("}")
    parts.append("")
    return "\n".join(parts), pe.image_base, mapped


def emit_main_tu(entry: int, result_addr: int | None, expect: int | None,
                 stack_top: int, mem_size: int) -> str:
    """Harness main: map image, push sentinel, call entry, verify."""
    parts: list[str] = []
    parts.append("/* Generated by d2-recomp tools/recomp/pcodelift.py — do not edit. */")
    parts.append('#include "d2r/cpu.h"')
    parts.append("#include <stdio.h>")
    parts.append("#include <stdlib.h>")
    parts.append("#include <string.h>")
    parts.append("")
    parts.append("void d2r_image_map(d2r_memory *mem);")
    parts.append(f"void f_{entry:08x}(d2r_cpu *c);")
    parts.append("extern const d2r_target g_d2r_targets[];")
    parts.append("extern const uint32_t g_d2r_target_count;")
    parts.append("")
    parts.append("int main(void) {")
    parts.append("    d2r_cpu cpu;")
    parts.append("    memset(&cpu, 0, sizeof cpu);")
    parts.append(f"    cpu.mem = d2r_mem_create({mem_size:#x}u);")
    parts.append("    if (!cpu.mem) return 2;")
    parts.append("    d2r_image_map(cpu.mem);")
    parts.append("    d2r_set_targets(g_d2r_targets, g_d2r_target_count);")
    parts.append("")
    parts.append(f"    d2r_store(cpu.mem, {(stack_top - 4) & 0xFFFFFFFF:#x}u, 4u, "
                 f"{ENTRY_RET_SENTINEL:#x}u, 0);")
    parts.append(f"    d2r_reg_put(&cpu, {ESP_OFF}u, 4u, "
                 f"{(stack_top - 4) & 0xFFFFFFFF:#x}u);")
    parts.append(f"    f_{entry:08x}(&cpu);")
    parts.append("")
    parts.append(f"    uint32_t end_esp = (uint32_t)d2r_reg_get(&cpu, {ESP_OFF}u, 4u);")
    parts.append(f"    uint32_t end_eip = (uint32_t)d2r_reg_get(&cpu, {EIP_OFF}u, 4u);")
    if result_addr is not None:
        parts.append(f"    uint32_t result = (uint32_t)d2r_load(cpu.mem, "
                     f"{result_addr:#x}u, 4u, 0);")
        parts.append('    printf("result = %u (esp=%#x eip=%#x)\\n", '
                     "result, end_esp, end_eip);")
    else:
        parts.append('    printf("esp=%#x eip=%#x\\n", end_esp, end_eip);')
    parts.append("    int ok = (end_esp == "
                 f"{stack_top:#x}u) && (end_eip == {ENTRY_RET_SENTINEL:#x}u);")
    if result_addr is not None and expect is not None:
        parts.append(f"    ok = ok && (result == {expect}u);")
    parts.append('    puts(ok ? "PASS: recompiled x86 (Ghidra p-code) matched '
                 'expectation" : "FAIL");')
    parts.append("    d2r_mem_destroy(cpu.mem);")
    parts.append("    return ok ? 0 : 1;")
    parts.append("}")
    parts.append("")
    return "\n".join(parts)


# --------------------------------------------------------------------------
# Report
# --------------------------------------------------------------------------

def merge_reports(reports: list[dict]) -> dict:
    """Combine per-chunk reports into one."""
    merged = {
        "binary": reports[0]["binary"],
        "source": reports[0]["source"],
        "functions": [],
        "totals": Counter(),
        "opcode_histogram": Counter(),
        "unlifted_opcode_histogram": Counter(),
        "unmapped_space_ids": set(),
    }
    for rep in reports:
        merged["functions"].extend(rep["functions"])
        for k in ("ops", "lifted", "hooked", "trapped"):
            merged["totals"][k] += rep["totals"].get(k, 0)
        merged["opcode_histogram"].update(rep["opcode_histogram"])
        merged["unlifted_opcode_histogram"].update(
            rep["unlifted_opcode_histogram"])
        merged["unmapped_space_ids"].update(rep["unmapped_space_ids"])
    merged["totals"] = dict(merged["totals"])
    merged["opcode_histogram"] = dict(sorted(merged["opcode_histogram"].items()))
    merged["unlifted_opcode_histogram"] = dict(
        sorted(merged["unlifted_opcode_histogram"].items()))
    merged["unmapped_space_ids"] = sorted(merged["unmapped_space_ids"])
    return merged


def build_report(module: Module, liftd: dict[int, FuncLifter],
                 selected: set[int]) -> dict:
    fns = []
    tot = Counter()
    bad = Counter()
    for e in sorted(selected):
        lf = liftd[e]
        trapped_ops = len(lf.ops) - lf.lifted - lf.hooked
        fns.append({
            "name": lf.f.get("name", "?"),
            "entry": e,
            "ops": len(lf.ops),
            "lifted": lf.lifted,
            "hooked": lf.hooked,
            "trapped": trapped_ops,
            "trap_reasons": dict(sorted(lf.trapped.items())),
            "unlifted_opcodes": dict(sorted(lf.bad_hist.items())),
        })
        tot["ops"] += len(lf.ops)
        tot["lifted"] += lf.lifted
        tot["hooked"] += lf.hooked
        tot["trapped"] += trapped_ops
        bad.update(lf.bad_hist)
    hist: Counter[str] = Counter()
    for e in sorted(selected):
        hist.update(liftd[e].op_hist)
    return {
        "binary": module.binary,
        "source": module.source_path,
        "functions": fns,
        "totals": dict(tot),
        "opcode_histogram": dict(sorted(hist.items())),
        "unlifted_opcode_histogram": dict(sorted(bad.items())),
        "unmapped_space_ids": sorted(module.unknown_space_ids),
    }


def print_report(rep: dict) -> None:
    for f in rep["functions"]:
        pct = 100.0 * f["lifted"] / f["ops"] if f["ops"] else 100.0
        line = (f"  {f['name']} @ {f['entry']:#010x}: {f['lifted']}/{f['ops']}"
                f" lifted ({pct:.1f}%)")
        if f["hooked"]:
            line += f", {f['hooked']} hooked"
        if f["trapped"]:
            line += f", {f['trapped']} TRAPPED {f['unlifted_opcodes']}"
        print(line)
    t = rep["totals"]
    pct = 100.0 * t.get("lifted", 0) / t["ops"] if t.get("ops") else 100.0
    print(f"coverage TOTAL: {t.get('lifted', 0)}/{t.get('ops', 0)} lifted "
          f"({pct:.1f}%), {t.get('hooked', 0)} hooked, "
          f"{t.get('trapped', 0)} trapped")
    if rep["unlifted_opcode_histogram"]:
        print("unlifted opcodes: "
              + ", ".join(f"{k}={v}" for k, v
                          in rep["unlifted_opcode_histogram"].items()))
    else:
        print(f"opcodes: {len(rep['opcode_histogram'])} distinct, all supported")
    if rep["unmapped_space_ids"]:
        print("note: unmapped LOAD/STORE space ids treated as ram: "
              + ", ".join(str(i) for i in rep["unmapped_space_ids"]))


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------

def check_syntax(paths: list[str]) -> None:
    cc = cc_command()
    for p in paths:
        cmd = cc + CCFLAGS + ["-fsyntax-only", "-Iruntime/include", p]
        print(f"cc  : {' '.join(cmd)}")
        proc = subprocess.run(cmd)
        if proc.returncode != 0:
            raise LiftError(f"syntax check failed for {p}")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Ghidra p-code -> C11 lifter")
    ap.add_argument("pcode", help="export_pcode.py JSON / JSONL")
    ap.add_argument("-o", "--out", required=True,
                    help="output .c file (library TU) or directory "
                         "(lifted.c + targets.c + optional harness)")
    ap.add_argument("--x87", choices=("binary64", "fp80", "fp80-standalone"),
                    default="binary64",
                    help="x87 mode: binary64 approximation (default), "
                         "exact fp80 bridge (links runtime/src/fp80.c), or "
                         "fp80-standalone (emits an extracted fp80 support "
                         "preamble; no fp80.o needed)")
    ap.add_argument("--crt-overrides", metavar="JSON",
                    help="opt in to reviewed conditional CRT predicates; requires --image")
    ap.add_argument("--select", metavar="V1,V2,...",
                    help="lift only these function entries (default: all)")
    ap.add_argument("--image", metavar="PE_FILE",
                    help="with -o DIR: emit image.c from this PE's sections")
    ap.add_argument("--entry", type=lambda v: int(v, 0),
                    help="with -o DIR: emit main.c calling this entry")
    ap.add_argument("--result", type=lambda v: int(v, 0),
                    help="with --entry: result slot address main() reads")
    ap.add_argument("--expect", type=lambda v: int(v, 0),
                    help="with --result: expected value (default: print only)")
    ap.add_argument("--stack-top", type=lambda v: int(v, 0), default=STACK_TOP)
    ap.add_argument("--mem-size", type=lambda v: int(v, 0), default=MEM_SIZE)
    ap.add_argument("--max-image-bytes", type=int, default=8 * 1024 * 1024,
                    help="cap on harness image size (default 8 MiB)")
    ap.add_argument("--check", action="store_true",
                    help="run $CC -fsyntax-only (with -Wall -Wextra) on outputs")
    ap.add_argument("--chunk", metavar="N", type=int, default=0,
                    help="with -o DIR: split lifted functions into TUs of N "
                         "functions (lifted_000.c, ...); every TU carries "
                         "prototypes for the full set so cross-chunk CALLs "
                         "compile")
    ap.add_argument("--report", metavar="FILE",
                    help="write the lift report as JSON")
    ap.add_argument("--relocs", metavar="JSON",
                    help="relocation table JSON for a dynamically relocated module")
    args = ap.parse_args(argv)

    try:
        module = load_module(args.pcode)
        if args.relocs:
            module.load_relocs(args.relocs)
        if args.x87 in ("fp80", "fp80-standalone") and args.image:
            from pe import PEImage
            image = PEImage.from_file(args.image)
            module.code_reader = lambda va, n: image.read(va - image.image_base, n)
        selected = set(module.functions)
        if args.select:
            selected = {int(v, 0) for v in args.select.split(",")}
            missing = selected - set(module.functions)
            if missing:
                raise LiftError("selected functions not in dump: "
                                + ", ".join(hex(e) for e in sorted(missing)))
        if not selected:
            raise LiftError("nothing to lift")

        if args.crt_overrides:
            if not args.image:
                raise LiftError("--crt-overrides requires --image")
            module.enable_crt_overrides(args.crt_overrides, args.image, selected)

        liftd: dict[int, FuncLifter] | None = None
        reports: list[dict] = []
        out = Path(args.out)
        written: list[str] = []
        if str(args.out).endswith(".c"):
            out.parent.mkdir(parents=True, exist_ok=True)
            liftd = {e: FuncLifter(module.functions[e], module, selected, x87=args.x87)
                     for e in selected}
            out.write_text(emit_tu(module, selected, liftd), encoding="utf-8")
            written.append(str(out))
            reports.append(build_report(module, liftd, selected))
        elif args.chunk:
            outdir = out
            outdir.mkdir(parents=True, exist_ok=True)
            entries = sorted(selected)
            for ci, start in enumerate(range(0, len(entries), args.chunk)):
                chunk = entries[start:start + args.chunk]
                chunk_liftd = {e: FuncLifter(module.functions[e], module,
                                             selected, x87=args.x87) for e in chunk}
                path = outdir / f"lifted_{ci:03d}.c"
                path.write_text(
                    emit_tu(module, set(chunk), chunk_liftd,
                            proto_entries=selected),
                    encoding="utf-8")
                written.append(str(path))
                reports.append(build_report(module, chunk_liftd, set(chunk)))
                print(f"chunk {ci:03d}: {len(chunk)} functions -> {path}")
            liftd = {}      # nothing retained; reports carry the data
            targets_c = outdir / "targets.c"
            targets_c.write_text(emit_targets_tu(module, selected),
                                 encoding="utf-8")
            written.append(str(targets_c))
        else:
            outdir = out
            outdir.mkdir(parents=True, exist_ok=True)
            lifted_c = outdir / "lifted.c"
            liftd = {e: FuncLifter(module.functions[e], module, selected, x87=args.x87)
                     for e in selected}
            lifted_c.write_text(emit_tu(module, selected, liftd),
                                encoding="utf-8")
            written.append(str(lifted_c))
            reports.append(build_report(module, liftd, selected))
            targets_c = outdir / "targets.c"
            targets_c.write_text(emit_targets_tu(module, selected),
                                 encoding="utf-8")
            written.append(str(targets_c))
            if args.image:
                image_c, _, nsec = emit_image_tu(args.image,
                                                 args.max_image_bytes)
                ipath = outdir / "image.c"
                ipath.write_text(image_c, encoding="utf-8")
                written.append(str(ipath))
                print(f"image: {nsec} section(s) from {args.image}")
            if args.entry is not None:
                if args.entry not in selected:
                    raise LiftError(f"--entry {args.entry:#x} is not lifted")
                main_c = outdir / "main.c"
                main_c.write_text(
                    emit_main_tu(args.entry, args.result, args.expect,
                                 args.stack_top, args.mem_size),
                    encoding="utf-8")
                written.append(str(main_c))

        rep = (merge_reports(reports) if len(reports) > 1
               else reports[0] if reports else
               build_report(module, liftd or {}, selected))
        if args.relocs:
            module.verify_relocs(selected)
        print(f"lift: {module.binary}: {len(selected)} functions, "
              f"{rep['totals'].get('ops', 0)} ops")
        print_report(rep)
        for w in written:
            print(f"wrote: {w}")
        if args.report:
            Path(args.report).write_text(
                json.dumps(rep, indent=1) + "\n", encoding="utf-8")
            print(f"wrote: {args.report}")
        if args.check:
            check_syntax(written)
            print("check: syntax OK (no warnings)")
        return 0
    except (LiftError, OSError, json.JSONDecodeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
