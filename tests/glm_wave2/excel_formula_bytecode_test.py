#!/usr/bin/env python3
"""excel_formula_bytecode_test.py — INDEPENDENT cross-check of the D2
formula-bytecode compiler (wave 44 glm2-excel-formula-bytecode lane).

The C acceptance harness (runtime/src/excel_compile_test.c) implements
the recovered compiler: FUN_006c1ae0 shunting-yard (tokenizer
FUN_006c11c0, shunt FUN_006c18a0, arity FUN_006c1820, const/name
emitters FUN_006c19c0/0x006c1a50, fold evaluator FUN_006c0bc0), the
name resolvers FUN_006119f0/FUN_006314a0, the function tables
LAB_00611930/LAB_00631430 and the bytecode cache append FUN_006118b0.
Per the fleet cross-check rule (python == C == reference before any
bit-exact claim), this module RE-DERIVES the whole compiler in Python
with a structurally different implementation: dict pools, pure
tokenizer/shunting-yard functions, struct.pack assembly.

Layers:
  1. Synthetic units: hand-derived bytecode for every grammar branch
     (token ids -> bytecode ops, precedence, fold, sentinel, name
     resolution through the skillcalc/misscalc/skills/missiles/
     itemstatcost pools, function-marker arity, ternary colon).
  2. Real tier: every type-25 formula cell of misc/skills/skilldesc
     compiles to the exact reference cache offset (u32 per record) for
     ALL 22889 cells, plus the three-way row python == C == reference
     at every formula cell (and payload-exact for skilldesc, whose only
     residual was this lane's target). SKIPPED - never failed - when
     the census extract / reference bins / C emission are absent.

Run:  python3 tests/glm_wave2/excel_formula_bytecode_test.py
"""
from __future__ import annotations

import re
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXTRACT = ROOT / "build" / "glm2-txt-census" / "run-001" / "extract"
BINS = ROOT / "build" / "glm2-txt-bin" / "run-001" / "bins"
CEMIT = ROOT / "build" / "glm2-txtbin" / "acceptance-run"

U32 = 0xFFFFFFFF


def u32(x: int) -> int:
    return x & U32


def s32(x: int) -> int:
    x &= U32
    return x - 0x100000000 if x >= 0x80000000 else x


# --------------------------------------------------------------- bytecode
# tokenizer token ids (exe numbering, FUN_006c11c0)
T_LP, T_RP, T_COMMA, T_PLUS, T_MINUS, T_MUL = 0, 1, 2, 3, 4, 5
T_DIV, T_Q, T_COLON, T_POW = 6, 7, 8, 9
T_LE, T_LT, T_GT, T_GE, T_EQ, T_NE = 0xA, 0xB, 0xC, 0xD, 0xE, 0xF
T_NUM, T_NAME, T_FUNC = 0x10, 0x11, 0x12

# bytecode ops (emitted stream + executor FUN_006c0bc0)
B_FUNC, B_SENT = 0x01, 0x02
B_LT, B_GT, B_LE, B_GE, B_EQ, B_NE = 0xA, 0xB, 0xC, 0xD, 0xE, 0xF
B_ADD, B_SUB, B_MUL, B_DIV, B_POW = 0x10, 0x11, 0x12, 0x13, 0x14
B_NEG, B_TERN, B_COLON = 0x15, 0x16, 0x17

TOK2OP = {T_LE: B_LE, T_LT: B_LT, T_GT: B_GT, T_GE: B_GE, T_EQ: B_EQ,
          T_NE: B_NE, T_PLUS: B_ADD, T_MINUS: B_SUB, T_MUL: B_MUL,
          T_DIV: B_DIV, T_POW: B_POW, T_Q: B_TERN}

# precedence by bytecode op (DAT_006fc874)
PREC = bytes.fromhex("170102030909090909090f0f0f0f0f0f1111131314151600")

