#!/usr/bin/env python3
"""run.py — d2-recomp differential tester: original x86 (Unicorn) vs lifted C.

    python3 tools/recomp/difftest/run.py --funcs leaf:500 --seeds 8
    python3 tools/recomp/difftest/run.py --funcs leaf:500,nonleaf:200 --seeds 8
    python3 tools/recomp/difftest/run.py --funcs 0x401000 --seeds 4 -v   # one fn
    python3 tools/recomp/difftest/run.py --funcs 0x401000 \
        --stub 0x402000=1=IsReady --seeds 4                              # pinned callee

Function selectors (comma-separated, deduplicated, order kept):
    leaf:N[@SKIP]     N smallest leaf functions (no calls / tail jumps),
                      by byte size, after skipping SKIP
    nonleaf:N[@SKIP]  same for functions that call out
    leaf:all, nonleaf:all, all
    0xADDR            one function entry
    notin:PATH        functions absent from another index.json / report.json
                      (e.g. what a seeded re-export added)
    gap               functions the gap supplement adds
    alt:all|A[+A..]   a body run from its cross-body alt entry A
    chain:all|A[+A..] each source of alt entry A with the owner body
                      lifted into the same TU
    boot:T[+T..]      functions a boot-probe import trace T executed
                      (boot.py)
    bootchain:T[+T..] each executed caller with its executed direct
                      callees lifted into the same TU

Each function is lifted alone with tools/recomp/pcodelift.py, compiled
against the runtime, and run from N seeded random states next to the
original code in Unicorn; calls out of the function are stubbed identically
on both sides (--stub ADDR=RET[=NAME] pins specific callees to a fixed
EAX return, address-keyed, so isolated non-leaf bodies verify modulo
their stubbed callees — see docs/fleet/CALLEE_STUBS.md). Outputs: console
summary, build/difftest/report.json (every function + seed),
build/difftest/report.md (failure buckets with first divergence and
responsible p-code op). See docs/reversing/DIFFTEST.md.

Record-time flag policy (docs/fleet/FLAG_POLICY.md): a traced seed pair
whose observable stream (pc sequence, GPR pre-states, stores, stub calls)
is identical on both sides and whose only differences are flag images
that are UNSATISFIABLE for the lifted record's own operand images (e.g.
`xor esi,esi` claiming ZF=0) classifies as `record-artifact` — a stale
dead-write image in the lifted recording, never a DIVERGED verdict.

Unicorn is an optional dev dependency installed into build/venv; this script
re-executes itself under build/venv/bin/python when `import unicorn` fails.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import multiprocessing as mp
import os
import shlex
import shutil
import struct
import sys
import time
import traceback
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
VENV_PY = ROOT / "build" / "venv" / "bin" / "python"

try:
    import unicorn  # noqa: F401
except ImportError:
    # (venv pythons are symlinks to the system one: guard by env, not path)
    if VENV_PY.exists() and not os.environ.get("D2R_DIFFTEST_REEXEC"):
        os.environ["D2R_DIFFTEST_REEXEC"] = "1"
        os.execv(str(VENV_PY), [str(VENV_PY), __file__] + sys.argv[1:])
    sys.exit("difftest: the Unicorn engine is required. Install it with\n"
             "  python3 -m venv build/venv && build/venv/bin/pip install "
             "unicorn capstone\n(see tools/recomp/difftest/README.md)")

sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
import boot                                                 # noqa: E402
import compare                                              # noqa: E402
import context                                              # noqa: E402
import emu                                                  # noqa: E402
import index as fnindex                                     # noqa: E402
import known                                                # noqa: E402
import lifted                                               # noqa: E402
import image as image_mod                                  # noqa: E402
from image import Image                                     # noqa: E402
from state import FLAGS, GPRS, Plausible, SeedState         # noqa: E402
from paths import destination                              # noqa: E402

try:
    import capstone
    _CS = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    _CS.detail = True
except ImportError:                                         # optional
    _CS = None

G: dict = {}            # per-run globals shared with forked workers
# oracle stops without a full reference: judged on a common prefix
BUDGET = ("limit", "pages", "unbalanced")
DEFAULT_FUNCS = "leaf:500"
CANON_PCODE = "build/ghidra/game114b_pcode.jsonl"
CANON_GAPS = "build/ghidra/game114b_gaps.jsonl"


# ---------------------------------------------------------------------------
# selection
# ---------------------------------------------------------------------------

def job_key(group: str, entry: int, start: int | None = None,
            members: tuple = ()) -> str:
    """Stable identity of one test unit across reports (gate, cache)."""
    if group == "alt":
        return f"alt:{start:#010x}"
    if group == "chain":
        return f"chain:{entry:#010x}>{start:#010x}"
    if group == "native":
        return f"native:{entry:#010x}"
    if group == "bootchain":
        return f"bootchain:{entry:#010x}>" + "+".join(f"{m:#x}" for m in members)
    return f"{entry:#010x}"


def result_key(r: dict) -> str:
    return r.get("key") or f"{r['entry']:#010x}"


def select(idx: dict, spec: str, ctx: dict | None = None) -> list[tuple]:
    """Jobs (group, entry, start, members): start/members are None/() for
    plain function tests; alt: runs `entry`'s body from alt entry `start`;
    chain: runs the source function `entry` with the body owning `start`
    lifted into the same TU (members)."""
    funcs = idx["functions"]
    by_size = sorted(((int(k), v) for k, v in funcs.items()),
                     key=lambda kv: (kv[1]["size"], kv[1]["ops"], kv[0]))
    out: list[tuple] = []
    seen: set = set()
    supp = set((ctx or {}).get("supplement_entries", []))
    alt_owner = (ctx or {}).get("alt_owner", {})
    alt_sources = (ctx or {}).get("alt_sources", {})

    def add(group: str, e: int, start=None, members=()) -> None:
        if group in ("leaf", "nonleaf", "all") and e in supp:
            group = "gap"
        k = job_key(group, e, start, members)
        if k not in seen:
            seen.add(k)
            out.append((group, e, start, tuple(members)))

    def need_ctx(tok):
        if ctx is None:
            raise SystemExit(f"{tok}: needs the whole-module context "
                             "(drop --no-context)")

    for tok in [t.strip() for t in spec.split(",") if t.strip()]:
        if tok.startswith(("alt:", "chain:")):
            need_ctx(tok)
            kind, what = tok.split(":", 1)
            alts = (sorted(alt_owner) if what == "all"
                    else [int(x, 0) for x in what.split("+")])
            for a in alts:
                if a not in alt_owner:
                    raise SystemExit(f"{tok}: {a:#x} is not an alt entry")
                o = alt_owner[a]
                if str(o) not in funcs:
                    continue
                if kind == "alt":
                    add("alt", o, a)
                    continue
                for _k, _pc, src in alt_sources.get(a, []):
                    if src != o and str(src) in funcs:
                        add("chain", src, a, (o,))
            continue
        if tok.startswith(("boot:", "bootchain:")):
            # functions the boot probe executed (boot.py: import-trace
            # return addresses, plus stack= frames when the trace has them)
            kind, what = tok.split(":", 1)
            ex = boot.executed(idx, what.split("+"))
            hot = sorted(ex["functions"], key=lambda e: -ex["functions"][e])
            if kind == "boot":
                for e in hot:
                    add("boot", e)
                continue
            # executed call edges; without stack data, the executed
            # function's static direct callees that also executed
            callees: dict[int, set] = {}
            if ex["has_stack"]:
                for a, b in ex["edges"]:
                    callees.setdefault(a, set()).add(b)
            else:
                for e in hot:
                    c = {x for x in funcs[str(e)].get("calls", [])
                         if x in ex["functions"] and x != e}
                    if c:
                        callees[e] = c
            for e in hot:
                if callees.get(e):
                    add("bootchain", e, None, tuple(sorted(callees[e])))
            continue
        if tok in ("gap:all", "gap"):
            for e, _ in by_size:
                if e in supp:
                    add("gap", e)
            continue
        if tok.startswith("notin:"):
            # functions absent from another dump's index / a report: e.g.
            # what a seeded re-export added over the stock function set
            other = json.loads(Path(tok[6:]).read_text())["functions"]
            known_e = ({int(k) for k in other} if isinstance(other, dict)
                       else {r["entry"] for r in other})
            for e, _ in by_size:
                if e not in known_e:
                    add("new", e)
            continue
        if tok == "all":
            for e, _ in by_size:
                add("all", e)
            continue
        if ":" in tok:
            kind, cnt = tok.split(":", 1)
            skip = 0
            if "@" in cnt:
                cnt, s = cnt.split("@", 1)
                skip = int(s)
            if kind not in ("leaf", "nonleaf"):
                raise SystemExit(f"bad selector {tok!r}")
            pool = [e for e, r in by_size if r["leaf"] == (kind == "leaf")]
            pool = pool[skip:] if cnt == "all" else pool[skip:skip + int(cnt)]
            for e in pool:
                add(kind, e)
            continue
        e = int(tok, 0)
        if str(e) not in funcs:
            raise SystemExit(f"{tok}: not a function entry in the dump")
        add("leaf" if funcs[str(e)]["leaf"] else "nonleaf", e)
    return out


# ---------------------------------------------------------------------------
# worker
# ---------------------------------------------------------------------------

def disasm(pc: int) -> str:
    """x86 mnemonic at pc (local triage/bucketing only; never written to
    tracked files)."""
    if _CS is None:
        return ""
    code = G["image"].read(pc, 16)
    for i in _CS.disasm(code, pc):
        if i.mnemonic in compare.SHIFT_ROTATE and i.operands:
            count = i.operands[-1]
            value = (count.imm if count.type == capstone.x86.X86_OP_IMM else
                     i.reg_name(count.reg) if count.type == capstone.x86.X86_OP_REG
                     else None)
            if isinstance(value, str) and value != "cl":
                value = None
            return compare.Mnemonic(i.mnemonic, value, 8 * i.operands[0].size)
        return i.mnemonic
    return "?"


# ---------------------------------------------------------------------------
# record-time flag self-consistency (docs/fleet/FLAG_POLICY.md)
# ---------------------------------------------------------------------------
# A trace record is (pc, (regs8, flags7)): the PRE-state of one instruction.
# The flag image in record i is therefore the RESULT of the instruction
# before it (record i-1's pc), and record i's GPR image carries that
# instruction's architectural writes. Both sides record at the same hook
# (emu.py on_trace / harness.c dt_step), but the lifter elides
# architecturally DEAD flag writes (LIFTER.md §11): the lifted flag slots
# then hold a stale image that can be UNSATISFIABLE for the producing
# instruction's own operand images (e.g. `xor esi,esi` claiming ZF=0, or
# `sub esp,0x14` claiming CF=1/ZF=1/OF=1 — ZF=1 implies CF=OF=0). Such a
# record is a recording artifact, not a semantic divergence.

_FLAG_CMP = tuple((j, n) for j, (n, _, _) in enumerate(FLAGS) if n != "AF")


def flag_spec(pc: int):
    """Plain-data operand shape of the instruction at `pc` for
    flag_image_check: (mnem, width, dst, src, count). Operands are
    ("reg", GPRS-index) / ("imm", value) / ("mem", GPRS-base-index,
    disp) / None; a register shift count is ("cl", None). Only full
    32-bit destinations are covered — sub-register forms return None
    (uncovered), as does every decode without capstone: the policy is
    inert, never wrong. Memory forms decode only as base-register +
    displacement (no index/scale); their VALUE is resolved from the
    oracle page snapshot by flag_image_check (refresh-48)."""
    if _CS is None:
        return None
    for i in _CS.disasm(G["image"].read(pc, 16), pc):
        ops = i.operands
        if not ops:
            return None

        def which(o):
            if o.type == capstone.x86.X86_OP_REG:
                name = i.reg_name(o.reg)        # capstone spells it lowercase
                if name == "cl":
                    return ("cl", None)         # shift-count register form
                u = name.upper()
                return ("reg", GPRS.index(u)) if u in GPRS else None
            if o.type == capstone.x86.X86_OP_IMM:
                return ("imm", o.imm)
            if o.type == capstone.x86.X86_OP_MEM and not o.mem.index:
                name = i.reg_name(o.mem.base) if o.mem.base else ""
                u = name.upper()
                if u in GPRS:
                    return ("mem", GPRS.index(u), o.mem.disp)
            return None

        dst = which(ops[0])
        if dst is None or (dst[0] in ("reg", "mem")
                           and 8 * ops[0].size != 32):
            return None
        if i.mnemonic in compare.SHIFT_ROTATE:
            # shift-by-1 encodes no count operand at all
            count = which(ops[-1]) if len(ops) > 1 else ("imm", 1)
        else:
            count = None
        return (i.mnemonic, 8 * ops[0].size, dst, which(ops[1])
                if len(ops) > 1 else None, count)
    return None


def _pf(v: int) -> int:
    """PF: 1 when the low byte has even parity."""
    return 1 - (bin(v & 0xFF).count("1") & 1)


def _szf(res: int, width: int) -> dict:
    """ZF/SF/PF are pure functions of the result."""
    return {"PF": _pf(res), "ZF": 1 if res == 0 else 0,
            "SF": (res >> (width - 1)) & 1}


def flag_image_check(mnem: str, width: int, dst, src, count,
                     pre: dict, post: dict, flags: dict,
                     pages: dict | None = None,
                     mem_operand: int | None = None) -> tuple:
    """Is `flags` — the CF/PF/ZF/SF/OF image a record claims the
    instruction produced — satisfiable for the record's OWN operand
    images? (mnem, width, dst, src, count) as flag_spec returns them;
    pre/post are the 8-GPR images before/after the producing
    instruction. Conservative and one-sided: every covered class is an
    ISA theorem, everything else is "uncovered" (no claim). Returns
    (verdict, reason) with verdict "sat" | "unsat" | "uncovered".
    `pages` (the oracle record's lazily-mapped page snapshot, when the
    caller has it) enables the memory-form cmp/sub/add class: the
    operand dword is read from the pages — sound because the record's
    write log has no covering write BEFORE the producer (verified
    per-row by the w82-memform repro), so the snapshot equals the
    divergence-time value; the producer's own result write is compared
    byte-level by the main memory comparator."""
    m = (1 << width) - 1
    want = None
    if dst is not None and dst == src and mnem in ("xor", "sub", "cmp"):
        # r,r with itself: the result is forced to zero on ANY input
        want = {"CF": 0, "PF": 1, "ZF": 1, "SF": 0, "OF": 0}
    elif mnem in ("and", "or", "xor", "test") and dst is not None \
            and dst[0] != "mem" and src is not None \
            and src[0] != "mem":
        a = pre[GPRS[dst[1]]] & m
        b = (src[1] if src[0] == "imm" else pre[GPRS[src[1]]]) & m
        res = (a & b if mnem in ("and", "test")
               else a | b if mnem == "or" else a ^ b)
        if mnem != "test" and (post[GPRS[dst[1]]] & m) != res:
            return "uncovered", "the record does not witness the result"
        want = {"CF": 0, "OF": 0, **_szf(res, width)}
    elif mnem in ("sub", "add", "cmp") and dst is not None \
            and src is not None and pages is not None \
            and "mem" in (dst[0], src[0]):
        # ANY memory-operand sub/add/cmp — dst-mem vs imm (refresh-49/72)
        # or the reverse orientations: reg-dst vs mem-src (the widen5
        # 0x6fb86e4b class) and mem-dst vs reg-src. The memory dword's
        # VALUE witnesses from the oracle page snapshot — the same
        # soundness throughout (no covering write BEFORE the producer;
        # the producer's own result write is compared byte-level by the
        # main memory comparator). The result witnesses in the
        # destination GPR for register destinations; memory destinations
        # have no GPR witness (the write comparator owns the bytes).
        if dst[0] == "mem":
            base = pre[GPRS[dst[1]]] & m
            addr = (base + dst[2]) & 0xFFFFFFFF
            if src[0] == "imm":
                b = src[1] & m
            elif src[0] == "reg":
                b = pre[GPRS[src[1]]] & m
            else:
                return "uncovered", "mem-mem operands"
        else:
            base = pre[GPRS[src[1]]] & m
            addr = (base + src[2]) & 0xFFFFFFFF
            b = pre[GPRS[dst[1]]] & m
        if mem_operand is not None:
            # the operand value witnesses from the record's write log —
            # the latest covering write before the producer (resolved by
            # the caller; authoritative over the page snapshot, which
            # may hold pre-write content for in-window-written operands)
            a = mem_operand & m
        else:
            page = pages.get(addr & ~0xFFF)
            if page is None or (addr & 0xFFF) + width // 8 > len(page):
                return "uncovered", "memory operand: page not mapped"
            a = int.from_bytes(
                page[(addr & 0xFFF):(addr & 0xFFF) + width // 8],
                "little")
        # orientation: for reg-dst the REGISTER is the minuend/first
        # addend (sub ecx,[mem] = ecx - mem); for mem-dst the memory
        # value is (sub [mem],imm = mem - imm). add is commutative.
        x, y = (b, a) if dst[0] == "reg" else (a, b)
        if mnem == "add":
            full = x + y
            res = full & m
            want = {"CF": 1 if full > m else 0,
                    "OF": (~(x ^ y) & (x ^ res)) >> (width - 1) & 1,
                    **_szf(res, width)}
        else:
            res = (x - y) & m
            want = {"CF": 1 if x < y else 0,
                    "OF": ((x ^ y) & (x ^ res)) >> (width - 1) & 1,
                    **_szf(res, width)}
        if dst[0] == "reg" and mnem != "cmp":
            if (post[GPRS[dst[1]]] & m) != res:
                return "uncovered", "the record does not witness the result"
    elif mnem in ("sub", "add", "cmp") and dst is not None \
            and dst[0] != "mem" and src is not None \
            and src[0] != "mem":
        # register-form: both operands are pre-images (reg/reg needs no
        # page snapshot; a mem-src operand is owned by the unified
        # memory branch above — never silently misread here)
        a = pre[GPRS[dst[1]]] & m
        b = (src[1] if src[0] == "imm" else pre[GPRS[src[1]]]) & m
        res = (a - b) & m
        if mnem == "sub" and (post[GPRS[dst[1]]] & m) != res:
            return "uncovered", "the record does not witness the result"
        want = {"CF": 1 if a < b else 0,
                "OF": ((a ^ b) & (a ^ res)) >> (width - 1) & 1,
                **_szf(res, width)}
    elif mnem == "add" and dst is not None and dst[0] != "mem" \
            and src is not None and src[0] != "mem":
        a = pre[GPRS[dst[1]]] & m
        b = (src[1] if src[0] == "imm" else pre[GPRS[src[1]]]) & m
        res = (a + b) & m
        if (post[GPRS[dst[1]]] & m) != res:
            return "uncovered", "the record does not witness the result"
        want = {"CF": 1 if res < a else 0,
                "OF": (~(a ^ b) & (a ^ res)) >> (width - 1) & 1,
                **_szf(res, width)}
    elif mnem in ("dec", "inc", "neg") and dst is not None:
        # Unary arithmetic. SDM: dec/inc leave CF UNCHANGED, so `want`
        # deliberately omits CF — the lifted record's CF slot is a stale
        # dead-write image (LIFTER.md §11), and reusing sub's CF theorem
        # here would call every such record UNSAT. neg does define CF
        # (0 only for operand 0). OF: inc wraps only from the signed
        # max, dec/neg only from the signed min.
        a = pre[GPRS[dst[1]]] & m
        res = ((a + 1) if mnem == "inc"
               else (a - 1) if mnem == "dec" else (-a)) & m
        if (post[GPRS[dst[1]]] & m) != res:
            return "uncovered", "the record does not witness the result"
        want = {**_szf(res, width)}
        if mnem == "inc":
            want["OF"] = 1 if a == (1 << (width - 1)) - 1 else 0
        else:                                   # dec / neg
            want["OF"] = 1 if a == 1 << (width - 1) else 0
        if mnem == "neg":
            want["CF"] = 1 if a != 0 else 0
    elif mnem in ("shl", "sal", "shr", "sar") and dst is not None \
            and count is not None:
        # x86 masks the count to 5 bits; count 0 changes no flag
        c = (count[1] if count[0] == "imm"
             else pre[GPRS[1]]) & 0xFF & 31
        if c == 0:
            return "uncovered", "count 0 leaves every flag unchanged"
        if c > width:
            return "uncovered", f"count {c} exceeds the {width}-bit width"
        a = pre[GPRS[dst[1]]] & m
        res = post[GPRS[dst[1]]] & m
        if mnem in ("shl", "sal"):
            expect, cf = (a << c) & m, (a >> (width - c)) & 1
            of = (((res >> (width - 1)) & 1) ^ cf) if c == 1 else None
        elif mnem == "shr":
            expect, cf = a >> c, (a >> (c - 1)) & 1
            of = (a >> (width - 1)) & 1 if c == 1 else None
        else:                                   # sar: sign-fill
            s = a - ((a >> (width - 1) & 1) << width)
            expect, cf = (s >> c) & m, (a >> (c - 1)) & 1
            of = 0 if c == 1 else None
        if res != expect:
            return "uncovered", "the record does not witness the shift"
        want = {**_szf(res, width), "CF": cf}
        if of is not None:
            want["OF"] = of                     # OF is defined only at c==1
    if want is None:
        return "uncovered", f"{mnem}: flag semantics not covered"
    bad = [f"{n}: image requires {want[n]}, record claims {flags.get(n)}"
           for n in sorted(want) if flags.get(n) != want[n]]
    if bad:
        return "unsat", "; ".join(bad)
    return "sat", f"{mnem} image consistent with its own operand images"


def flag_artifact(er, lr, spec) -> dict | None:
    """Record-time flag self-consistency for one traced seed pair.

    Returns an artifact record when the observable stream — the pc
    sequence, every GPR pre-state, every memory write, every stub call —
    is IDENTICAL on both sides and the FIRST differing arithmetic-flag
    record image (the divergence the prefix/classify verdict turns on)
    is UNSAT for the lifted record's own operand images while the oracle
    record is SAT: a stale dead-write image in the lifted recording
    (LIFTER.md §11), provably not a semantic divergence. Every later
    flag-image difference of a stream-identical prefix is necessarily
    unconsumed — a consumed stale flag would have to surface as a pc,
    register, write or call difference, and there is none. None for any
    observable difference (a register, control, write or call difference
    stays a plain fail), an uncovered producer at the first divergence
    (no decoder / memory form / unknown class), an image difference at
    index 0 (the seeds, not an instruction), or an oracle record that
    also fails the check (validator-guard)."""
    et, lt = er.trace, lr.trace
    if not et or len(et) != len(lt):
        return None
    if len(er.writes) != len(lr.writes) or len(er.calls) != len(lr.calls):
        return None
    if any(a != b for a, b in zip(er.writes, lr.writes)) or \
            any(a != b for a, b in zip(er.calls, lr.calls)):
        return None
    first = None
    for i, ((epc, (eg, ef)), (lpc, (lg, lf))) in enumerate(zip(et, lt)):
        if epc != lpc or eg != lg:
            return None                 # observable difference: not this class
        if first is None and any(ef[j] != lf[j] for j, _n in _FLAG_CMP):
            if i == 0:
                return None             # the seeds differ: not instruction-made
            first = i
    if first is None:
        return None
    sp = spec(et[first - 1][0]) if spec else None
    if sp is None:
        return None                     # uncovered producer: no claim
    mnem, width, dst, src, count = sp
    pre = dict(zip(GPRS, et[first - 1][1][0]))
    post = dict(zip(GPRS, et[first][1][0]))
    opages = getattr(er, "pages", None)
    ev, _ = flag_image_check(mnem, width, dst, src, count, pre, post,
                             {n: et[first][1][1][j] for j, n in _FLAG_CMP},
                             pages=opages)
    lv, lw = flag_image_check(mnem, width, dst, src, count, pre, post,
                              {n: lt[first][1][1][j] for j, n in _FLAG_CMP},
                              pages=opages)
    if lv != "unsat" or ev != "sat":
        return None                     # conservative: both must classify
    return {"producer": et[first - 1][0], "mnemonic": mnem, "index": first,
            "why": f"lifted flag record after {et[first - 1][0]:#010x} "
                   f"({mnem}) is UNSAT for its own operand images: {lw}"}


def _artifact_outcome(art: dict) -> tuple:
    """Seed outcome for a proven record artifact: its own verdict, never
    DIVERGED and never merged into the verified counts."""
    return ("record-artifact",
            f"{art['why']}; the pc/register/write/call stream is identical "
            f"on both sides, so the divergence is a stale dead-write image, "
            f"not lifted semantics (docs/fleet/FLAG_POLICY.md)")


# seed/function outcome ranks: compare.RANK plus record-artifact — a proven
# UNSAT record stays VISIBLE as its own verdict (never folded away by
# passing seeds, never counted as VERIFIED-*), ranked between pass and
# untriaged-liveness.
RANK = dict(compare.RANK, **{"record-artifact": 2.5})


def load_cases(path: str) -> list[dict]:
    """--cases JSON: {"cases": [{"regs": {"ECX": 0x...}, "flags": {"CF": 1},
    "args": [dword, ...], "mem": {"0xVA": "hex bytes"}}, ...]}. Seed i
    runs case i % n on top of its random state: `args` are the dwords at
    [ESP+4], [ESP+8], ... (above the return address), `mem` bytes overlay
    the deterministic page contents (both sides see the same pages)."""
    doc = json.loads(Path(path).read_text())
    cases = doc["cases"] if isinstance(doc, dict) else doc
    if not cases:
        raise SystemExit(f"{path}: no cases")
    return cases


def parse_callee_contracts(specs: list[str]) -> dict[int, tuple[int, int | None]]:
    """Explicit ret-imm16 cleanup and optional exact signed-int32 x87 push.

    Constants model test returns, not the real callee computation. They do
    not replace integer pin/ring policy; noreturn/native bodies retain priority.
    """
    contracts = {}
    for spec in specs:
        parts = spec.split("=")
        try:
            if len(parts) not in (2, 3):
                raise ValueError("wants ADDR=CLEANUP[=X87_INT]")
            addr, cleanup = (int(v, 0) for v in parts[:2])
            value = int(parts[2], 0) if len(parts) == 3 else None
            if not 0 <= addr <= 0xffffffff or not 0 <= cleanup <= 0xffff:
                raise ValueError("address/cleanup out of range")
            if value is not None and not -(1 << 31) <= value < (1 << 31):
                raise ValueError("x87 constant must be signed int32")
            if addr in contracts:
                raise ValueError("duplicate callee contract")
        except ValueError as exc:
            raise ValueError(f"--callee-contract {spec!r}: {exc}") from None
        contracts[addr] = (cleanup, value)
    return contracts


def append_callee_contracts(path, contracts):
    """D2DX follows the existing D2DP trailer; fixed-width LE records."""
    if not contracts:
        return
    with open(path, "ab") as f:
        f.write(b"D2DX" + struct.pack("<I", len(contracts)))
        for addr, (cleanup, value) in sorted(contracts.items()):
            f.write(struct.pack("<IIII", addr, cleanup, int(value is not None),
                                (value or 0) & 0xffffffff))


def parse_image_patches(specs: list[str]) -> list[tuple[int, str]]:
    """--image-patch VA=HEXBYTES (repeatable) -> [(va, hex)]. The bytes are
    applied to the one image both sides start from (the oracle maps its
    segments, the harness replays image.bin), so a run can set data a
    start-up routine would have written — e.g. a CRT's CPU-feature flags
    before a dispatcher takes its SSE path. Raises ValueError with a
    CLI-grade message on a bad spec."""
    patches: list[tuple[int, str]] = []
    for spec in specs:
        va_s, sep, hx = spec.partition("=")
        try:
            va, data = int(va_s, 0), bytes.fromhex(hx)
        except ValueError as exc:
            raise ValueError(f"--image-patch {spec!r}: {exc}") from None
        if not sep or not 0 <= va <= 0xFFFFFFFF or not data:
            raise ValueError(f"--image-patch {spec!r}: wants VA=HEXBYTES "
                             "(at least one byte)")
        if va + len(data) - 1 > 0xFFFFFFFF:
            raise ValueError(f"--image-patch {spec!r}: runs past 4 GiB")
        patches.append((va, data.hex()))
    return patches


def apply_image_patches(image, patches: list[tuple[int, str]]) -> None:
    """Write the parsed patches into `image` (both sides read it)."""
    for va, hx in patches:
        data = bytes.fromhex(hx)
        first, last = image.find(va), image.find(va + len(data) - 1)
        if first is None or last is None or first[0] != last[0]:
            raise ValueError(f"--image-patch {va:#x}={hx}: not inside one "
                             "segment of the image")
        image.write(va, data)


def parse_stubs(specs: list[str]) -> tuple[dict[int, int], dict[int, str]]:
    """--stub ADDR=RET[=NAME] (repeatable) -> ({addr: ret}, {addr: name}).
    A pinned callee returns RET in EAX (ECX = EDX = 0) on BOTH sides and
    consumes no stub-triple index; the call is logged like any stub call.
    Raises ValueError with a CLI-grade message on a bad spec."""
    pins: dict[int, int] = {}
    names: dict[int, str] = {}
    for spec in specs:
        parts = spec.split("=")
        if not 2 <= len(parts) <= 3 or not parts[0] or not parts[1]:
            raise ValueError(
                f"--stub {spec!r}: wants ADDR=RET[=NAME] (hex/decimal)")
        try:
            addr, ret = int(parts[0], 0), int(parts[1], 0)
        except ValueError as exc:
            raise ValueError(f"--stub {spec!r}: {exc}") from None
        for what, v in (("ADDR", addr), ("RET", ret)):
            if not 0 <= v <= 0xFFFFFFFF:
                raise ValueError(f"--stub {spec!r}: {what} out of 32-bit range")
        if addr in pins:
            raise ValueError(f"--stub {spec!r}: {addr:#010x} pinned twice")
        pins[addr] = ret
        if len(parts) == 3:
            names[addr] = parts[2]
    return pins, names


def apply_case(st: SeedState, case: dict, image) -> None:
    import struct
    from state import FLAGS as _FLAGS, GPRS as _GPRS, STACK_TOP
    for n, v in (case.get("regs") or {}).items():
        if n not in _GPRS or n == "ESP":
            raise SystemExit(f"case: bad register {n!r} (ESP is fixed)")
        st.regs[n] = int(v, 0) if isinstance(v, str) else int(v)
    for n, v in (case.get("flags") or {}).items():
        if n not in {f for f, _, _ in _FLAGS} or n == "DF":
            raise SystemExit(f"case: bad flag {n!r}")
        st.flags[n] = int(v) & 1
    for i, v in enumerate(case.get("args") or []):
        v = int(v, 0) if isinstance(v, str) else int(v)
        st.overrides[STACK_TOP + 4 + 4 * i] = struct.pack("<I", v & 0xFFFFFFFF)
    for va, hx in (case.get("mem") or {}).items():
        va = int(va, 0) if isinstance(va, str) else int(va)
        data = bytes.fromhex(hx)
        if image.find(va) or image.find(va + max(len(data), 1) - 1):
            raise SystemExit(f"case: mem {va:#x} lies in the PE image "
                             "(only lazily mapped pages can be seeded)")
        st.overrides[va] = data


def read_fn(idx: dict, entry: int) -> tuple[dict, dict]:
    rec = dict(idx["functions"][str(entry)])
    rec["entry"] = entry
    return rec, fnindex.read_function(rec.get("jsonl", idx["jsonl"]), rec)


def cache_key(c_text: str, ops: list[dict], start: int) -> str:
    """Everything a function result depends on besides the lifted C text:
    the runtime/harness/oracle sources (G["static_key"]: snapshot runtime,
    difftest sources, image, settings) and the oracle-side body."""
    h = hashlib.sha256()
    h.update(G["static_key"].encode())
    h.update(f"{start}".encode())
    h.update(c_text.encode())
    h.update(json.dumps(ops, sort_keys=True, separators=(",", ":")).encode())
    return h.hexdigest()


def cache_path(k: str) -> Path:
    return Path(G["args"].cache_dir) / k[:2] / f"{k}.json"


def test_function(job: tuple) -> dict:
    group, entry, start, members = (tuple(job) + (None, ()))[:4]
    args = G["args"]
    idx = G["index"]
    rec, func = None, None
    out = {"entry": entry, "name": "?", "group": group, "size": 0, "ops": 0,
           "insns": 0, "key": job_key(group, entry, start, members),
           "seeds": {}, "verdict": None}
    work = Path(args.workdir) / "fn" / out["key"].replace(":", "_").replace(">", "_")
    t0 = time.time()
    try:
        rec, func = read_fn(idx, entry)
        out.update(name=rec["name"], size=rec["size"], ops=rec["ops"],
                   insns=rec["insns"], has_float=rec["has_float"],
                   has_callother=rec["has_callother"])
        member_funcs = [read_fn(idx, m)[1] for m in members]
        all_ops = list(func["ops"])
        for mf in member_funcs:
            all_ops += mf["ops"]
        if start is not None:
            out["start"] = start
            out["members"] = list(members)
            rec = dict(rec, entry=start, ret_n=None)
        try:
            if group == "native":
                c_text, info = lifted.native_tu(args.native, entry), {}
            else:
                c_text, info = lifted.lift(func, set(), args.mutate,
                                           G["image"].read, context=G["ctx"],
                                           start=start, members=member_funcs,
                                           binary=Path(args.pe).name,
                                           image_base=G["image"].base)
            if G.get("post_lift"):
                c_text = G["post_lift"](c_text, entry)
        except Exception as exc:                            # noqa: BLE001
            out["verdict"] = "lift-error"
            out["error"] = f"{type(exc).__name__}: {exc}"
            out["traceback"] = traceback.format_exc()[-2000:]
            return out
        out["lift"] = info
        if args.mutate and args.only_mutated and not info.get("mutant_hits"):
            out["verdict"] = "skipped"
            return out
        ck = None
        if args.cache_dir and not args.mutate:
            ck = cache_key(c_text, all_ops, start or entry)
            try:
                hit = json.loads(cache_path(ck).read_text())
                hit["seeds"] = {int(k): v for k, v in hit["seeds"].items()}
                out.update({k: v for k, v in hit.items()
                            if k not in ("secs",)})
                out["cached"] = True
                out["dt"] = known.classify(out, all_ops)
                return out
            except (OSError, ValueError, KeyError):
                pass
        ok, err, exe = lifted.compile_function(c_text, work, G["objs"],
                                               args.opt)
        if not ok:
            out["verdict"] = "compile-error"
            out["error"] = err
            return out
        own = ({o["pc"] for o in func["ops"]}
               if member_funcs and start is None else None)
        func = dict(func, ops=all_ops)

        oracle = emu.Oracle(G["image"], rec, func["ops"], args.insn_limit,
                            start=start, own_pcs=own, stubs=G["stubs"],
                            contracts=G["callee_contracts"])
        plaus = G["plaus"]
        states, eres, cases = {}, {}, []
        for s in range(args.seed_base, args.seed_base + args.seeds):
            st = SeedState(entry, s, plaus)
            if G.get("cases"):
                apply_case(st, G["cases"][(s - args.seed_base)
                                          % len(G["cases"])], G["image"])
            er = oracle.run(st)
            states[s], eres[s] = st, er
            if er.status in BUDGET or er.status.startswith("uc:"):
                continue                       # no reference: don't run
            cases.append((st, er.pages, False))
        if G["stubs"]:
            hits: Counter = Counter()
            for er in eres.values():
                hits.update(t for t, _e, _r in er.calls if t in G["stubs"])
            out["stub_hits"] = {f"{a:#x}": n for a, n in sorted(hits.items())}
        covered = set()
        for er in eres.values():
            covered |= er.covered
        out["coverage"] = round(len(covered) / max(len(oracle.pcs), 1), 3)
        out["seeds_returned"] = sum(er.status in ("ok", "noreturn")
                                    for er in eres.values())
        lres = {}
        if cases:
            cpath = work / "cases.bin"
            lifted.write_cases(cpath, oracle.entry, oracle.pcs, args.insn_limit, cases,
                               oracle.noret_next)
            lres, herr = lifted.run_harness(exe, G["image_bin"], G["stubs_bin"],
                                            cpath, args.timeout)
            if herr:
                out["harness_stderr"] = herr[-500:]
        seed_out = {}
        for s in sorted(eres):
            seed_out[s] = compare.classify(eres[s], lres.get(s),
                                           **G.get("cmp", {}))
        # trace triage for diverging seeds: names the first divergent
        # instruction + p-code op, and clears seeds whose only differences
        # are architecturally undefined (imul flags, multi-bit shift OF ...)
        triages = {}
        artifacts = {}
        repleaks = {}
        for s in [s for s in sorted(eres) if seed_out[s][0] in ("fail", "flags")
                  ][:args.max_traces]:
            ert = oracle.run(states[s], trace=True)
            tpath = work / f"trace{s}.bin"
            lifted.write_cases(tpath, oracle.entry, oracle.pcs, args.insn_limit,
                               [(states[s], ert.pages, True)],
                               oracle.noret_next)
            lt, _ = lifted.run_harness(exe, G["image_bin"], G["stubs_bin"],
                                       tpath, args.timeout)
            if s not in lt:
                continue
            tri = compare.first_divergence(ert, lt[s], func["ops"], disasm)
            if tri.get("pc") is not None:
                tri["mnemonic"] = disasm(tri["pc"])
            triages[s] = tri
            if tri.get("undef_only"):
                seed_out[s] = ("pass", "only architecturally undefined "
                               "results differ: " + seed_out[s][1])
            elif seed_out[s][0] in ("fail", "flags"):
                art = flag_artifact(ert, lt[s], flag_spec)
                if art is not None:
                    seed_out[s] = _artifact_outcome(art)
                    artifacts[s] = art
                elif args.oracle_repleak == "verified":
                    ok, rl, why = compare.repleak_witness(
                        ert.trace, lt[s].trace, tri, G["image"].read)
                    if ok:
                        seed_out[s] = (
                            "pass-oracle-repleak",
                            why + "; downstream image differences are "
                            "that one branch flip's fallout")
                        repleaks[s] = rl
        # budget-limited seeds: check a common prefix instead (pass-prefix)
        for s in [s for s in sorted(eres)
                  if eres[s].status in BUDGET]:
            ert = oracle.run(states[s], trace=True, limit=args.prefix)
            if ert.status not in BUDGET or not ert.trace:
                continue
            tpath = work / f"prefix{s}.bin"
            lifted.write_cases(tpath, oracle.entry, oracle.pcs, len(ert.trace),
                               [(states[s], ert.pages, True)],
                               oracle.noret_next)
            lt, _ = lifted.run_harness(exe, G["image_bin"], G["stubs_bin"],
                                       tpath, args.timeout)
            if s not in lt:
                continue
            oc, why, tri = compare.prefix_check(
                ert, lt[s], func["ops"], disasm,
                flag_spec_fn=flag_spec,
                flag_image_check_fn=flag_image_check,
                pages=getattr(ert, "pages", None))
            seed_out[s] = (oc, why)
            if oc == "fail":
                art = flag_artifact(ert, lt[s], flag_spec)
                if art is not None:
                    seed_out[s] = _artifact_outcome(art)
                    artifacts[s] = art
            if tri is not None:
                if tri.get("pc") is not None:
                    tri["mnemonic"] = disasm(tri["pc"])
                triages[s] = tri
        outcomes = Counter()
        first_bad = None
        for s in sorted(eres):
            oc, why = seed_out[s]
            outcomes[oc] += 1
            out["seeds"][s] = {"outcome": oc, "why": why,
                               "emu": eres[s].status,
                               "lifted": lres[s].status if s in lres else None,
                               **({"repleak": repleaks[s]}
                                  if s in repleaks else {})}
            if oc in ("fail", "flags") and (
                    first_bad is None
                    or RANK[oc] > RANK[seed_out[first_bad][0]]
                    or (s in triages and first_bad not in triages)):
                first_bad = s
        verdict = "inconclusive"
        for oc in outcomes:
            if RANK[oc] > RANK[verdict]:
                verdict = oc
        out["verdict"] = verdict
        out["outcomes"] = dict(outcomes)
        if verdict == "lift-trap":
            out["first"] = next(v["why"] for v in out["seeds"].values()
                                if v["outcome"] == "lift-trap")
        if first_bad is not None:
            out["first"] = seed_out[first_bad][1]
            out["first_seed"] = first_bad
            if first_bad in triages:
                out["triage"] = triages[first_bad]
        out["noreturn_seeds"] = sum(er.status == "noreturn"
                                    for er in eres.values())
        out["dt"] = known.classify(out, func["ops"])
        if out["verdict"] == "record-artifact":
            out["dt"] = ""          # classified artifact, not a DT/HL cause
        if artifacts:
            out["artifacts"] = artifacts
        if ck is not None and out["verdict"] in VERDICTS:
            cp = cache_path(ck)
            cp.parent.mkdir(parents=True, exist_ok=True)
            tmp = cp.with_suffix(f".{os.getpid()}.tmp")
            tmp.write_text(json.dumps(out, default=str))
            os.replace(tmp, cp)
    except Exception as exc:                                # noqa: BLE001
        out["verdict"] = "driver-error"
        out["error"] = f"{type(exc).__name__}: {exc}"
        out["traceback"] = traceback.format_exc()[-2000:]
    finally:
        out["secs"] = round(time.time() - t0, 3)
        if out.get("verdict") == "pass" and not args.keep:
            shutil.rmtree(work, ignore_errors=True)
    return out


# ---------------------------------------------------------------------------
# reporting
# ---------------------------------------------------------------------------

FAILING = ["fail", "flags", "lift-trap", "lift-error", "compile-error",
           "driver-error"]
VERDICTS = ["pass", "pass-prefix", "record-artifact", "untriaged-liveness",
            "fail", "flags", "lift-trap", "lift-error", "compile-error",
            "inconclusive", "driver-error", "skipped"]


def bucket_key(r: dict) -> str:
    tri = r.get("triage") or {}
    if r["verdict"] in ("lift-error", "compile-error", "driver-error"):
        return f"{r['verdict']}: {(r.get('error') or '').splitlines()[0][:90]}"
    if r["verdict"] == "lift-trap":
        why = r.get("first", "")
        return "lift-trap: " + why.split(" @ ")[0][:90]
    if not tri or tri.get("pc") is None:
        return f"{r['verdict']}: (no trace divergence) {r.get('first', '')[:60]}"
    what = ",".join(sorted(set(tri.get("what") or []))) or "?"
    ops = ",".join(tri.get("ops", {}).get("suspect_ops", [])) or "?"
    return f"{r['verdict']}: {tri.get('mnemonic', '?')} -> {what} [{ops}]"


def write_reports(results: list[dict], args, meta: dict) -> None:
    wd = destination(args.workdir)
    json_path, md_path = (destination(wd / name)
                          for name in ("report.json", "report.md"))
    json_path.write_text(json.dumps(
        {"meta": meta, "functions": results}, indent=1, default=str) + "\n")
    groups = defaultdict(Counter)
    for r in results:
        groups[r["group"]][r["verdict"]] += 1
        groups["TOTAL"][r["verdict"]] += 1
    buckets = defaultdict(list)
    for r in results:
        if r["verdict"] not in ("pass", "pass-prefix", "record-artifact",
                                "inconclusive", "skipped"):
            buckets[bucket_key(r)].append(r)
    lines = ["# difftest report", "",
             f"- lifter/runtime hash: `{meta['lifter_hash']}`",
             f"- seeds per function: {args.seeds} (base {args.seed_base}), "
             f"insn limit {args.insn_limit}, cc opt {args.opt}",
             f"- functions: {len(results)}  wall: {meta['wall_secs']} s",
             f"- {coverage_line(results)}", "",
             "| group | " + " | ".join(VERDICTS) + " |",
             "|---|" + "---|" * len(VERDICTS)]
    for g in sorted(groups, key=lambda g: (g == "TOTAL", g)):
        lines.append(f"| {g} | " + " | ".join(str(groups[g][v])
                                              for v in VERDICTS) + " |")
    causes = defaultdict(list)
    for r in results:
        if r.get("dt"):
            causes[r["dt"]].append(r)
    lines += ["", "## root causes (docs/reversing/DIFFTEST.md)", "",
              "| id | functions | title | examples |", "|---|---|---|---|"]
    for k in sorted(causes, key=lambda k: (k == "untriaged", k)):
        ex = ", ".join(f"`{r['entry']:#010x}`" for r in
                       sorted(causes[k], key=lambda r: r["size"])[:3])
        lines.append(f"| {k} | {len(causes[k])} | "
                     f"{known.TITLES.get(k, '?')} | {ex} |")
    nr = sum(1 for r in results if r.get("noreturn_seeds"))
    lines += ["", f"- harness: {nr} functions had >=1 seed end at a "
              f"presumed-noreturn call (HL-001)"]
    arts = [{"key": r["key"], "entry": r["entry"], "name": r.get("name", "?"),
             "seed": s, **a}
            for r in results
            for s, a in sorted((r.get("artifacts") or {}).items())]
    log_path = destination(wd / "artifact-log.jsonl")
    log_path.write_text("".join(json.dumps(a, default=str) + "\n"
                                for a in arts))
    if arts:
        print(f"record-artifact: {len(arts)} seed(s) -> {log_path}",
              flush=True)
    lines += ["", f"- record-artifact: {len(arts)} seed(s) whose flag "
              f"records are UNSAT for their own operand images classified "
              f"as record artifacts, not DIVERGED "
              f"(docs/fleet/FLAG_POLICY.md) — see artifact-log.jsonl"]
    lines += ["", "## buckets (most common first)", ""]
    for key, rs in sorted(buckets.items(), key=lambda kv: -len(kv[1])):
        lines.append(f"### {len(rs)} x {key}")
        for r in rs[:6]:
            lines.append(f"- `{r['entry']:#010x}` [{r.get('dt', '')}] {r['name']} "
                         f"({r['size']} B, {r['ops']} ops): {r.get('first', '')}")
            tri = r.get("triage")
            if tri and tri.get("pc") is not None:
                lines.append(f"  - first divergence @ `{tri['pc']:#010x}` "
                             f"({tri.get('mnemonic', '')}): {tri['detail']}")
                for s in tri.get("ops", {}).get("suspects", []):
                    lines.append(f"  - suspect: `{s}`")
        lines.append("")
    md_path.write_text("\n".join(lines) + "\n")


def coverage_line(results: list[dict]) -> str:
    ps = [r for r in results if r["verdict"] == "pass"]
    if not ps:
        return "passing functions: none"
    mean = sum(r.get("coverage", 0) for r in ps) / len(ps)
    full = sum(r.get("coverage", 0) >= 0.999 for r in ps)
    ret = sum(r.get("seeds_returned", 0) > 0 for r in ps)
    return (f"passing functions: {len(ps)}; oracle insn coverage mean "
            f"{100 * mean:.1f}%, 100% covered: {full}; with >=1 seed "
            f"running to its end (ret, tail exit, noreturn call): {ret}")


def print_summary(results: list[dict], meta: dict) -> None:
    groups = defaultdict(Counter)
    for r in results:
        groups[r["group"]][r["verdict"]] += 1
        groups["TOTAL"][r["verdict"]] += 1
    w = max(len(v) for v in VERDICTS)
    print(f"\n{'group':<9}" + "".join(f"{v:>{w + 1}}" for v in VERDICTS))
    for g in sorted(groups, key=lambda g: (g == "TOTAL", g)):
        print(f"{g:<9}" + "".join(f"{groups[g][v]:>{w + 1}}" for v in VERDICTS))
    buckets = Counter(bucket_key(r) for r in results
                      if r["verdict"] not in ("pass", "pass-prefix",
                                              "record-artifact",
                                              "inconclusive", "skipped"))
    if buckets:
        print("\nfailure buckets:")
        for k, n in buckets.most_common(40):
            print(f"  {n:5d}  {k}")
    causes = Counter(r.get("dt") for r in results if r.get("dt"))
    if causes:
        print("\nroot causes (DIFFTEST.md):")
        for k in sorted(causes, key=lambda k: (k == "untriaged", k)):
            print(f"  {causes[k]:5d}  {k:<9} {known.TITLES.get(k, '?')}")
    print("\n" + coverage_line(results))
    print(f"wall {meta['wall_secs']} s, lifter hash {meta['lifter_hash']}")


def job_of(r: dict) -> tuple:
    return (r["group"], r["entry"], r.get("start"), tuple(r.get("members", ())))


GOOD = ("pass", "pass-prefix")


def gate(base: dict, cur: dict) -> int:
    """Regression gate: every unit that passed (or prefix-passed) in the
    baseline must still pass. Prints the verdict-move table, every
    regression and every new pass; exits 1 on any regression or on a
    baseline unit missing from the current report."""
    old = {result_key(r): r for r in base["functions"]}
    new = {result_key(r): r for r in cur["functions"]}
    moves = Counter()
    regress, fixed, missing, added = [], [], [], []
    for k, o in old.items():
        r = new.get(k)
        if r is None:
            if o["verdict"] in GOOD:
                missing.append(o)
            continue
        moves[(o["verdict"], r["verdict"])] += 1
        if o["verdict"] in GOOD and r["verdict"] not in GOOD:
            regress.append((o, r))
        elif o["verdict"] not in GOOD and r["verdict"] in GOOD:
            fixed.append((o, r))
    for k, r in new.items():
        if k not in old:
            added.append(r)
    bm, cm = base.get("meta", {}), cur.get("meta", {})
    print(f"\ngate: baseline {bm.get('lifter_hash')} ({len(old)} units) vs "
          f"current {cm.get('lifter_hash')} ({len(new)} units)")
    for (a, b), n in sorted(moves.items(), key=lambda kv: -kv[1]):
        mark = "  REGRESSION" if a in GOOD and b not in GOOD else (
            "  new pass" if a not in GOOD and b in GOOD else "")
        print(f"  {n:6d}  {a} -> {b}{mark}")
    if added:
        c = Counter(r["verdict"] for r in added)
        print(f"  units not in the baseline: {len(added)} "
              + " ".join(f"{k}={v}" for k, v in sorted(c.items())))
    for o, r in fixed:
        print(f"  new pass  {result_key(r)} {r.get('name', '?')}: "
              f"{o['verdict']} -> {r['verdict']}")
    for o, r in regress:
        print(f"  REGRESSION {result_key(r)} {r.get('name', '?')} "
              f"[{r.get('dt', '')}]: {o['verdict']} -> {r['verdict']}: "
              f"{(r.get('first') or r.get('error') or '')[:160]}")
    for o in missing:
        print(f"  MISSING   {result_key(o)} {o.get('name', '?')} "
              f"(baseline {o['verdict']})")
    bad = len(regress) + len(missing)
    print(f"gate: {'FAIL' if bad else 'OK'} — {len(regress)} regressions, "
          f"{len(missing)} missing, {len(fixed)} new passes")
    return 1 if bad else 0


def print_delta(prev: dict, results: list[dict]) -> None:
    """--only-failed: what changed against the previous report."""
    old = {result_key(r): r for r in prev["functions"]}
    moves = Counter()
    changed = []
    for r in results:
        o = old.get(result_key(r))
        if o is None:
            continue
        moves[(o["verdict"], r["verdict"])] += 1
        if r["verdict"] not in ("pass", "pass-prefix", "inconclusive") and \
                bucket_key(r) != bucket_key(o):
            changed.append((r, bucket_key(o), bucket_key(r)))
    print(f"\nagainst {prev['meta'].get('lifter_hash')} "
          f"({len(results)} previously non-passing functions):")
    for (a, b), n in sorted(moves.items(), key=lambda kv: -kv[1]):
        print(f"  {n:5d}  {a} -> {b}")
    if changed:
        print("  bucket changed:")
        for r, a, b in changed[:30]:
            print(f"    {r['entry']:#010x}  {a}\n            -> {b}")


def print_verbose(r: dict) -> None:
    print(f"\n== {r['entry']:#010x} {r['name']} [{r['group']}] "
          f"{r['size']} B {r['ops']} ops -> {r['verdict']}")
    if r.get("error"):
        print("   error:", r["error"][:2000])
    for s, v in r.get("seeds", {}).items():
        print(f"   seed {s}: {v['outcome']:<12} emu={v['emu']:<8} "
              f"lifted={v['lifted']} {v['why']}")
    tri = r.get("triage")
    if tri:
        print(f"   triage: pc={tri.get('pc') and hex(tri['pc'])} "
              f"({tri.get('mnemonic', '')}) {tri['detail']}")
        if tri.get("write"):
            print(f"   first write divergence: {tri['write']['detail']}")
        for o in tri.get("ops", {}).get("insn_ops", []):
            print(f"      {o}")
        for s in tri.get("ops", {}).get("suspects", []):
            print(f"   suspect: {s}")


# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--funcs", default=DEFAULT_FUNCS)
    ap.add_argument("--only-failed", metavar="REPORT_JSON",
                    help="re-test only the functions that did not pass in a "
                    "previous report.json (overrides --funcs); prints which "
                    "ones now pass / changed bucket")
    ap.add_argument("--merge", action="store_true",
                    help="with --only-failed: write a report of ALL functions "
                    "of the previous report, re-tested ones replaced (meta "
                    "records both lifter hashes)")
    ap.add_argument("--verdicts", default=",".join(FAILING),
                    help="with --only-failed: which previous verdicts to "
                    "re-test (default: %(default)s)")
    ap.add_argument("--seeds", type=int, default=8)
    ap.add_argument("--seed-base", type=int, default=0)
    ap.add_argument("--pcode", default=CANON_PCODE)
    ap.add_argument("--meta", default="build/ghidra/game114b_meta.json")
    ap.add_argument("--pe", default="priv/game/1.14b/PC/Game.exe")
    ap.add_argument("--workdir", default="build/difftest")
    ap.add_argument("--jobs", type=int, default=3,
                    help="worker processes (fleet etiquette: <= 3)")
    ap.add_argument("--insn-limit", type=int, default=200_000)
    ap.add_argument("--timeout", type=float, default=120.0,
                    help="per-function harness wall clock (s)")
    ap.add_argument("--opt", default="-O1", help="cc optimisation for lifted C")
    ap.add_argument("--keep", action="store_true",
                    help="keep build/difftest/fn/<entry>/ for passing fns too")
    ap.add_argument("--prefix", type=int, default=20_000,
                    help="oracle budget for the traced prefix check of "
                    "seeds that hit --insn-limit (pass-prefix)")
    ap.add_argument("--max-traces", type=int, default=8,
                    help="diverging seeds per function to trace-triage")
    ap.add_argument("--oracle-repleak", choices=("untriaged", "verified"),
                    default="untriaged",
                    help="EMU-REP-FLAG-LEAK comparator policy: 'verified' "
                    "upgrades a failing seed to pass-oracle-repleak when "
                    "the witnessed cmp edx,0xffff / rep movsb / jb tail "
                    "proves the oracle leaked CF across the rep "
                    "(SDM: REP MOVS is flag-preserving; see "
                    "compare.repleak_witness)")
    ap.add_argument("--mutate", choices=sorted(lifted.MUTANTS),
                    help="negative control: inject this known lifter bug")
    ap.add_argument("--only-mutated", action="store_true",
                    help="with --mutate: skip functions the mutant misses")
    ap.add_argument("-v", "--verbose", action="store_true",
                    help="per-seed detail + triage for every non-pass fn")
    ap.add_argument("--supplement", action="append", default=None,
                    help="extra P-code JSONL merged like build_game.py "
                    "(default with the canonical export: "
                    f"{CANON_GAPS} if present)")
    ap.add_argument("--no-supplement", action="store_true")
    ap.add_argument("--no-context", action="store_true",
                    help="lift each function alone, without the whole-module "
                    "alt-entry context production uses (old behaviour)")
    ap.add_argument("--no-snapshot", action="store_true",
                    help="use the live lifter/runtime files instead of a "
                    "pinned copy in WORKDIR/snapshot (the run then fails if "
                    "they change underneath it)")
    ap.add_argument("--runtime-extra", default="",
                    help="comma-separated extra runtime sources the lifted "
                    "code links (e.g. runtime/src/x87.c)")
    ap.add_argument("--cache-dir", default="build/difftest/cache",
                    help="per-function result cache keyed by the lifted C, "
                    "body and runtime/harness sources ('' disables)")
    ap.add_argument("--index-dir", default=None,
                    help="directory for the per-dump function index cache "
                         "(default: build/difftest/index-<dump>-<hash>.json); "
                         "a second image's sweep keeps its files together")
    ap.add_argument("--context-cache", default="build/difftest/context-cache",
                    help="directory of the whole-module context cache "
                         "(context.py)")
    ap.add_argument("--lifter", metavar="PCODELIFT_PY",
                    help="private lifter variant to snapshot instead of "
                    "tools/recomp/pcodelift.py")
    ap.add_argument("--runtime-root", metavar="DIR",
                    help="private tree laid out like the repo root: its "
                    "runtime/include and runtime/src files replace the live "
                    "ones (perf/codegen experiments)")
    ap.add_argument("--cflags", default="",
                    help="extra flags for the lifted TU and runtime objects "
                    "(e.g. '-fstrict-aliasing -flto'; after the defaults)")
    ap.add_argument("--post-lift", metavar="FILE.py:FUNC",
                    help="transform each lifted TU: FUNC(c_text, entry) -> "
                    "c_text, applied before compile and cache lookup")
    ap.add_argument("--native", metavar="SYMBOL",
                    help="test the native guest-ABI replacement "
                    "`void SYMBOL(d2r_cpu *c)` (sources via --runtime-extra) "
                    "against each selected function's original x86")
    ap.add_argument("--compare", choices=("full", "abi", "abi64"),
                    default="full",
                    help="abi: only caller-visible state (EAX, callee-saved "
                    "regs, ESP/EIP, memory above the final ESP; no flags, "
                    "ECX/EDX); abi64: abi + EDX (64-bit returns)")
    ap.add_argument("--cases", metavar="CASES_JSON",
                    help="custom per-seed registers/stack args/memory "
                    "(see load_cases)")
    ap.add_argument("--callee-contract", action="append", default=[],
                    metavar="ADDR=CLEANUP[=X87_INT]",
                    help="explicit callee cleanup bytes and optional x87 signed-int32 constant push")
    ap.add_argument("--image-patch", metavar="VA=HEXBYTES", action="append",
                    default=[], dest="image_patches",
                    help="overwrite bytes of the image both sides start from "
                         "(repeatable): e.g. a CRT feature flag a start-up "
                         "routine sets, so a dispatch takes its SSE path")
    ap.add_argument("--stub", metavar="ADDR=RET[=NAME]", action="append",
                    default=[], dest="stubs",
                    help="pin a callee (repeatable): calls to ADDR return "
                    "RET in EAX (ECX=EDX=0) on BOTH sides instead of the "
                    "seeded stub triple, and log the call - non-leaf "
                    "bodies verify modulo the stubbed callees "
                    "(docs/fleet/CALLEE_STUBS.md)")
    ap.add_argument("--gate", metavar="BASELINE_JSON",
                    help="regression gate: compare against a baseline "
                    "report; exit 1 on any pass/pass-prefix -> other "
                    "verdict (selection defaults to the baseline's units)")
    ap.add_argument("--report", metavar="REPORT_JSON",
                    help="with --gate: compare this existing report instead "
                    "of running a sweep")
    ap.add_argument("--save-baseline", metavar="PATH",
                    help="also copy the report to PATH (e.g. "
                    "build/difftest/baseline-<date>.json)")
    args = ap.parse_args(argv)
    os.chdir(ROOT)
    if any(v <= 0 for v in (args.seeds, args.jobs, args.insn_limit, args.prefix,
                           args.timeout)) or args.max_traces < 0:
        ap.error("seeds, jobs, budgets and timeout must be positive; "
                 "max-traces must be nonnegative")
    if args.merge and not args.only_failed:
        ap.error("--merge requires --only-failed")
    try:
        stub_pins, stub_names = parse_stubs(args.stubs)
        callee_contracts = parse_callee_contracts(args.callee_contract)
        image_patches = parse_image_patches(args.image_patches)
    except ValueError as exc:
        ap.error(str(exc))

    if args.gate and args.report:
        return gate(json.loads(Path(args.gate).read_text()),
                    json.loads(Path(args.report).read_text()))
    base_doc = json.loads(Path(args.gate).read_text()) if args.gate else None

    t0 = time.time()
    try:
        wd = destination(args.workdir)
        # Validate fixed outputs before dumping the image or compiling.
        for name in ("image.bin", "stubs.bin", "report.json", "report.md",
                     "artifact-log.jsonl", "fn", "obj", "snapshot"):
            destination(wd / name)
        if args.cache_dir:
            args.cache_dir = str(destination(args.cache_dir))
        if args.index_dir:
            args.index_dir = destination(args.index_dir)
        args.context_cache = destination(args.context_cache)
        if args.save_baseline:
            destination(args.save_baseline)
    except ValueError as exc:
        ap.error(str(exc))
    args.workdir = str(wd)
    wd.mkdir(parents=True, exist_ok=True)

    def index_cache(dump: str) -> str | None:
        """Index cache file of `dump`: the default per-dump path, or under
        --index-dir for a sweep that must keep all its files in one place."""
        if not args.index_dir:
            return None
        return str(args.index_dir / Path(fnindex.cache_path(dump)).name)
    if args.no_supplement:
        args.supplement = []
    elif args.supplement is None:
        canon = os.path.realpath(args.pcode) == os.path.realpath(CANON_PCODE)
        args.supplement = [CANON_GAPS] if canon and Path(CANON_GAPS).exists() \
            else []
    extra_rt = [x.strip() for x in args.runtime_extra.split(",") if x.strip()]
    # pin the lifter + runtime for this run: a copy under WORKDIR/snapshot
    # is what gets imported (forked workers inherit the module) and compiled
    lifted.SRC["cflags"] = shlex.split(args.cflags)
    if args.no_snapshot:
        if args.lifter or args.runtime_root:
            ap.error("--lifter/--runtime-root need the snapshot")
        lifted.SRC["extra"] = extra_rt
        import pcodelift  # noqa: F401
        hash0 = lifted.lifter_hash()
    else:
        hash0 = lifted.snapshot(wd / "snapshot", extra_rt,
                                lifter=args.lifter,
                                runtime_root=args.runtime_root)
    G["post_lift"], post_sha = None, None
    if args.post_lift:
        import importlib.util
        pfile, _, pfunc = args.post_lift.rpartition(":")
        if not pfile or not pfunc:
            ap.error("--post-lift wants FILE.py:FUNC")
        spec = importlib.util.spec_from_file_location("dt_post_lift", pfile)
        pmod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(pmod)
        G["post_lift"] = getattr(pmod, pfunc)
        post_sha = hashlib.sha256(Path(pfile).read_bytes()).hexdigest()
    G["cmp"] = ({} if args.compare == "full" else
                {"regs": compare.ABI_REGS if args.compare == "abi"
                 else compare.ABI_REGS_EDX, "flags": False})
    G["cases"], cases_sha = None, None
    if args.cases:
        G["cases"] = load_cases(args.cases)
        cases_sha = hashlib.sha256(Path(args.cases).read_bytes()).hexdigest()
    if args.native and not extra_rt:
        ap.error("--native needs its sources in --runtime-extra")
    snap_files = lifted.source_hashes()
    live_lifter = lifted.ROOT / "tools/recomp/pcodelift.py"
    print(f"difftest: lifter/runtime {hash0}; pcodelift.py sha256 "
          f"{hashlib.sha256((lifted.SRC['root'] / 'tools/recomp/pcodelift.py').read_bytes()).hexdigest()[:16]}"
          + ("" if args.no_snapshot else f" (snapshot of {live_lifter})"),
          flush=True)
    # one index cache per dump file (stock export, seeded re-export, ...),
    # keyed by its resolved path: build/ghidra/*.jsonl may be a symlink
    idx = fnindex.load(args.pcode, args.pe, index_cache(args.pcode))
    sources = [args.pcode] + list(args.supplement)
    for sp in args.supplement:
        sidx = fnindex.load(sp, args.pe, index_cache(sp))
        for k, v in sidx["functions"].items():
            if k in idx["functions"]:
                ap.error(f"{sp}: entry {int(k):#x} already in the export")
            idx["functions"][k] = dict(v, jsonl=sidx["jsonl"])
        idx.setdefault("supplements", []).append(
            {"path": sidx["jsonl"], "sha256": sidx["jsonl_sha256"],
             "sources": sidx["sources"]})
    input_id = {**idx["sources"], "meta": fnindex.identity(args.meta),
                "supplements": [fnindex.identity(x) for x in args.supplement]}
    G["ctx"] = None
    if not args.no_context:
        G["ctx"] = context.load(
            str(lifted.SRC["root"] / "tools/recomp/pcodelift.py"),
            args.pcode, list(args.supplement), args.context_cache)
        print(f"context {G['ctx']['key']}: {len(G['ctx']['alt_owner'])} alt "
              f"entries in {len(set(G['ctx']['alt_owner'].values()))} bodies, "
              f"{len(G['ctx']['supplement_entries'])} supplement functions",
              flush=True)
    meta_json = json.loads(Path(args.meta).read_text())
    image = Image(args.pe, meta_json, idx)
    try:
        apply_image_patches(image, image_patches)   # both sides: segments + dump
    except ValueError as exc:
        ap.error(str(exc))
    if image_patches:
        print("difftest: image patched at " + ", ".join(
            f"{va:#010x}={hx}" for va, hx in image_patches), flush=True)
    G["image_bin"], G["stubs_bin"] = str(wd / "image.bin"), str(wd / "stubs.bin")
    image.dump(G["image_bin"], G["stubs_bin"],
               sorted(stub_pins.items()))
    append_callee_contracts(G["stubs_bin"], callee_contracts)
    G.update(image=image, index=idx, args=args, stubs=stub_pins,
             callee_contracts=callee_contracts,
             plaus=Plausible(image.data_lo, image.data_hi))
    G["objs"] = lifted.build_runtime(wd / "obj", args.opt)
    # stdcall import cleanup in the stub table (image.import_cleanup)
    contracts_sha = (hashlib.sha256(image_mod.CONTRACTS.read_bytes())
                     .hexdigest() if image_mod.CONTRACTS.exists() else None)
    G["static_key"] = json.dumps({
        "runtime": {k: v for k, v in snap_files.items()
                    if not k.endswith("pcodelift.py")},
        "difftest": lifted.difftest_hash(), "pe": idx["pe_sha256"],
        "meta": hashlib.sha256(Path(args.meta).read_bytes()).hexdigest(),
        "contracts": contracts_sha,
        "cc": lifted.cc(), "cflags": args.cflags, "post_lift": post_sha,
        "cases": cases_sha, "native": args.native, "compare": args.compare,
        "stubs": sorted(stub_pins.items()),
        "callee_contracts": sorted(callee_contracts.items()),
        "image_patches": image_patches,
        "settings": [args.seeds, args.seed_base,
                                        args.insn_limit, args.prefix,
                                        args.opt, args.timeout,
                                        args.max_traces]}, sort_keys=True)
    if stub_pins:
        named = ", ".join(f"{a:#x}->{r:#x}"
                          + (f" ({stub_names[a]})" if a in stub_names else "")
                          for a, r in sorted(stub_pins.items()))
        print(f"difftest: {len(stub_pins)} pinned stub(s): {named}",
              flush=True)
    prev = None
    if args.only_failed:
        prev = json.loads(Path(args.only_failed).read_text())
        want = {v.strip() for v in args.verdicts.split(",") if v.strip()}
        jobs = [job_of(r) for r in prev["functions"]
                if r["verdict"] in want and str(r["entry"]) in idx["functions"]]
        args.funcs = f"only-failed:{args.only_failed}"
    elif base_doc is not None and args.funcs == DEFAULT_FUNCS:
        jobs = [job_of(r) for r in base_doc["functions"]
                if str(r["entry"]) in idx["functions"]]
        args.funcs = f"gate:{args.gate}"
    else:
        jobs = select(idx, args.funcs, G["ctx"])
    if not jobs:
        ap.error("selection contains no functions to test")
    if args.native:
        jobs = [("native", j[1], None, ()) for j in jobs]
    # biggest first: the long tail of huge functions overlaps the rest
    jobs.sort(key=lambda j: -idx["functions"][str(j[1])]["ops"])
    print(f"difftest: {len(jobs)} functions x {args.seeds} seeds, "
          f"{args.jobs} jobs", flush=True)

    results: list[dict] = []
    ctx = mp.get_context("fork")
    with ctx.Pool(args.jobs) as pool:
        for i, r in enumerate(pool.imap(test_function, jobs, chunksize=1), 1):
            results.append(r)
            if args.verbose and r["verdict"] != "pass":
                print_verbose(r)
            if i % 50 == 0 or i == len(jobs):
                c = Counter(x["verdict"] for x in results)
                print(f"  [{i}/{len(jobs)}] " + " ".join(
                    f"{k}={v}" for k, v in sorted(c.items())), flush=True)
    for r in results:                 # lift/compile/driver errors too
        r.setdefault("dt", known.classify(r, []))
    # difftest's own modules were imported and harness.c compiled up front,
    # so only the lifter/runtime under test (and the inputs) must be stable
    hash1 = (lifted.lifter_hash() if args.no_snapshot else
             hash0 if lifted.source_hashes() == snap_files else "changed")
    current_id = {"pcode": fnindex.identity(args.pcode),
                  "pe": fnindex.identity(args.pe),
                  "meta": fnindex.identity(args.meta),
                  "supplements": [fnindex.identity(x)
                                  for x in args.supplement]}
    stable = hash1 == hash0 and current_id == input_id
    if not stable:
        print("error: inputs or lifter/runtime sources changed during the run")
        for r in results:
            r.update(verdict="driver-error", dt="untriaged",
                     error="inputs or sources changed during the run")
    live = lifted.source_hashes(lifted.ROOT)
    drift = sorted(k for k, v in snap_files.items() if live.get(k) != v)
    if drift and not args.no_snapshot:
        print(f"note: live sources differ from the pinned snapshot "
              f"(results are for the snapshot): {', '.join(drift)}")
    ctxd = G["ctx"] or {}
    meta = {"lifter_hash": hash0,
            "lifter_sha256": hashlib.sha256(
                (lifted.SRC["root"] / "tools/recomp/pcodelift.py")
                .read_bytes()).hexdigest(),
            "source_hashes": snap_files,
            "snapshot": None if args.no_snapshot else str(lifted.SRC["root"]),
            "live_drift": drift,
            "context": {"key": ctxd.get("key"),
                        "alt_entries": len(ctxd.get("alt_owner", {})),
                        "alt_bodies": len(set(ctxd.get("alt_owner",
                                                       {}).values())),
                        "supplement_functions":
                            len(ctxd.get("supplement_entries", []))}
            if ctxd else None,
            "supplements": [{"path": os.path.realpath(x)} for x in
                            args.supplement],
            "cache": {"dir": args.cache_dir,
                      "hits": sum(1 for r in results if r.get("cached"))},
            "wall_secs": round(time.time() - t0, 1),
            "funcs": args.funcs, "seeds": args.seeds,
            "mutate": args.mutate, "inputs_stable": stable,
            "inputs": input_id,
            "input_sha256": {"pcode": idx["jsonl_sha256"],
                             "pe": idx["pe_sha256"],
                             "meta": hashlib.sha256(Path(args.meta).read_bytes()).hexdigest(),
                             "contracts": contracts_sha,
                             "supplements": [s["sha256"] for s in
                                             idx.get("supplements", [])]},
            "seed_base": args.seed_base, "insn_limit": args.insn_limit,
            "prefix": args.prefix, "opt": args.opt, "timeout": args.timeout,
            "callee_contracts": [{"addr": f"{a:#010x}", "cleanup": n,
                                  "x87_int": v}
                                 for a, (n, v) in sorted(callee_contracts.items())],
            "stubs": [{"addr": f"{a:#010x}", "ret": f"{r:#010x}",
                       "name": stub_names.get(a, "")}
                      for a, r in sorted(stub_pins.items())],
            "image_patches": [{"va": f"{a:#010x}", "hex": hx}
                              for a, hx in image_patches]}
    if prev is not None:
        print_delta(prev, results)
    if prev is not None and args.merge:
        new = {result_key(r): r for r in results}
        results = [new.get(result_key(r), r) for r in prev["functions"]]
        pm = prev["meta"]
        meta.update(
            base_meta=pm, retested_entries=sorted(new),
            merged_from=args.only_failed,
            base_lifter_hash=pm.get("base_lifter_hash", pm.get("lifter_hash")),
            base_funcs=pm.get("base_funcs", pm.get("funcs")),
            retested=len(new),
            wall_secs=round(pm.get("wall_secs", 0) + meta["wall_secs"], 1))
        meta["lifter_hash"] = (f"{meta['base_lifter_hash']} (passes) + "
                               f"{hash0} ({len(new)} re-tested)")
    write_reports(results, args, meta)
    print_summary(results, meta)
    print(f"reports: {wd / 'report.md'}  {wd / 'report.json'}")
    if args.save_baseline:
        dst = destination(args.save_baseline)
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(wd / "report.json", dst)
        print(f"baseline: {dst}")
    if base_doc is not None:
        return gate(base_doc, {"meta": meta, "functions": results})
    return 1 if any(r["verdict"] not in ("pass", "pass-prefix", "skipped")
                    for r in results) else 0


if __name__ == "__main__":
    raise SystemExit(main())
