#!/usr/bin/env python3
"""recover_shared_tails.py — census and bounded private-generation recovery
for cross-body direct branches ("shared tails") in the lifted Game.exe.

The measured native startup blocker (docs/reversing/glm/
BOOT_TAIL_RECOVERY.md) is a direct branch from exported body A to an
instruction inside exported body B (B != A) that is no function's entry:

    Source address 0x0068C9C9, target 0x0068C9FA,
    containing entry 0x0068C9E2.

LIFTER.md §2 lowers an out-of-body transfer to `d2r_dispatch(next)` when
the destination is not a lifted entry, so the dispatcher traps. Native
semantics of the whole class: the branch continues executing at the
target on the *brancher's* CPU state (guest ebp/esp/regs unchanged); the
shared code returns through the brancher's frame. Because lifted calls
share the CPU state (no native stack switch), creating a function entry
at the target and letting the branch lower as the §2 tail call
(`f_tail(); return;`) executes exactly the same instructions on exactly
the same state — no alias, no shim, no body rewrite.

This helper is facts-only and never promotes anything (FLEET.md rule 3):
generated bodies maps, reports, requests, post-scripts and generations
live under ignored build/ or priv/. It reuses the loaders and request
discipline of tools/recomp/recover_boot_targets.py (read-only import).

Subcommands:
    bodies  <pcode.jsonl> -o bodies.json [--watch V1,V2,...]
            (one pass: per-instruction {next, owner, ends-in-RETURN} map,
            per-function identity hash, optional full bodies for --watch)
    scan    --meta M --exe PE --bodies B [--index IDX --toml BOOT]
            [--data-pointer VA[:SLOT]] -o report.json
            (census of every rel8/rel32 jmp/jcc from exported body A to an
            exported instruction whose owner is a different function; per
            target: boundary/mid-instruction, flow closure, shape roles,
            branchers, startup stages, needs_entry. --data-pointer also
            classifies a runtime-measured data-referenced code address:
            relocated evidence slot, closure, referencing stages)
    request --report R -o request.json
            (validated d2r-shared-tail/2 request: tail entries to seed,
            plus separately-labeled data_pointer_seeds)
    postscript --request Q [--base-seeds SEEDS] -o build/.../seed_and_export.py
            (private Ghidra post-script: replays the canonical seed set,
            adds the tail entries and data-pointer seeds, then runs the
            tracked tools/ghidra/seed_functions.py export path unchanged)
    validate --request Q --base-bodies B0 --bodies B1
             --base-meta M0 --meta M1 --exe PE
            (before promotion: no base function changed outside the
            request, instruction-level conservation (tails may only move
            out of their containers; data-pointer seeds may only cover
            previously unowned code), every seed a non-thunk function
            whose exported body starts at the entry with a sound terminal,
            and exact re-census equality to base targets minus seeds)

Closure rule (conservative): walking fall-through and decoded rel8/rel32
branches from the target through exported instructions, every path must
end in a P-code RETURN or at an exported function entry (a §2 tail call);
indirect branches, PCODEFAIL, leaving the export, or exceeding the walk
budget classifies the target as not seedable by this tool.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import recover_boot_targets as rbt  # noqa: E402  (tracked sibling, read-only)

# Bounded walk budget per target: enough for any CRT tail, small enough to
# never become a whole-program analysis.
MAX_WALK_INSTRS = 256
MAX_WALK_TARGETS = 64

BRANCH_BUDGET = (2, 5, 6)          # rel8/rel32 jmp/jcc/call instruction sizes


def hx(v):
    return rbt.hx(v)


def parse_va(value):
    return rbt.parse_va(value)


# ------------------------------------------------------------------ bodies --

def iter_pcode(path):
    with open(path) as fh:
        for line in fh:
            yield json.loads(line)


BODY_SCHEMA = "d2r-shared-tail-bodies/3"


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True,
                                    separators=(",", ":")).encode()).hexdigest()


def func_digest(f):
    """Hash every exported field, including metadata and complete op records."""
    return digest(f)


def cmd_bodies(a):
    instrs, funcs, watch, semantics = {}, {}, {}, {}
    errors = []
    wanted = {parse_va(x) for x in a.watch.split(",")} if a.watch else set()
    for f in iter_pcode(a.pcode):
        grouped = {}
        for op in f["ops"]:
            grouped.setdefault(op["pc"], []).append(op)
        for pc, ops in grouped.items():
            names = [op["op"] for op in ops]
            nxt = ops[0]["next"]
            if any(op["next"] != nxt for op in ops) or not pc < nxt <= pc + 15:
                errors.append(f"invalid instruction extent at {hx(pc)}")
            if pc in instrs:
                errors.append(f"duplicate instruction owner at {hx(pc)}")
                continue
            instrs[pc] = (nxt, f["entry"], int("RETURN" in names),
                          int("PCODEFAIL" in names), "|".join(names))
            # Normalize only seq, preserving relative sequence within this
            # instruction. Validation separately proves a constant delta per
            # moved tail and zero delta on every unmoved instruction.
            seq = ops[0]["seq"]
            normalized = [dict(op, seq=op["seq"] - seq) for op in ops]
            semantics[str(pc)] = [digest(normalized), seq]
        key = hx(f["entry"])
        if [op["seq"] for op in f["ops"]] != list(range(len(f["ops"]))):
            errors.append(f"noncanonical op sequence at {key}")
        if f.get("op_count", len(f["ops"])) != len(f["ops"]):
            errors.append(f"op_count mismatch at {key}")
        if key in funcs:
            errors.append(f"duplicate function {key}")
        funcs[key] = {"hash": func_digest(f), "size": f["size"],
                      "ops": len(f["ops"]), "name": f["name"],
                      "metadata": {k: v for k, v in f.items() if k != "ops"},
                      "call_sites": {str(pc): [op["inputs"][0]["offset"]
                          for op in ops if op["op"] == "CALL" and op.get("inputs")
                          and op["inputs"][0].get("space") in ("const", "ram")]
                          for pc, ops in grouped.items()
                          if any(op["op"] == "CALL" for op in ops)}}
        if f["entry"] in wanted:
            watch[key] = f
    end = -1
    for pc in sorted(instrs):
        if pc < end:
            errors.append(f"overlapping instruction extent at {hx(pc)}")
        end = max(end, instrs[pc][0])
    _write(a.out, {"schema": BODY_SCHEMA, "source_sha256": file_hash(a.pcode),
                   "errors": errors, "semantics": semantics,
                   "instrs": {str(k): list(v) for k, v in instrs.items()},
                   "funcs": funcs, "watch": watch})
    print(f"recover_shared_tails bodies: {len(funcs)} bodies, {len(instrs)} "
          f"instructions, {len(watch)} watched, {len(errors)} errors -> {a.out}")
    return 0


def file_hash(path):
    with open(path, "rb") as fh:
        return hashlib.file_digest(fh, "sha256").hexdigest()


def load_bodies(path):
    d = json.loads(Path(path).read_text())
    instrs = {int(k): tuple(v) for k, v in d["instrs"].items()}
    return instrs, d["funcs"], d.get("watch", {})


# ------------------------------------------------------------- decode/x86 --

def decode_branch(read, pc, nxt):
    """(kind, [targets]) for a rel8/rel32 jmp/jcc at [pc, nxt); None when
    the instruction is not a direct branch. Calls decode as ('call', [t])
    so the walk can ignore their targets but keep fall-through."""
    size = nxt - pc
    if size not in BRANCH_BUDGET:
        return None
    b = read(pc, size)
    if len(b) != size:
        return None
    if size == 2:
        if b[0] == 0xEB:
            return ("jmp", [_rel(b[1:2], nxt)])
        if 0x70 <= b[0] <= 0x7F:
            return ("jcc", [_rel(b[1:2], nxt)])
        return None
    if size == 5:
        if b[0] == 0xE9:
            return ("jmp", [_rel(b[1:5], nxt)])
        if b[0] == 0xE8:
            return ("call", [_rel(b[1:5], nxt)])
        return None
    if b[0] == 0x0F and 0x80 <= b[1] <= 0x8F:
        return ("jcc", [_rel(b[2:6], nxt)])
    return None


def _rel(raw, base):
    return (base + int.from_bytes(raw, "little", signed=True)) & 0xFFFFFFFF


def indirect_jump(read, pc, nxt):
    """Unprefixed FF /4 near jump or /5 far jump (Intel SDM opcode table).

    Unsupported prefixes/lengths are rejected separately by the walker.
    FF /3 is a far CALL, never a jump.
    """
    b = read(pc, nxt - pc)
    return len(b) >= 2 and b[0] == 0xFF and ((b[1] >> 3) & 7) in (4, 5)


def _ff_length(b):
    if len(b) < 2:
        return None
    mod, rm = b[1] >> 6, b[1] & 7
    n = 2
    if mod != 3 and rm == 4:
        if len(b) < 3:
            return None
        n += 1
        if mod == 0 and b[2] & 7 == 5:
            n += 4
    if mod == 0 and rm == 5:
        n += 4
    return n + (1 if mod == 1 else 4 if mod == 2 else 0)


# Raw P-code only: userops and analysis-only/unknown operations are pending.
_PCODE_DATA_OPS = set("""COPY LOAD STORE PIECE SUBPIECE POPCOUNT LZCOUNT
INT_EQUAL INT_NOTEQUAL INT_SLESS INT_SLESSEQUAL INT_LESS INT_LESSEQUAL
INT_ZEXT INT_SEXT INT_ADD INT_SUB INT_CARRY INT_SCARRY INT_SBORROW INT_2COMP
INT_NEGATE INT_XOR INT_AND INT_OR INT_LEFT INT_RIGHT INT_SRIGHT INT_MULT
INT_DIV INT_SDIV INT_REM INT_SREM BOOL_NEGATE BOOL_XOR BOOL_AND BOOL_OR
FLOAT_EQUAL FLOAT_NOTEQUAL FLOAT_LESS FLOAT_LESSEQUAL FLOAT_NAN FLOAT_ADD
FLOAT_DIV FLOAT_MULT FLOAT_SUB FLOAT_NEG FLOAT_ABS FLOAT_SQRT FLOAT_INT2FLOAT
FLOAT_FLOAT2FLOAT FLOAT_TRUNC FLOAT_CEIL FLOAT_FLOOR FLOAT_ROUND""".split())
MAX_INSTRUCTION_OPS = 256


def _pcode_control_ok(ops, pc, nxt, b, br):
    """Prove bounded raw/P-code control agreement, not arithmetic equivalence.

    Constant-space BRANCH/CBRANCH offsets index this instruction's ops,
    relative to the branching op, never machine addresses. Explore both
    conditional edges, reject cycles/out-of-range/unreachable ops, and compare
    every machine exit against the decoded raw form. Calls terminate this
    instruction's P-code and are assumed to return at the next instruction.
    """
    if not ops or len(ops) > MAX_INSTRUCTION_OPS:
        return False
    if any(op.get("pc") != pc or op.get("next") != nxt for op in ops):
        return False
    if br:
        kind, targets = br
        expected_op = {"jmp": "BRANCH", "jcc": "CBRANCH", "call": "CALL"}[kind]
        expected_exits = {expected_op} | ({"fall"} if kind == "jcc" else set())
    elif b[0] in (0xC2, 0xC3):
        expected_op, expected_exits = "RETURN", {"RETURN"}
    elif b[0] == 0xFF and len(b) >= 2 and (b[1] >> 3) & 7 == 2:
        expected_op, expected_exits = "CALLIND", {"CALLIND"}
    else:
        expected_op, expected_exits = None, {"fall"}
    graph, exits, external = {}, {}, []
    for i, op in enumerate(ops):
        name = op.get("op")
        inputs = op.get("inputs", [])
        if name in ("BRANCH", "CBRANCH", "CALL"):
            if not isinstance(inputs, list) or len(inputs) != (2 if name == "CBRANCH" else 1):
                return False
            dest = inputs[0]
            if not isinstance(dest, dict) or type(dest.get("offset")) is not int:
                return False
            if name == "CBRANCH" and (not isinstance(inputs[1], dict) or inputs[1].get("size") != 1):
                return False
            if dest.get("space") == "const" and name != "CALL":
                delta = dest["offset"]
                # Exported Address.getOffset() is a signed Java long; also
                # accept its unsigned 64-bit JSON representation.
                if not -(1 << 63) <= delta < (1 << 64):
                    return False
                if delta >= 1 << 63:
                    delta -= 1 << 64
                target = i + delta
                if not 0 <= target <= len(ops):
                    return False
                graph[i] = [target] + ([i + 1] if name == "CBRANCH" else [])
                continue
            if dest.get("space") != "ram" or not br or dest["offset"] != br[1][0]:
                return False
        elif name not in ("RETURN", "CALLIND"):
            if name not in _PCODE_DATA_OPS:
                return False
            graph[i] = [i + 1]
            continue
        if name == "CALLIND":
            if (not isinstance(inputs, list) or len(inputs) != 1 or
                    not isinstance(inputs[0], dict) or
                    inputs[0].get("space") not in ("register", "unique", "ram") or
                    inputs[0].get("size") != 4 or
                    type(inputs[0].get("offset")) is not int):
                return False
        # Inspect all ops before traversing: even an unreachable second
        # transfer must not disappear behind the first RETURN/BRANCH.
        if name != expected_op:
            return False
        external.append(i)
        exits[i] = {name}
        graph[i] = [i + 1] if name == "CBRANCH" else []
    if len(external) != (1 if expected_op else 0):
        return False
    colors, outcomes = {}, {}

    def visit(i):
        if i == len(ops):
            return {"fall"}
        if colors.get(i) == 1:
            raise ValueError("cyclic internal P-code control")
        if colors.get(i) == 2:
            return outcomes[i]
        colors[i] = 1
        result = set(exits.get(i, ()))
        for target in graph[i]:
            result.update(visit(target))
        colors[i], outcomes[i] = 2, result
        return result

    try:
        result = visit(0)
    except ValueError:
        return False
    return len(colors) == len(ops) and result == expected_exits


# ------------------------------------------------------------------ scan --

def walk_closure(read, instrs, entries, start, pcode=None):
    """Bounded DFS: every path must reach a verified return or known entry.

    Gray nodes identify cycles; merging completed paths is not a cycle.
    Calls are assumed to return. This is not a proof of callee correctness.
    With pcode, require complete op-level control agreement at every visited
    instruction. Without it this is a raw-only census classifier, not the
    seed acceptance gate; _tail_terminal_ok always supplies full records.
    """
    seen, state = [], {}
    owner = instrs[start][1] if start in instrs else None
    terminals = set()

    def visit(pc):
        if pc != start and pc in entries:
            terminals.add("entry")
            return None
        if state.get(pc) == 1:
            return "cycle"
        if state.get(pc) == 2:
            return None
        if len(seen) >= MAX_WALK_INSTRS:
            return "unbounded"
        info = instrs.get(pc)
        if info is None:
            return "exits_export"
        nxt, current_owner, ret, fail, sig = info
        if current_owner != owner:
            return "cross_body"
        seen.append(pc)
        state[pc] = 1
        if fail:
            return "pcodefail"
        if not 1 <= nxt - pc <= 15:
            return "unsupported"
        b = read(pc, nxt - pc)
        if len(b) != nxt - pc:
            return "unsupported"
        # No guessed lengths or prefix semantics in this bounded decoder.
        if b[0] in (0xF0, 0xF2, 0xF3, 0x2E, 0x36, 0x3E, 0x26,
                    0x64, 0x65, 0x66, 0x67):
            return "unsupported"
        if b[0] == 0xFF:
            if _ff_length(b) != len(b):
                return "unsupported"
            if indirect_jump(read, pc, nxt):
                return "indirect"
            if (b[1] >> 3) & 7 in (3, 7):  # far call / reserved extension
                return "unsupported"
        br = decode_branch(read, pc, nxt)
        if pcode is not None and not _pcode_control_ok(pcode.get(pc), pc, nxt, b, br):
            return "pcode_control"
        if ret:
            if not ((b[0] == 0xC3 and len(b) == 1) or
                    (b[0] == 0xC2 and len(b) == 3)):
                return "unsupported"
            terminals.add("return")
            successors = []
        elif br:
            successors = (br[1] if br[0] == "jmp" else
                          br[1] + [nxt] if br[0] == "jcc" else [nxt])
        elif (b[0] in (0xEB, 0xE9, 0xEA, 0xE8, 0x9A, 0xC2, 0xC3,
                      0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0xCF, 0xF4)
              or 0x70 <= b[0] <= 0x7F or 0xE0 <= b[0] <= 0xE3
              or (b[0] == 0x0F and len(b) > 1 and
                  (0x80 <= b[1] <= 0x8F or b[1] in (0x05, 0x07, 0x0B, 0x34, 0x35)))
              or (pcode is None and set(sig.split("|")) &
                  {"BRANCH", "CBRANCH", "BRANCHIND", "RETURN"})):
            return "unsupported"
        else:
            successors = [nxt]
        for target in successors:
            error = visit(target)
            if error:
                return error
        state[pc] = 2
        return None

    error = visit(start)
    return error or ("entry" if "entry" in terminals else "return"), seen


def shape_roles(read, seen):
    """Fact-level shape of a closed tail: first-instruction roles and the
    terminal pattern, from bytes only (no copyrighted content leaves the
    private report)."""
    if not seen:
        return []
    roles = []
    first = seen[0]
    b = read(first, 7)
    if len(b) >= 7 and b[:3] == b"\xc7\x45\xfc" and b[3:7] == b"\xfe\xff\xff\xff":
        roles.append("seh4_leave_scope")      # mov dword [ebp-4], -2
    if len(b) >= 1 and b[0] in (0xC3, 0xC2):
        roles.append("starts_with_ret")
    return roles


def scan_census(read, functions, instrs, startup=None, stages_of=None):
    """Census of cross-body direct branches. `functions`: {entry:
    (name, size, is_thunk)}; `instrs`: {pc: (next, owner, ret)}; `startup`:
    {entry: stage} (optional); `stages_of`: callback(entry) -> stage id."""
    startup = startup or {}
    entries = {e for e, f in functions.items() if not f[2]}
    pcs = sorted(instrs)
    import bisect
    targets = {}
    for pc in pcs:
        nxt, owner, _ret, _fail, _sig = instrs[pc]
        br = decode_branch(read, pc, nxt)
        if br is None or br[0] == "call":
            continue
        for tgt in br[1]:
            if tgt == nxt or tgt in entries or tgt == owner:
                continue
            i = bisect.bisect_right(pcs, tgt) - 1
            if i < 0:
                continue
            tpc = pcs[i]
            tnxt, towner, _tret, _tfail, _tsig = instrs[tpc]
            if not (tpc <= tgt < tnxt):
                continue                        # mid-instruction or data
            if towner == owner:
                continue                        # multi-range own body: goto
            targets.setdefault(tgt, []).append((pc, owner, br[0], towner))
    report = []
    for tgt in sorted(targets):
        rows = targets[tgt]
        branchers = sorted({o for _pc, o, _k, _tw in rows})
        towner = rows[0][3]
        rec = {"target": hx(tgt), "owner": hx(towner),
               "owner_name": functions.get(towner, ("?", 0, 0))[0],
               "branches": [{"from": hx(pc), "owner": hx(o), "kind": k}
                            for pc, o, k, _tw in sorted(rows)],
               "branchers": [hx(o) for o in branchers]}
        if startup:
            st = sorted({startup[b] for b in branchers if b in startup})
            rec["startup_stages"] = st
        status, seen = walk_closure(read, instrs, entries, tgt)
        rec["closure"] = status
        rec["closure_len"] = len(seen)
        rec["shape"] = shape_roles(read, seen) if status in ("return", "entry") \
            else []
        rec["returns_in_tail"] = any(instrs[p][2] for p in seen)
        # Both terminals preserve native semantics under the LIFTER.md §2
        # shared-state tail call: a RETURN pops the brancher's own return
        # address; a branch to a lifted entry continues there.
        rec["class"] = ("shared_tail" if status in ("return", "entry")
                        else f"not_seedable:{status}")
        rec["needs_entry"] = (rec["class"] == "shared_tail"
                              and bool(rec.get("startup_stages")))
        report.append(rec)
    return report


def scan_data_pointer(facts, instrs, stages, target, slots):
    """Evidence record for a runtime-measured data-referenced code address:
    relocated evidence slots in exported code, closure proof, and the
    referencing functions' startup stages. `instrs` is the 5-field bodies
    map used for the closure walk; `facts` provides sections/roles."""
    rec = {"target": hx(target), "evidence": [], "referenced_from": []}
    referencing = set()
    for slot in sorted(slots):
        ins = facts.instr_containing(slot)
        if (facts.reloc_all.get(slot) != target):
            raise ValueError("evidence slot lacks matching HIGHLOW relocation")
        if ins is None or slot + 4 > ins[1]:
            raise ValueError("evidence slot is not wholly owned by an instruction")
        if facts.read(slot, 4) != target.to_bytes(4, "little"):
            raise ValueError("evidence slot value differs from target")
        ev = {"slot": hx(slot)}
        if ins is None:
            ev["role"] = "unexported_slot"
        else:
            ev["role"] = rbt.operand_role(facts, ins[0], slot)
            ev["insn"] = hx(ins[0])
            ev["owner"] = hx(ins[2])
            referencing.add(ins[2])
        rec["evidence"].append(ev)
    rec["referenced_from"] = [hx(v) for v in sorted(referencing)]
    st = sorted({stages[v] for v in referencing if v in stages})
    rec["startup_stages"] = st
    entries = {e for e, f in facts.functions.items() if not f[2]}
    if facts.instr_containing(target) is not None or target in entries:
        status, seen = walk_closure(facts.read, instrs, entries, target)
        rec["closure_len"] = len(seen)
    else:
        # Unowned code: no exported instructions to walk. The seed will
        # create the body; the sound-terminal proof happens in validate
        # against the new generation's export.
        status, seen = "unowned", []
        rec["closure_len"] = 0
    rec["closure"] = status
    rec["class"] = ("data_pointer_fallback" if status in ("return", "entry",
                                                          "unowned")
                    else f"not_seedable:{status}")
    rec["needs_entry"] = rec["class"] == "data_pointer_fallback" and bool(st)
    return rec


def _load_functions(meta_path):
    meta = json.loads(Path(meta_path).read_text())
    return {f["entry"]: (f["name"], f["size"], bool(f["is_thunk"]))
            for f in meta["functions"]}


def _pe_reader(exe_path):
    from pe import PEImage
    img = PEImage.from_file(exe_path)
    base = img.image_base
    text = next((s for s in img.sections if s.name == ".text"), None)
    buf = b""
    tlo = 0
    if text is not None:
        tlo = base + text.vaddr
        buf = bytes(img.read(text.vaddr, text.rawsize))

    def read(va, n):
        off = va - tlo
        if 0 <= off and off + n <= len(buf):
            return buf[off:off + n]
        try:
            return bytes(img.read(va - base, n))
        except Exception:
            return b""
    return read


def _startup_union(index_path, exe, toml_path):
    import boot_trace as bt
    idx = bt.Index(index_path)
    img = bt._image(exe)
    _, meta, stages = bt._load_boot(toml_path)
    _, union = bt._slice(idx, img, meta, stages)
    return union


def cmd_scan(a):
    functions = _load_functions(a.meta)
    instrs, _funcs, _watch = load_bodies(a.bodies)
    read = _pe_reader(a.exe)
    startup = _startup_union(a.index, a.exe, a.toml) if a.index else {}
    report = scan_census(read, functions, instrs, startup)
    if a.data_pointer:
        from pe import PEImage
        img = PEImage.from_file(a.exe)
        base = img.image_base
        secs = [(base + s.vaddr, base + s.vaddr + max(s.vsize, s.rawsize),
                 s.chars, s.name) for s in img.sections]
        reloc = {}
        for page, ents in img.relocations():
            for typ, off in ents:
                if typ != 3:
                    continue
                slot = base + page + off
                raw = read(slot, 4)
                if len(raw) == 4:
                    reloc[slot] = int.from_bytes(raw, "little")
        facts = rbt.Facts(secs, read, reloc, functions,
                          {pc: (row[0], row[1]) for pc, row in instrs.items()})
        for item in a.data_pointer:
            va_s, _, slot_s = item.partition(":")
            va = parse_va(va_s)
            if facts.is_exec(va):
                pass
            else:
                raise SystemExit(f"--data-pointer {va_s} is not executable")
            if slot_s:
                slots = [parse_va(slot_s)]
            else:
                slots = [s for s, v in reloc.items() if v == va]
            if not slots or any(reloc.get(slot) != va for slot in slots):
                raise SystemExit(f"--data-pointer {va_s}: no HIGHLOW "
                                 "relocation in the image points at it")
            report.append(scan_data_pointer(facts, instrs, startup, va, slots))
    _write(a.out, report)
    hist = {}
    for r in report:
        hist[(r["class"], r["needs_entry"])] = hist.get((r["class"],
                                                         r["needs_entry"]), 0) + 1
    print(f"recover_shared_tails scan: {len(report)} cross-body interior "
          f"targets -> {a.out}")
    for (c, nb), n in sorted(hist.items()):
        print(f"  {c:28s} needs_entry={str(nb):5s} {n}")
    for r in report:
        if r["needs_entry"]:
            print(f"  needs entry: {r['target']} {r.get('shape', [])} from "
                  f"{','.join(r.get('branchers', r.get('referenced_from', [])))} "
                  f"stages={','.join(r['startup_stages'])}")
    return 0


# --------------------------------------------------------------- request --

SCHEMA = "d2r-shared-tail/2"


def build_request(report):
    tails = sorted((r for r in report if r.get("needs_entry")
                    and r.get("class") == "shared_tail"),
                   key=lambda r: parse_va(r["target"]))
    dataseeds = sorted((r for r in report if r.get("needs_entry")
                        and r.get("class") == "data_pointer_fallback"),
                       key=lambda r: parse_va(r["target"]))
    evidence = {}
    for r in tails:
        evidence[r["target"]] = {
            "owner": r["owner"], "branchers": r["branchers"],
            "stages": r["startup_stages"], "closure": r["closure"],
            "shape": r["shape"],
            "branches": [b["from"] for b in r["branches"]]}
    data = {}
    for r in dataseeds:
        data[r["target"]] = {
            "slots": [e["slot"] for e in r["evidence"]],
            "stages": r["startup_stages"], "closure": r["closure"],
            "referenced_from": r["referenced_from"]}
    return {"schema": SCHEMA, "tail_entries": [r["target"] for r in tails],
            "evidence": evidence,
            "data_pointer_seeds": [r["target"] for r in dataseeds],
            "data_pointer_evidence": data}


def validate_request(req, entries=None):
    if not isinstance(req, dict) or req.get("schema") not in (
            "d2r-shared-tail/1", SCHEMA):
        raise ValueError(f"not a {SCHEMA} request")
    tails = req.get("tail_entries")
    if not isinstance(tails, list):
        raise ValueError("tail_entries must be a list")
    dataseeds = req.get("data_pointer_seeds", [])
    if not isinstance(dataseeds, list):
        raise ValueError("data_pointer_seeds must be a list")
    addresses = [parse_va(k) for k in tails + dataseeds]
    if len(addresses) != len(set(addresses)):
        raise ValueError("duplicate requested address")
    if any(k != hx(parse_va(k)) for k in tails + dataseeds):
        raise ValueError("request addresses must use canonical 0x00000000 spelling")
    ev = req.get("evidence")
    if not isinstance(ev, dict) or set(ev) != set(tails):
        raise ValueError("evidence must cover exactly tail_entries")
    dev = req.get("data_pointer_evidence", {})
    if set(dev) != set(dataseeds):
        raise ValueError("data_pointer_evidence must cover exactly "
                         "data_pointer_seeds")
    for k in tails:
        va = parse_va(k)
        if va in (entries or {}):
            raise ValueError(f"tail entry {k} is already a function entry")
        e = ev[k]
        if not isinstance(e, dict) or not e.get("branchers"):
            raise ValueError(f"tail entry {k} needs brancher evidence")
        if e.get("closure") not in ("return", "entry"):
            raise ValueError(f"tail entry {k} lacks a closed tail proof")
        for b in e["branchers"]:
            parse_va(b)
    for k in dataseeds:
        va = parse_va(k)
        if va in (entries or {}):
            raise ValueError(f"data-pointer seed {k} is already a function "
                             "entry")
        e = dev[k]
        if not isinstance(e, dict) or not e.get("slots"):
            raise ValueError(f"data-pointer seed {k} needs evidence slots")
        if e.get("closure") not in ("return", "entry", "unowned"):
            raise ValueError(f"data-pointer seed {k} lacks a closed body "
                             "proof")
        for s in e["slots"]:
            parse_va(s)
    if set(tails) & set(dataseeds):
        raise ValueError("an address cannot be both a tail entry and a "
                         "data-pointer seed")
    return req


def cmd_request(a):
    report = json.loads(Path(a.report).read_text())
    req = validate_request(build_request(report))
    _write(a.out, req)
    print(f"recover_shared_tails request: {len(req['tail_entries'])} tail "
          f"entries, {len(req.get('data_pointer_seeds', []))} data-pointer "
          f"seeds -> {a.out}")
    for k in req["tail_entries"]:
        e = req["evidence"][k]
        print(f"  {k} in {e['owner']} from {','.join(e['branchers'])} "
              f"({','.join(e['stages'])}) closure={e['closure']}")
    for k in req.get("data_pointer_seeds", []):
        e = req["data_pointer_evidence"][k]
        print(f"  {k} via {','.join(e['slots'])} from "
              f"{','.join(e['referenced_from'])} ({','.join(e['stages'])}) "
              f"closure={e['closure']}")
    return 0


# ------------------------------------------------------------- postscript --

POSTSCRIPT = '''\
# Generated by tools/recomp/recover_shared_tails.py postscript — PRIVATE.
# Seeds shared-tail entries of a validated d2r-shared-tail/2 request on
# top of the canonical seed replay, then runs the tracked
# tools/ghidra/seed_functions.py path (seed, analyzeChanges, fresh-path
# export) unchanged. Never writes canonical build/ghidra/ references.
import json
from pathlib import Path

ROOT = Path({root!r})
REQUEST = {request!r}
BASE_SEEDS = {base_seeds!r}   # seed map the canonical generation replayed
SEED = ROOT / "tools" / "ghidra" / "seed_functions.py"

g = dict(globals())
g["__name__"] = "d2r_seed_functions"
g["__file__"] = str(SEED)
exec(compile(SEED.read_text(), str(SEED), "exec"), g)

args = list(getScriptArgs())   # META JSONL SUMMARY (seeds file written here)
req = json.loads(Path(REQUEST).read_text())
merged = dict(json.loads(Path(BASE_SEEDS).read_text())) if BASE_SEEDS else {{}}
n_new = 0
for k, ev in req["evidence"].items():
    merged.setdefault(k, [])
    merged[k] = sorted(set(merged[k]) | set(ev["branchers"]))
    n_new += 1
for k, ev in req.get("data_pointer_evidence", {{}}).items():
    merged.setdefault(k, [])
    merged[k] = sorted(set(merged[k]) | set(ev["slots"]))
    n_new += 1
if not n_new:
    raise ValueError("no new seeds; use a fresh request")
seeds_path = Path(args[0]).parent / "shared_tail_seeds.json"
if seeds_path.exists():
    raise ValueError("use a fresh generation directory: " + str(seeds_path))
seeds_path.write_text(json.dumps(merged, sort_keys=True) + "\\n")
print("d2r-tail: %d tail entries over %d total seeds" % (n_new, len(merged)))
# Capture actual runtime identity on FUTURE authorized generations only.
# The invoking headless command must also retain its full console log.
import hashlib
from ghidra.framework import Application

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

provenance = {{
    "ghidra_version": str(Application.getApplicationVersion()),
    "ghidra_install": str(Application.getInstallationDirectory()),
    "request_sha256": sha(REQUEST),
    "base_seeds_sha256": sha(BASE_SEEDS) if BASE_SEEDS else None,
    "seed_script_sha256": sha(SEED),
    "export_script_sha256": sha(ROOT / "tools/ghidra/export_pcode_jsonl.py"),
    "meta_script_sha256": sha(ROOT / "tools/ghidra/export_meta.py"),
    "program_name": str(currentProgram.getName()),
    "language_id": str(currentProgram.getLanguageID()),
    "headless_log": "required separately from invoking command"
}}
provenance_path = Path(args[0]).parent / "generation_provenance.json"
if provenance_path.exists():
    raise ValueError("refusing to replace generation provenance")
provenance_path.write_text(json.dumps(provenance, indent=2) + "\\n")
g["main"]([str(seeds_path)] + args, currentProgram, monitor, analyzeChanges)
'''


def cmd_postscript(a):
    root = Path(__file__).resolve().parents[2]
    req_path = Path(a.request).resolve()
    validate_request(json.loads(req_path.read_text()))
    out = Path(a.out).resolve()
    if not any(out.is_relative_to(root / d) for d in ("build", "priv")):
        raise SystemExit("post-script must be written under build/ or priv/")
    out.parent.mkdir(parents=True, exist_ok=True)
    base = ""
    if a.base_seeds:
        base_path = Path(a.base_seeds).resolve()
        doc = json.loads(base_path.read_text())
        if not isinstance(doc, dict):
            raise SystemExit("--base-seeds must be a codeptrs evidence map")
        for k, ev in doc.items():
            parse_va(k)
            [parse_va(x) for x in ev]
        base = str(base_path)
    out.write_text(POSTSCRIPT.format(root=str(root), request=str(req_path),
                                     base_seeds=base))
    print(f"recover_shared_tails postscript -> {out}")
    return 0


# -------------------------------------------------------------- validate --

def _tail_terminal_ok(w_ops, new_i, entries, read):
    if not w_ops or read is None or entries is None:
        return False
    if any(op["op"] == "PCODEFAIL" for op in w_ops):
        return False
    grouped = {}
    for op in w_ops:
        grouped.setdefault(op["pc"], []).append(op)
    # Inspect disconnected machine blocks as well as every op in each block.
    return all(walk_closure(read, new_i, entries, pc, grouped)[0] in ("return", "entry")
               for pc in grouped)


def _pe_facts(exe, functions, instrs):
    from pe import PEImage
    image = PEImage.from_file(exe)
    read = _pe_reader(exe)
    reloc = {}
    for page, ents in image.relocations():
        for typ, off in ents:
            if typ == 3:
                slot = image.image_base + page + off
                raw = read(slot, 4)
                if len(raw) == 4:
                    reloc[slot] = int.from_bytes(raw, "little")
    sections = [(image.image_base + s.vaddr,
                 image.image_base + s.vaddr + max(s.vsize, s.rawsize),
                 s.chars, s.name) for s in image.sections]
    return rbt.Facts(sections, read, reloc, functions,
                     {pc: (r[0], r[1]) for pc, r in instrs.items()})


def _data_seed_check(e, w, row, base_i, new_i, facts):
    """Prove an entire bounded gap, not a caller-supplied PC allowlist."""
    import bisect
    pcs = sorted(base_i)
    i = bisect.bisect_left(pcs, e)
    if i == 0 or i == len(pcs) or base_i[pcs[i - 1]][0] != e:
        raise ValueError("data seed does not begin at a bounded base gap")
    end = pcs[i]
    if not 0 < end - e <= 256 or row["size"] != end - e:
        raise ValueError("data seed must cover exactly the bounded gap (max 256 bytes)")
    for entry, (_, size, _) in facts.functions.items():
        if entry < end and e < entry + size:
            raise ValueError("data gap overlaps base function extent")
    seed_pcs = sorted({op["pc"] for op in w["ops"]})
    cursor = e
    for pc in seed_pcs:
        if pc != cursor or pc not in new_i or new_i[pc][1] != e:
            raise ValueError("data body is disconnected or has wrong ownership")
        cursor = new_i[pc][0]
        if cursor > end or not all(facts.is_exec(x) for x in range(pc, cursor)):
            raise ValueError("data body escapes executable gap")
    if cursor != end:
        raise ValueError("data body does not cover full gap")
    return set(seed_pcs)


def cmd_validate(a):
    req = validate_request(json.loads(Path(a.request).read_text()))
    docs = [json.loads(Path(p).read_text()) for p in (a.base_bodies, a.bodies)]
    problems = []
    if any(d.get("schema") != BODY_SCHEMA for d in docs):
        print("problem: regenerate body maps with complete semantic schema " + BODY_SCHEMA)
        return 1
    if not a.meta or not a.exe or not getattr(a, "base_meta", None):
        print("problem: validation requires --base-meta, --meta and --exe")
        return 1
    for d in docs:
        problems.extend(d["errors"])
    if problems:
        print("problem: invalid body maps: " + "; ".join(problems[:20]))
        return 1
    base_i, base_f, _ = load_bodies(a.base_bodies)
    new_i, new_f, watch = load_bodies(a.bodies)
    base_meta, new_meta = [json.loads(Path(p).read_text())
                           for p in (a.base_meta, a.meta)]
    bm, nm = [{hx(f["entry"]): f for f in m["functions"]}
              for m in (base_meta, new_meta)]
    for m, fs, records in ((base_meta, base_f, bm), (new_meta, new_f, nm)):
        exported = {k for k, f in records.items() if not f["is_thunk"]}
        if len(records) != len(m["functions"]) or exported != set(fs):
            problems.append("metadata function entries differ from body entries")
        if m.get("function_count", len(records)) != len(records):
            problems.append("metadata function_count mismatch")
        for k in set(records) & set(fs):
            if any(records[k][field] != fs[k][field] for field in ("size", "name")):
                problems.append(f"metadata/body mismatch at {k}")
    def global_meta(m):
        return {k: v for k, v in m.items() if k not in ("functions", "function_count")}
    if global_meta(base_meta) != global_meta(new_meta):
        problems.append("generation metadata changed outside function inventory")
    tails = {parse_va(k) for k in req["tail_entries"]}
    data = {parse_va(k) for k in req.get("data_pointer_seeds", [])}
    seeds = tails | data
    containers = {parse_va(ev["owner"]) for ev in req["evidence"].values()}
    if seeds & {parse_va(k) for k in base_f}:
        problems.append("requested seed is already a base entry")
    if set(base_f) - set(new_f):
        problems.append("lost base functions")
    if set(new_f) - set(base_f) != {hx(e) for e in seeds}:
        problems.append("new function set differs from requested seeds")
    if set(nm) - set(bm) != {hx(e) for e in seeds} or set(bm) - set(nm):
        problems.append("metadata inventory differs outside requested entries")
    for k in set(bm) & set(nm):
        if parse_va(k) not in containers and bm[k] != nm[k]:
            problems.append(f"base function metadata changed: {k}")
    for k in set(base_f) & set(new_f):
        if parse_va(k) not in containers:
            if base_f[k]["hash"] != new_f[k]["hash"] or bm.get(k) != nm.get(k):
                problems.append(f"body or metadata changed outside request: {k}")
        else:
            # Container metadata may change only its measured body size and
            # op count, and calls reassigned with the owned instruction suffix.
            for records, ignored in (([base_f[k]["metadata"], new_f[k]["metadata"]],
                                      {"size", "op_count", "calls"}),
                                     ([bm.get(k, {}), nm.get(k, {})], {"size"})):
                stripped = [{x: v for x, v in r.items() if x not in ignored} for r in records]
                if set(records[0]) != set(records[1]) or stripped[0] != stripped[1]:
                    problems.append(f"unapproved container metadata change: {k}")
            children = [hx(t) for t in tails if parse_va(req["evidence"][hx(t)]["owner"]) == parse_va(k)]
            if all(c in new_f for c in children):
                family = [new_f[c] for c in [k] + children]
                if sum(f["size"] for f in family) != base_f[k]["size"] or \
                   sum(f["ops"] for f in family) != base_f[k]["ops"]:
                    problems.append(f"container size/op coverage changed: {k}")
                original_calls = set(base_f[k]["metadata"].get("calls", []))
                for child in [k] + children:
                    expected_calls = sorted({target
                        for pc, targets in base_f[k]["call_sites"].items()
                        if int(pc) in new_i and new_i[int(pc)][1] == parse_va(child)
                        for target in targets if target in original_calls})
                    if new_f[child]["metadata"].get("calls", []) != expected_calls:
                        problems.append(f"calls not reassigned with instructions: {child}")
    functions = {f["entry"]: (f["name"], f["size"], f["is_thunk"])
                 for f in new_meta["functions"]}
    base_functions = {f["entry"]: (f["name"], f["size"], f["is_thunk"])
                      for f in base_meta["functions"]}
    entries = {e for e, f in functions.items() if not f[2]}
    facts = _pe_facts(a.exe, base_functions, base_i)
    read = facts.read
    added = set(new_i) - set(base_i)
    allowed = set()
    for e in sorted(seeds):
        k = hx(e)
        row, w = new_f.get(k), watch.get(k)
        if not row or not w or not w["ops"]:
            problems.append(f"seed {k} missing watched body")
            continue
        if func_digest(w) != row["hash"] or w["entry"] != e:
            problems.append(f"watched body differs from hashed body: {k}")
        if e not in entries or w["ops"][0]["pc"] != e:
            problems.append(f"seed {k} is thunk/missing entry/incorrect start")
        if not _tail_terminal_ok(w["ops"], new_i, entries, read):
            problems.append(f"seed {k} lacks all-path terminal proof")
        if row["size"] != sum(new_i[pc][0] - pc for pc in {op["pc"] for op in w["ops"]}):
            problems.append(f"seed {k} size differs from instruction coverage")
        if w.get("jumptables"):
            problems.append(f"seed {k} has unsupported jump-table metadata")
        if e in tails:
            owner = parse_va(req["evidence"][k]["owner"])
            if any(op["pc"] not in base_i or base_i[op["pc"]][1] != owner
                   or new_i[op["pc"]][1] != e for op in w["ops"]):
                problems.append(f"tail {k} did not take exclusive ownership from its container")
        else:
            try:
                direct_calls = sorted({op["inputs"][0]["offset"]
                    for op in w["ops"] if op["op"] == "CALL" and op.get("inputs")
                    and op["inputs"][0].get("space") in ("const", "ram")
                    and facts.section_chars(op["inputs"][0]["offset"])})
                if w.get("calls", []) != direct_calls:
                    raise ValueError("data seed call metadata differs from its ops")
                allowed |= _data_seed_check(e, w, row, base_i, new_i, facts)
                ev = req["data_pointer_evidence"][k]
                rec = scan_data_pointer(facts, base_i, {}, e,
                                        [parse_va(s) for s in ev["slots"]])
                if set(rec["referenced_from"]) != set(ev.get("referenced_from", [])):
                    raise ValueError("data evidence owner mismatch")
            except ValueError as error:
                problems.append(f"data seed {k}: {error}")
    if added != allowed or set(base_i) - set(new_i):
        problems.append("instruction set differs outside proven data gaps")
    deltas, moved = {}, 0
    for pc in set(base_i) & set(new_i):
        old, new = base_i[pc], new_i[pc]
        old_sem, new_sem = docs[0]["semantics"][str(pc)], docs[1]["semantics"][str(pc)]
        if (old[0], old[2:]) != (new[0], new[2:]) or old_sem[0] != new_sem[0]:
            problems.append(f"instruction semantic change at {hx(pc)}")
            break
        delta = new_sem[1] - old_sem[1]
        if old[1] == new[1]:
            if delta:
                problems.append(f"unmoved instruction seq changed at {hx(pc)}")
                break
        elif new[1] not in tails or old[1] != parse_va(req["evidence"][hx(new[1])]["owner"]):
            problems.append(f"unapproved instruction ownership change at {hx(pc)}")
            break
        else:
            moved += 1
            deltas.setdefault(new[1], set()).add(delta)
    if any(len(v) != 1 for v in deltas.values()):
        problems.append("inconsistent sequence rebasing within moved tail")
    before = {r["target"] for r in scan_census(read, base_functions, base_i)}
    after = {r["target"] for r in scan_census(read, functions, new_i)}
    expected = before - {hx(e) for e in seeds}
    if after != expected:
        problems.append(f"re-census mismatch: new={sorted(after - expected)} missing={sorted(expected - after)}")
    print(f"  conservation: {moved} moved, {len(added)} added; sequence deltas "
          f"{ {hx(k): sorted(v) for k, v in sorted(deltas.items())} }")
    print(f"  re-census: {len(after)} remaining targets: {sorted(after)}")
    print(f"recover_shared_tails validate: {len(problems)} problems")
    for problem in problems:
        print("  problem:", problem)
    return int(bool(problems))


def _write(path, obj):
    rbt._write(path, obj)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("bodies")
    s.add_argument("pcode")
    s.add_argument("--watch", help="comma-separated entries to keep whole")
    s.add_argument("-o", "--out", required=True)
    s.set_defaults(fn=cmd_bodies)
    s = sub.add_parser("scan")
    s.add_argument("--meta", required=True)
    s.add_argument("--exe", required=True)
    s.add_argument("--bodies", required=True)
    s.add_argument("--index", help="boot_trace index for startup stages")
    s.add_argument("--toml", default="metadata/boot/boot_path.toml")
    s.add_argument("--data-pointer", action="append", default=[],
                   metavar="VA[:SLOT]",
                   help="also classify a runtime-measured data-referenced "
                        "code address (HIGHLOW evidence slot inferred from "
                        "the relocation table when omitted)")
    s.add_argument("-o", "--out", required=True)
    s.set_defaults(fn=cmd_scan)
    s = sub.add_parser("request")
    s.add_argument("--report", required=True)
    s.add_argument("-o", "--out", required=True)
    s.set_defaults(fn=cmd_request)
    s = sub.add_parser("postscript")
    s.add_argument("--request", required=True)
    s.add_argument("--base-seeds")
    s.add_argument("-o", "--out", required=True)
    s.set_defaults(fn=cmd_postscript)
    s = sub.add_parser("validate")
    s.add_argument("--request", required=True)
    s.add_argument("--base-meta")
    s.add_argument("--base-bodies", required=True)
    s.add_argument("--bodies", required=True)
    s.add_argument("--meta")
    s.add_argument("--exe")
    s.set_defaults(fn=cmd_validate)
    a = p.parse_args(argv)
    return a.fn(a)


if __name__ == "__main__":
    sys.exit(main())