MAXOP = 0x40
CAP = 0x400

FUNCS_SKILLS = {"min": 0, "max": 1, "accr": 2, "skill": 3, "miss": 4,
                "stat": 5, "sklvl": 6}
FUNCS_ITEMS = {"min": 0, "max": 1, "accr": 2, "stat": 3}


def _is_space(c):
    return c in " \t\n\v\f\r"


def _is_digit(c):
    return "0" <= c <= "9"


def _is_alpha(c):
    return "A" <= c <= "Z" or "a" <= c <= "z"


def _is_alnum(c):
    return _is_alpha(c) or _is_digit(c)


def fourcc(name: str) -> int:
    b = name.lower()[:4].encode("latin-1")
    return struct.unpack("<I", b + b" " * (4 - len(b)))[0]


def load_col(path: Path, col: str) -> list:
    lines = path.read_text(encoding="latin-1").split("\n")
    hdr = [h.lower() for h in lines[0].rstrip("\r").split("\t")]
    ci = hdr.index(col.lower())
    rows = []
    for ln in lines[1:]:
        ln = ln.rstrip("\r")
        if not ln:
            continue
        f = ln.split("\t")
        if f and f[0] == "Expansion":
            continue
        rows.append(f[ci] if ci < len(f) else "")
    return rows


class Pools:
    """The linker pools the resolvers read (exe state at compile time:
    skillcalc/misscalc fourcc arrays, skills/missiles/itemstatcost
    string pools, all fully populated by the earlier table passes)."""

    def __init__(self, extract: Path):
        self.skillcalc: dict = {}
        for i, code in enumerate(
                load_col(extract / "data__global__excel__skillcalc.txt",
                         "code")):
            self.skillcalc.setdefault(fourcc(code), i)
        self.misscalc: dict = {}
        for i, code in enumerate(
                load_col(extract / "data__global__excel__misscalc.txt",
                         "code")):
            self.misscalc.setdefault(fourcc(code), i)
        self.skills: dict = {}
        for i, name in enumerate(
                load_col(extract / "data__global__excel__skills.txt",
                         "skill")):
            self.skills.setdefault(name.lower(), i)
        self.missiles: dict = {}
        for i, name in enumerate(
                load_col(extract / "data__global__excel__missiles.txt",
                         "missile")):
            self.missiles.setdefault(name.lower(), i)
        self.isc: dict = {}
        for i, name in enumerate(
                load_col(extract / "data__global__excel__itemstatcost.txt",
                         "stat")):
            self.isc.setdefault(name.lower(), i)


def resolve_skills(p, name, mode, extra):
    """FUN_006119f0 -> (value, flags) or (None, 0) for -1."""
    if mode == 1:
        if extra in (3, 6):                        # skill( / sklvl(
            hit = p.skills.get(name.lower())
            if hit is not None:
                return (hit, 1)
            k = fourcc(name)
            if k in p.skillcalc:
                return (p.skillcalc[k], 0)
            return (None, 0)
        if extra == 4:                             # miss(
            hit = p.missiles.get(name.lower())
            if hit is not None:
                return (hit, 1)
            k = fourcc(name)
            if k in p.misscalc:
                return (p.misscalc[k], 0)
            return (None, 0)
        if extra == 5:                             # stat(
            hit = p.isc.get(name.lower())
            if hit is not None:
                return (hit, 1)
            low = name.lower()
            if low == "base":
                return (1, 0)
            if low == "mod":
                return (2, 0)
            return (0, 0)
    k = fourcc(name)                               # default: skillcalc
    if k in p.skillcalc:
        return (p.skillcalc[k], 0)
    return (None, 0)


def resolve_items(p, name, mode, extra):
    """FUN_006314a0 -> (value, flags) or (None, 0) for -1."""
    if mode == 1 and extra == 3:                   # stat(
        hit = p.isc.get(name.lower())
        if hit is not None:
            return (hit, 1)
        low = name.lower()
        if low == "base":
            return (1, 0)
        if low == "mod":
            return (2, 0)
        return (0, 0)
    return (0, 0)                                  # bare name -> NAME(0)


def arity(op, val, itemspath):
    """FUN_006c1820 + LAB_006119e0 / LAB_00631490."""
    if op == B_FUNC:
        return 2 if (itemspath or val != 6) else 3
    if B_LT <= op <= B_POW:
        return 2
    if op == B_NEG:
        return 1
    if op == B_TERN:
        return 3
    return 0


class CompileFail(Exception):
    pass


def _emit(out, v, isname):
    base = 4 if isname else 7
    if u32(v + 0x80) < 0x100:
        out.append(base)
        out.append(v & 0xFF)
    elif u32(v + 0x8000) < 0x10000:
        out.append(base + 1)
        out += struct.pack("<H", v & 0xFFFF)
    else:
        out.append(base + 2)
        out += struct.pack("<I", v & U32)


def _shunt(out, opstack, valstack, tok, val, depth, balance, itemspath):
    """FUN_006c18a0; returns (depth, balance)."""
    while depth > 0:
        top = opstack[depth - 1]
        if top == B_FUNC or tok == T_RP or top >= B_COLON:
            break
        if PREC[top] < tok:
            break
        ar = arity(top, valstack[depth - 1], itemspath)
        if balance < ar:
            raise CompileFail
        if len(out) >= CAP:
            raise CompileFail
        out.append(top)
        depth -= 1
        balance += 1 - ar
    if tok == B_COLON or tok == T_COMMA + 1:       # ',' shunts as token 3
        return (depth, balance)
    if tok == 0:
        if not out:
            raise CompileFail
        out.append(0)
        return (depth, balance)
    if depth >= MAXOP:
        raise CompileFail
    if depth < len(opstack):
        opstack[depth] = tok
        valstack[depth] = val
    else:
        opstack.append(tok)
        valstack.append(val)
    return (depth + 1, balance)


def _flush_rparen(out, opstack, valstack, depth, balance, itemspath):
    """case ')' (0x006c1b94)."""
    if depth <= 0:
        raise CompileFail
    while True:
        top = opstack[depth - 1]
        if top == B_SENT:
            break
        val = valstack[depth - 1]
        ar = arity(top, val, itemspath)
        if balance < ar:
            raise CompileFail
        if len(out) >= CAP:
            raise CompileFail
        out.append(top)
        balance += 1 - ar
        if top == B_FUNC:
            if len(out) >= CAP:
                raise CompileFail
            out.append(val & 0xFF)                 # low byte of func id
            break
        depth -= 1
        if depth <= 0:
            raise CompileFail
    if depth <= 0:
        raise CompileFail
    top = opstack[depth - 1]
    if top in (B_SENT, B_FUNC):
        depth -= 1
        del opstack[depth:]
        del valstack[depth:]
        return (depth, balance)
    raise CompileFail


def _pop(st):
    return st.pop() if st else 0


def eval_rpn(code):
    """FUN_006c0bc0 fold (no function table): i32 wrap, IDIV trunc,
    /0 -> 0, signed compares, unknown op stops at stack top."""
    st = []
    i, n = 0, len(code)
    while i < n:
        op = code[i]
        i += 1
        if op == 0:
            break
        if op in (7, 4):
            if i + 1 > n:
                return 0
            st.append(s32(int.from_bytes(code[i:i + 1], "little",
                                         signed=True)))
            i += 1
        elif op in (8, 5):
            if i + 2 > n:
                return 0
            st.append(s32(struct.unpack_from("<h", code, i)[0]))
            i += 2
        elif op in (9, 6):
            if i + 4 > n:
                return 0
            st.append(s32(struct.unpack_from("<i", code, i)[0]))
            i += 4
        elif op == B_FUNC:
            st.append(0)                           # no table: pushes 0
        elif B_LT <= op <= B_TERN:
            r = _pop(st)
            l = _pop(st)
            a, b = s32(l), s32(r)
            if op == B_LT:
                v = int(a < b)
            elif op == B_GT:
                v = int(a > b)
            elif op == B_LE:
                v = int(a <= b)
            elif op == B_GE:
                v = int(a >= b)
            elif op == B_EQ:
                v = int(l == r)
            elif op == B_NE:
                v = int(l != r)
            elif op == B_ADD:
                v = s32(l + r)
            elif op == B_SUB:
                v = s32(l - r)
            elif op == B_MUL:
                v = s32(l * r)
            elif op == B_DIV:
                if r == 0:
                    v = 0
                else:
                    q = abs(a) // abs(b)
                    v = s32(-q if (a < 0) != (b < 0) else q)
            elif op == B_POW:
                if b <= 0:
                    v = 1
                else:
                    v = a
                    for _ in range(b - 1):
                        v = s32(v * a)
            elif op == B_NEG:
                v = s32(-l)
            else:                                  # B_TERN: else,then,cond
                e, t = r, l
                cond = _pop(st)
                v = t if cond != 0 else e
            st.append(v & U32)
        else:
            break                                  # unknown op: stack top
    return st[-1] if st else 0


def compile_formula(text, p, itemspath):
    """FUN_006c1ae0: compiled bytes (incl. NUL) or None on failure."""
    out = bytearray()
    opstack: list = []
    valstack: list = []
    depth = balance = 0
    last_operand = 0
    nofold = 0
    prev_tok = 0
    pos, n = 0, len(text)
    try:
        while True:
            # ---- tokenizer step (FUN_006c11c0) ----
            while pos < n and (_is_space(text[pos]) or text[pos] == '"'):
                pos += 1
            if pos >= n:
                break
            c = text[pos]
            tok = None
            val = 0
            mode = opstack[depth - 1] if depth > 0 else prev_tok
            extra = valstack[depth - 1] if depth > 0 else 0
            resolver = resolve_items if itemspath else resolve_skills
            if _is_digit(c):
                v = 0
                while pos < n and _is_digit(text[pos]):
                    v = u32(ord(text[pos]) - 0x30 + v * 10)
                    pos += 1
                tok, val = T_NUM, v
            elif c == "'":
                pos += 1
                buf = []
                while pos < n and text[pos] != "'":
                    if len(buf) < 0xFF:
                        buf.append(text[pos])
                    pos += 1
                if pos < n:
                    pos += 1
                r = resolver(p, "".join(buf), mode, extra)
                if r[0] is None:
                    tok, val = T_NUM, 0
                else:
                    tok, val = (T_NUM if r[1] else T_NAME), u32(r[0])
            elif _is_alpha(c):
                buf = []
                while pos < n and _is_alnum(text[pos]):
                    if len(buf) < 0xFF:
                        buf.append(text[pos])
                    pos += 1
                nm = "".join(buf)
                while pos < n and _is_space(text[pos]):
                    pos += 1
                if pos < n and text[pos] == "(":
                    fid = (FUNCS_ITEMS if itemspath else FUNCS_SKILLS).get(
                        nm.lower())
                    if fid is not None:
                        tok, val = T_FUNC, fid
                        pos += 1                   # consumes '('
                if tok is None:
                    r = resolver(p, nm, mode, extra)
                    if r[0] is None:
                        tok, val = T_NUM, 0
                    else:
                        tok, val = (T_NUM if r[1] else T_NAME), u32(r[0])
            elif c == ".":
                pos += 1
                buf = []
                while pos < n and _is_alnum(text[pos]):
                    if len(buf) < 0xFF:
                        buf.append(text[pos])
                    pos += 1
                r = resolver(p, "".join(buf), mode, extra)
                if r[0] is None:
                    break                          # NULL: stream ends
                tok, val = T_NUM, u32(r[0])        # '.'-path: always NUM
            else:
                simple = {"(": T_LP, ")": T_RP, ",": T_COMMA, "+": T_PLUS,
                          "-": T_MINUS, "*": T_MUL, "/": T_DIV, "?": T_Q,
                          ":": T_COLON, "^": T_POW}
                if c in simple:
                    tok = simple[c]
                    pos += 1
                elif c == "<":
                    pos += 1
                    if pos < n and text[pos] == "=":
                        tok, val = T_LE, 0
                        pos += 1
                    else:
                        tok = T_LT
                elif c == ">":
                    pos += 1
                    if pos < n and text[pos] == "=":
                        tok, val = T_GE, 0
                        pos += 1
                    else:
                        tok = T_GT
                elif c == "=":
                    pos += 1
                    if pos < n and text[pos] == "=":
                        tok, val = T_EQ, 0
                        pos += 1
                    else:
                        break                      # NULL
                elif c == "!":
                    pos += 1
                    if pos < n and text[pos] == "=":
                        tok, val = T_NE, 0
                        pos += 1
                    else:
                        break                      # NULL
                else:
                    break                          # NULL
            prev_tok = tok
            # ---- compiler switch (jump table at 0x006c1f0c) ----
            if tok == T_LP:
                if depth >= MAXOP:
                    return None
                if depth < len(opstack):
                    opstack[depth], valstack[depth] = B_SENT, 0
                else:
                    opstack.append(B_SENT)
                    valstack.append(0)
                depth += 1
                last_operand = 0
            elif tok == T_RP:
                depth, balance = _flush_rparen(out, opstack, valstack,
                                               depth, balance, itemspath)
                last_operand = 0
            elif tok == T_COMMA:
                depth, balance = _shunt(out, opstack, valstack,
                                        T_COMMA + 1, 0, depth, balance,
                                        itemspath)
                last_operand = 0
            elif tok in (T_PLUS, T_MINUS, T_MUL, T_DIV, T_POW, T_Q,
                         T_COLON, T_LE, T_LT, T_GT, T_GE, T_EQ, T_NE):
                op = B_COLON if tok == T_COLON else TOK2OP[tok]
                if tok == T_MINUS:
                    op = B_SUB if last_operand else B_NEG
                depth, balance = _shunt(out, opstack, valstack, op, 0,
                                        depth, balance, itemspath)
                last_operand = 0
            elif tok == T_NUM:
                if len(out) >= CAP:
                    return None
                _emit(out, val, False)
                balance += 1
                last_operand = 1
            elif tok == T_NAME:
                if len(out) >= CAP:
                    return None
                _emit(out, val, True)
                balance += 1
                last_operand = 1
                nofold = 1
            elif tok == T_FUNC:
                if depth >= MAXOP:
                    return None
                if depth < len(opstack):
                    opstack[depth], valstack[depth] = B_FUNC, val
                else:
                    opstack.append(B_FUNC)
                    valstack.append(val)
                depth += 1
                last_operand = 1
                nofold = 1
            else:
                return None
        depth, balance = _shunt(out, opstack, valstack, 0, 0, depth,
                                balance, itemspath)
        if not nofold:                             # constant folding
            v = eval_rpn(bytes(out))
            folded = bytearray()
            _emit(folded, u32(v), False)
            out = folded
            depth, balance = _shunt(out, opstack, valstack, 0, 0, 0, 0,
                                    itemspath)
    except CompileFail:
        return None
    return bytes(out)


def load_schema_cols(table: str):
    src = (ROOT / "runtime" / "src" / "excel_compile.c").read_text()
    arr = {"misc": "armor"}.get(table, table)
    m = re.search(r"static const d2r_xc_col k_cols_%s\[\] = \{(.*?)\n\};"
                  % arr, src, re.S)
    cols = []
    for mm in re.finditer(
            r'XC_C\("([^"]*)",\s*25,\s*\d+,\s*(0x[0-9a-fA-F]+|\d+),\s*4,'
            r'\s*(0x[0-9a-fA-F]+|\d+)', m.group(1)):
        cols.append((mm.group(1), int(mm.group(2), 0), int(mm.group(3), 0)))
    return cols


def table_rows(table: str):
    lines = (EXTRACT / ("data__global__excel__%s.txt" % table)).read_text(
        encoding="latin-1").split("\n")
    hdr = [h.lower() for h in lines[0].rstrip("\r").split("\t")]
    rows = [l.rstrip("\r").split("\t") for l in lines[1:]
            if l.rstrip("\r") and l.rstrip("\r").split("\t")[0] != "Expansion"]
    return hdr, rows


def walk_cells(table: str, pools):
    """Yield ((rec, col, file-offset), ref u32, my u32) per formula cell,
    recompiling the cache exactly like the exe (rec-major, schema-minor)."""
    cols = load_schema_cols(table)
    itemspath = next(iter({c[2] for c in cols})) == 0x631530
    hdr, rows = table_rows(table)
    ref = (BINS / f"{table}.bin").read_bytes()
    count = struct.unpack_from("<I", ref, 0)[0]
    stride = (len(ref) - 4) // count
    cache = bytearray()
    for rno, f in enumerate(rows):
        for (name, off, cb) in cols:
            ci = hdr.index(name.lower()) if name.lower() in hdr else None
            cell = f[ci] if (ci is not None and ci < len(f)) else None
            if cell is None or not cell.strip():
                mine = U32
            else:
                b = compile_formula(cell, pools, itemspath)
                if not b:
                    mine = U32
                else:
                    mine = len(cache)
                    cache += b
            (rv,) = struct.unpack_from("<I", ref, 4 + rno * stride + off)
            yield ((rno, name, 4 + rno * stride + off), rv, mine)


# Documented NON-formula residuals left in the C emission (not this
# lane's target; every one is named in docs/fleet/EXCEL_FORMULA_BYTECODE.md):
#   misc rec45-47 TMogMin/TMogMax: whitespace-only ' ' cells compile to
#   0xF0 in the exe vs 0 in the model (6 bytes).
#   skills rec159 'MaggotEgg' warp bit byte: exe 0x10 vs model 0 (1 byte).
C_RESIDUALS = {
    "misc": {4 + r * 424 + o for r in (45, 46, 47) for o in (0x13A, 0x13B)},
    "skills": {4 + 159 * 572 + 8},
    "skilldesc": set(),
}


class Grammar(unittest.TestCase):
    pools: Pools = None

    @classmethod
    def setUpClass(cls):
        if not (EXTRACT / "data__global__excel__skillcalc.txt").is_file():
            raise unittest.SkipTest("census extract not staged")
        cls.pools = Pools(EXTRACT)

    def test_fold_no_names(self):
        self.assertEqual(compile_formula("1+2", self.pools, False).hex(),
                         "070300")
        # const8 range is -128..127: 200 is const16
        self.assertEqual(compile_formula("5*40", self.pools, False).hex(),
                         "08c80000")

    def test_fold_neg_and_name_blocks_fold(self):
        self.assertEqual(compile_formula("-edmn", self.pools, False).hex(),
                         "04111500")
        self.assertEqual(compile_formula("1+(lvl-1)*1",
                                         self.pools, False).hex(),
                         "070104100701110701121000")

    def test_skill_context(self):
        # quoted name -> NUMBER(skill row id); .field -> NUMBER(fourcc
        # index through the skillcalc pool); marker emits 01 <funcid>
        self.assertEqual(
            compile_formula("skill('Dodge'.blvl)", self.pools, False).hex(),
            "070d0729010300")
        self.assertEqual(
            compile_formula("skill('Skeleton Mastery'.lvl) * "
                            "skill('Skeleton Mastery'.par1)",
                            self.pools, False).hex(),
            "0745071001030745070801031200")

    def test_min_and_bare_names(self):
        self.assertEqual(
            compile_formula("min(lvl*par7,85)", self.pools, False).hex(),
            "0410040e120755010000")

    def test_sklvl_arity3(self):
        self.assertEqual(
            compile_formula("sklvl('Holy Fire'.ln56.edmx)",
                            self.pools, False).hex(),
            "076607040712010600")

    def test_ternary_colon_compiles_to_nothing(self):
        self.assertEqual(
            compile_formula("(lvl < 4) ?lvl:(2+lvl/3)",
                            self.pools, False).hex(),
            "041007040a041007020410070313101600")

    def test_unknown_name_const0_and_rand_not_a_function(self):
        self.assertEqual(
            compile_formula('"rand(par3,par4)"', self.pools, False).hex(),
            "0700040a040b00")

    def test_items_path_number_folds(self):
        self.assertEqual(compile_formula("750", self.pools, True).hex(),
                         "08ee0200")

    def test_failure_paths(self):
        self.assertIsNone(compile_formula("", self.pools, False))
        self.assertIsNone(compile_formula("  \t ", self.pools, False))

    def test_truncated_streams(self):
        # unclosed paren: flush pops the sentinel; fold stops at it
        self.assertEqual(compile_formula("(1+2", self.pools, False).hex(),
                         "070300")
        # lone '=' ends the stream; the prefix compiles truncated
        self.assertEqual(compile_formula("1=2", self.pools, False).hex(),
                         "070100")


class RealTier(unittest.TestCase):
    TABLES = {"misc": 424, "skills": 572, "skilldesc": 288}

    def setUp(self):
        if not (BINS / "skilldesc.bin").is_file() or \
                not (EXTRACT / "data__global__excel__skills.txt").is_file():
            self.skipTest("reference bins / census extract not staged")

    def test_python_matches_reference_all_cells(self):
        pools = Pools(EXTRACT)
        for table in self.TABLES:
            bad = 0
            total = 0
            first = None
            for (loc, rv, mine) in walk_cells(table, pools):
                total += 1
                if rv != mine:
                    bad += 1
                    if first is None:
                        first = (loc, rv, mine)
            self.assertEqual(bad, 0,
                             f"{table}: {bad}/{total} cells differ "
                             f"(first {first})")
            print(f"  {table}: {total}/{total} formula cells bit-exact "
                  f"vs reference cache offsets")

    def test_three_way_python_c_reference(self):
        """The cross-check row: at every formula cell, python == C ==
        reference; the full payloads agree byte-for-byte except the
        documented non-formula residuals (C_RESIDUALS)."""
        pools = Pools(EXTRACT)
        for table in self.TABLES:
            cem = CEMIT / f"{table}.bin"
            if not cem.is_file():
                self.skipTest("C emission not staged (run the C harness)")
            c = cem.read_bytes()
            ref = (BINS / f"{table}.bin").read_bytes()
            allowed = C_RESIDUALS[table]
            payload_diffs = [i for i in range(len(ref))
                             if ref[i] != c[i] and i not in allowed]
            self.assertEqual(payload_diffs, [],
                             f"{table}: unexplained C-vs-reference bytes")
            bad = []
            for (loc, rv, mine) in walk_cells(table, pools):
                cv = struct.unpack_from("<I", c, loc[2])[0]
                if not (rv == mine == cv):
                    bad.append((loc, rv, mine, cv))
            self.assertEqual(bad, [],
                             f"{table}: three-way disagreements {bad[:4]}")
            print(f"  cross-check {table}: python == C == reference at "
                  f"every formula cell; payload diffs only the "
                  f"{len(allowed)} documented residual bytes")


if __name__ == "__main__":
    unittest.main(verbosity=2)
