#!/usr/bin/env python3
"""recover_boot_targets.py — classify residual code pointers and non-jump
thunks left after relocation seeding, and prepare (never promote) a private
recovery generation.

The seeded canonical export still leaves two kinds of gaps that
`boot_trace.py` can only report:

* residual relocated code pointers (`boot_trace.py codeptrs` output) whose
  target is not a function entry — SEH4 scope-table filters/handlers, labels
  inside exported bodies, or code no function owns;
* metadata thunks whose body is not a single `jmp [iat]` / `jmp rel32`
  (Ghidra marks a function as a thunk when it *ends* in a jump to another
  function, even if earlier instructions change registers). Those have no
  exported P-code, so callers dead-end.

Subcommands:
    instrs   <pcode.jsonl> -o instrs.json
             (pc -> [next, owner entry] map of every exported instruction;
             the expensive 800 MB pass, cached once per generation)
    classify --meta M --instrs I --exe PE --index IDX --toml BOOT
             --remaining R [-o report.json]
             (per residual target: evidence-slot role, SEH4 scope-table
             membership, owning body, startup reachability, needs_body)
    thunks   --meta M --exe PE --index IDX [-o thunks.json]
             (metadata thunks that boot_trace cannot decode as a pure jump;
             shape of the tail jump, callers, needs_body)
    seeds    --report R --thunks T [--meta M --exe PE] -o seeds.json
             (d2r-boot-recovery/2 request: seed entries, thunks to
             re-create as ordinary functions, pending interior entries and
             blocked needs_body records with reasons; exit 2 when anything
             is pending or blocked)
    postscript --request seeds.json [--meta M --exe PE] [--base-seeds S]
             -o build/.../recover_and_export.py
             (private Ghidra post-script with the request embedded: preflight
             without mutation, one transaction for un-thunk + seeding +
             analysis that is aborted on any failure, request assertions,
             then the tracked tools/ghidra/seed_functions.py export steps)
    validate --base-meta M0 --base-pcode P0 --meta M1 --pcode P1
             --request seeds.json [--exe PE]
             (fail-closed conservation gate for a private generation: exact
             metadata header, function records and body records of the base
             generation, plus only the deltas the request approves)

Facts only. Generated reports, instruction maps, post-scripts and exports
belong under ignored build/ or priv/ (docs/FLEET.md rule 3); nothing here
promotes a generation or edits canonical build/ghidra/ references.
"""
from __future__ import annotations

import argparse
import bisect
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

SEH4_HEADER = 16        # GS/EH cookie offset fields before the records
SEH4_RECORD = 12        # EnclosingLevel, FilterFunc, HandlerFunc
SEH4_MAX_RECORDS = 32
SEH4_TOP_LEVEL = 0xFFFFFFFE
EXEC = 0x20000000
ROOT = Path(__file__).resolve().parents[2]


def hx(v):
    return f"0x{v:08x}"


def parse_va(value):
    """Strict address parser for request/report files: int or 0x-hex."""
    if isinstance(value, bool):
        raise ValueError("boolean is not an address")
    if isinstance(value, int):
        va = value
    elif isinstance(value, str) and re.fullmatch(r"0[xX][0-9a-fA-F]+", value):
        va = int(value, 16)
    else:
        raise ValueError(f"address must be an int or 0x hex string: {value!r}")
    if not 0 <= va < 1 << 32:
        raise ValueError(f"address outside 32-bit range: {value!r}")
    return va


# ------------------------------------------------------------------ facts --

class Facts:
    """Everything classification needs, as plain data, so tests can build it
    synthetically: sections [(lo, hi, chars, name)], read(va, n) -> bytes,
    reloc_all {slot: value} for every HIGHLOW relocation with file bytes,
    functions {entry: (name, size, is_thunk)}, instrs
    {pc: (next, owner_entry)}."""

    def __init__(self, sections, read, reloc_all, functions, instrs,
                 jumptables=None):
        self.jumptables = dict(jumptables or {})    # BRANCHIND pc -> (resolved, n)
        self.sections = sorted(sections)
        self.read = read
        self.reloc_all = dict(reloc_all)
        self.reloc_operands = {s: v for s, v in self.reloc_all.items()
                               if self.section_chars(s) & EXEC}
        self.functions = dict(functions)
        self.instrs = dict(instrs)
        self._ipcs = sorted(self.instrs)
        self._entries = sorted(e for e, f in self.functions.items() if not f[2])
        self._by_value = {}
        for slot, v in self.reloc_operands.items():
            self._by_value.setdefault(v, []).append(slot)

    def section_chars(self, va):
        for lo, hi, chars, _name in self.sections:
            if lo <= va < hi:
                return chars
        return 0

    def section(self, va):
        for lo, hi, chars, name in self.sections:
            if lo <= va < hi:
                return name, chars
        return None, 0

    def is_exec(self, va):
        return bool(self.section(va)[1] & EXEC)

    def word(self, va):
        raw = self.read(va, 4)
        if len(raw) != 4:
            raise ValueError(f"short read at {hx(va)}")
        return int.from_bytes(raw, "little")

    def instr_containing(self, va):
        """(pc, next, owner) of the exported instruction covering va."""
        i = bisect.bisect_right(self._ipcs, va) - 1
        if i < 0:
            return None
        pc = self._ipcs[i]
        nxt, owner = self.instrs[pc]
        return (pc, nxt, owner) if pc <= va < nxt else None

    def prev_function(self, va):
        i = bisect.bisect_right(self._entries, va) - 1
        if i < 0:
            return None
        e = self._entries[i]
        name, size, _ = self.functions[e]
        return e, name, size


def _sib_disp32(modrm, sib):
    """ModRM mod=00 r/m=100 with SIB base=101: [index*scale + disp32]."""
    return modrm & 0xC7 == 0x04 and sib & 0x07 == 0x05


def operand_role(facts, insn_pc, slot):
    """Name the instruction shape holding a relocated 32-bit operand. Only
    shapes MSVC uses to materialise a code address or index an inline
    switch table are named; anything else stays `other` (we do not guess)."""
    b = facts.read(insn_pc, max(1, slot - insn_pc))
    op = b[0] if b else None
    if op == 0x68 and slot == insn_pc + 1:
        return "push_imm32"
    if op is not None and 0xB8 <= op <= 0xBF and slot == insn_pc + 1:
        return "mov_reg_imm32"
    if op == 0xC7:
        return "mov_mem_imm32"
    # jmp dword [index*4 + table]  (FF /4)
    if op == 0xFF and slot == insn_pc + 3 and (b[1] >> 3) & 7 == 4 \
            and _sib_disp32(b[1], b[2]) and b[2] >> 6 == 2:
        return "jump_table_base"
    # movzx r32, byte [index + table]  (0F B6): SIB form or [reg + disp32]
    if b[:2] == b"\x0f\xb6":
        if slot == insn_pc + 4 and _sib_disp32(b[2], b[3]):
            return "byte_index_table"
        if slot == insn_pc + 3 and b[2] >> 6 == 2 and b[2] & 7 not in (4, 5):
            return "byte_index_table"
    return "other"


TABLE_ROLES = ("jump_table_base", "byte_index_table")


def unowned_region(facts, va):
    """[lo, hi) between the exported instructions around va; None if va is
    covered by an exported instruction."""
    if facts.instr_containing(va):
        return None
    i = bisect.bisect_right(facts._ipcs, va)
    lo = facts.instrs[facts._ipcs[i - 1]][0] if i else va
    hi = facts._ipcs[i] if i < len(facts._ipcs) else va + 1
    # Narrow to the code after the last int3 padding run before va: the
    # gap often also holds the previous function's trailing switch tables.
    raw = facts.read(lo, va - lo)
    k = raw.rfind(b"\xcc\xcc")
    if k >= 0:
        lo += k + 2
        while lo < va and facts.read(lo, 1) == b"\xcc":
            lo += 1
    return lo, hi


def region_references(facts, lo, hi):
    """References into [lo, hi) from outside it: relocated dwords anywhere
    in the image, and rel8/rel32 call/jmp/jcc in exported instructions."""
    refs = []
    for slot, v in facts.reloc_all.items():
        if lo <= v < hi and not lo <= slot < hi:
            ins = facts.instr_containing(slot)
            refs.append({"kind": "reloc", "from": hx(slot), "to": hx(v),
                         "owner": hx(ins[2]) if ins else None})
    for pc in facts._ipcs:
        nxt, owner = facts.instrs[pc]
        size = nxt - pc
        if size not in (2, 5, 6):
            continue
        b = facts.read(pc, size)
        tgt = None
        if size == 5 and b[0] in (0xE8, 0xE9):
            tgt = nxt + int.from_bytes(b[1:5], "little", signed=True)
        elif size == 2 and (b[0] == 0xEB or 0x70 <= b[0] <= 0x7F):
            tgt = nxt + int.from_bytes(b[1:2], "little", signed=True)
        elif size == 6 and b[0] == 0x0F and 0x80 <= b[1] <= 0x8F:
            tgt = nxt + int.from_bytes(b[2:6], "little", signed=True)
        if tgt is not None and lo <= (tgt & 0xFFFFFFFF) < hi:
            refs.append({"kind": "branch", "from": hx(pc), "to": hx(tgt & 0xFFFFFFFF),
                         "owner": hx(owner)})
    return refs


def seh4_membership(facts, slot):
    """If `slot` is the FilterFunc (+4) or HandlerFunc (+8) field of an SEH4
    scope-table record whose table base is pushed by a relocated
    `push imm32` in exported code, return the evidence; else None."""
    for k in range(SEH4_MAX_RECORDS):
        for field, off in (("filter", 4), ("handler", 8)):
            base = slot - SEH4_HEADER - SEH4_RECORD * k - off
            for op_slot in facts._by_value.get(base, ()):
                ins = facts.instr_containing(op_slot)
                if ins is None or operand_role(facts, ins[0], op_slot) != "push_imm32":
                    continue
                # every record up to k must carry a plausible EnclosingLevel
                ok = True
                for j in range(k + 1):
                    lvl = facts.word(base + SEH4_HEADER + SEH4_RECORD * j)
                    if not (lvl == SEH4_TOP_LEVEL or lvl < j):
                        ok = False
                        break
                if ok:
                    return {"table": hx(base), "record": k, "field": field,
                            "pushed_by": hx(ins[0]), "owner": hx(ins[2])}
    return None


def classify_target(facts, target, slots, startup):
    """startup: {function entry: stage id} for the declared boot slice."""
    rec = {"target": hx(target), "evidence": [], "roles": []}
    referencing = set()
    for slot in sorted(slots):
        sec, chars = facts.section(slot)
        ev = {"slot": hx(slot), "section": sec}
        if chars & EXEC:
            ins = facts.instr_containing(slot)
            if ins is None:
                ev["role"] = "code_operand_unexported"
                lo, hi = unowned_region(facts, slot)
                refs = region_references(facts, lo, hi)
                ev["region"] = [hx(lo), hx(hi)]
                ev["region_refs"] = refs
                referencing.update(parse_va(r["owner"]) for r in refs if r["owner"])
            else:
                ev["role"] = operand_role(facts, ins[0], slot)
                ev["insn"] = hx(ins[0])
                if ev["role"] == "jump_table_base" and facts.jumptables:
                    jt = facts.jumptables.get(ins[0])
                    ev["branchind_targets"] = jt[1] if jt and jt[0] else 0
                ev["owner"] = hx(ins[2])
                referencing.add(ins[2])
        else:
            seh = seh4_membership(facts, slot)
            if seh:
                ev["role"] = "seh4_" + seh["field"]
                ev.update(seh)
                referencing.add(parse_va(seh["owner"]))
            else:
                ev["role"] = "data_pointer"
        rec["evidence"].append(ev)
        rec["roles"].append(ev["role"])
    rec["roles"] = sorted(set(rec["roles"]))
    ins = facts.instr_containing(target)
    if ins and ins[0] == target:
        rec["body"] = "interior_label"
        rec["owner"] = hx(ins[2])
    elif ins:
        rec["body"] = "mid_instruction"
        rec["owner"] = hx(ins[2])
    else:
        rec["body"] = "unexported"
    pf = facts.prev_function(target)
    if pf:
        e, name, size = pf
        rec["prev_function"] = {"entry": hx(e), "name": name,
                                "gap": target - (e + size)}
    pad = facts.read(target - 1, 1)
    rec["preceded_by_padding"] = bool(pad) and pad[0] in (0xCC, 0x90, 0xC3)
    rec["referenced_from"] = [hx(v) for v in sorted(referencing)]
    stages = sorted({startup[v] for v in referencing if v in startup})
    rec["startup_stages"] = stages
    seh_only = rec["roles"] and all(r.startswith("seh4_") for r in rec["roles"])
    tables = rec["roles"] and all(r in TABLE_ROLES for r in rec["roles"])
    if seh_only:
        rec["class"] = "seh4_scope_entry"
    elif tables and rec["body"] == "unexported":
        # The operand is the base of an inline switch table: data in .text,
        # never a call/jump destination itself. Confirm the first entry.
        owners = {e["owner"] for e in rec["evidence"]}
        if "jump_table_base" in rec["roles"]:
            first = facts.word(target)
            ins = facts.instr_containing(first)
            rec["first_case"] = hx(first)
            rec["first_case_in_owner"] = bool(ins) and ins[0] == first \
                and hx(ins[2]) in owners
        else:
            rec["first_case_in_owner"] = None    # byte index table: no code
        rec["class"] = "inline_switch_table"
    elif rec["roles"] == ["code_operand_unexported"]:
        rec["class"] = "unowned_code_region"
    elif rec["body"] == "unexported":
        rec["class"] = "unowned_code"
    else:
        rec["class"] = "interior_entry"
    # A dispatch target needs its own callable body when startup-reachable
    # code materialises its address for something other than exception
    # dispatch (boot policy: guest __except dispatch = log + trap, BOOT §1).
    rec["needs_body"] = bool(stages) and rec["class"] not in (
        "seh4_scope_entry", "inline_switch_table")
    return rec


def classify(facts, remaining, startup):
    out = []
    for key in sorted(remaining, key=parse_va):
        slots = [parse_va(s) for s in remaining[key]]
        out.append(classify_target(facts, parse_va(key), slots, startup))
    return out


def classify_thunk(facts, entry, name, size, callers, startup):
    """Describe a metadata thunk that is not a pure FF25/E9 jump. We only
    recognise a body that *ends* in `jmp rel8/rel32` to an exported entry;
    the instructions before it are not decoded here, so the record never
    claims register/stack neutrality."""
    body = facts.read(entry, size)
    rec = {"entry": hx(entry), "name": name, "size": size,
           "bytes_len": len(body),
           "callers": [hx(c) for c in sorted(callers)]}
    tail = None
    if size >= 2 and body[-2] == 0xEB:
        tail = ("jmp_rel8", entry + size + int.from_bytes(body[-1:], "little", signed=True))
    elif size >= 5 and body[-5] == 0xE9:
        tail = ("jmp_rel32", (entry + size + int.from_bytes(body[-4:], "little", signed=True))
                & 0xFFFFFFFF)
    if tail:
        rec["tail"] = tail[0]
        rec["tail_target"] = hx(tail[1])
        rec["tail_target_exported"] = tail[1] in facts.functions and \
            not facts.functions[tail[1]][2]
        rec["prefix_bytes"] = size - (2 if tail[0] == "jmp_rel8" else 5)
    else:
        rec["tail"] = "unrecognised"
        rec["prefix_bytes"] = None
    if rec["tail"] != "unrecognised" and rec["prefix_bytes"] == 0:
        rec["class"] = "pure_jump"          # boot_trace should already decode
    elif rec["tail"] != "unrecognised":
        rec["class"] = "prologue_then_tail_jump"
    else:
        rec["class"] = "unknown_shape"
    stages = sorted({startup[c] for c in callers if c in startup})
    rec["startup_stages"] = stages
    rec["needs_body"] = rec["class"] != "pure_jump" and bool(callers)
    return rec


REQUEST_SCHEMA = "d2r-boot-recovery/2"
REQUEST_KEYS = ("schema", "seeds", "unthunk", "interior_entries_pending",
                "blocked")
BLOCKED_KEYS = ("target", "class", "reason")
# needs_body classes that a recovery generation cannot act on directly.
BLOCK_REASONS = {
    "unowned_code_region": "the relocated operand is switch-table data "
    "inside code that no function owns; seed the region's entry only after "
    "it is proven, never the table address",
}


def canonical_va(value):
    """Request addresses are 0x hex strings, never ints: request keys are
    JSON strings and the post-script parses them with int(text, 16).
    Returns the hx() spelling so duplicates are detected."""
    if not isinstance(value, str):
        raise ValueError(f"request addresses must be 0x hex strings: {value!r}")
    return hx(parse_va(value))


def build_request(report, thunks):
    """Recovery request for a private generation. Every needs_body record
    becomes work or a stated blocker, never nothing: unexported targets are
    seeds, labels inside bodies stay pending, other classes are blocked
    with a reason. Non-jump thunks are re-created as ordinary functions so
    the exporter emits them."""
    seen = {}

    def claim(value, where):
        va = canonical_va(value)
        if va in seen:
            raise ValueError(f"{va} occurs twice ({seen[va]}, {where})")
        seen[va] = where
        return va
    seeds, interior, blocked = {}, [], []
    for r in report:
        if not isinstance(r.get("needs_body"), bool):
            raise ValueError(f"report record {r.get('target')!r} lacks a boolean needs_body")
        target = claim(r["target"], "report")
        if not r["needs_body"]:
            continue
        cls = r.get("class")
        slots = sorted({canonical_va(e["slot"]) for e in r.get("evidence", [])},
                       key=parse_va)
        if cls == "unowned_code" and slots:
            seeds[target] = slots
        elif cls == "interior_entry":
            interior.append(target)
        else:
            reason = BLOCK_REASONS.get(cls) if slots else "no evidence slot"
            blocked.append({"target": target, "class": str(cls),
                            "reason": reason or "no recovery rule for this class"})
    unthunk = []
    for t in thunks:
        if not isinstance(t.get("needs_body"), bool):
            raise ValueError(f"thunk record {t.get('entry')!r} lacks a boolean needs_body")
        entry = claim(t["entry"], "thunks")
        if t["needs_body"]:
            unthunk.append(entry)
    return {"schema": REQUEST_SCHEMA, "seeds": seeds,
            "unthunk": sorted(unthunk, key=parse_va),
            "interior_entries_pending": sorted(interior, key=parse_va),
            "blocked": sorted(blocked, key=lambda b: parse_va(b["target"]))}


def validate_request(req, facts=None):
    """Strict schema check; returns the canonical request. With facts,
    seeds must be file-backed executable non-entries outside every exported
    instruction the facts know about, and every evidence slot must be a
    HIGHLOW relocation holding the seed; unthunk entries must be executable
    metadata thunks."""
    if not isinstance(req, dict) or req.get("schema") != REQUEST_SCHEMA:
        raise ValueError(f"not a {REQUEST_SCHEMA} request")
    if set(req) != set(REQUEST_KEYS):
        raise ValueError(f"request keys must be exactly {', '.join(REQUEST_KEYS)}")
    owner = {}

    def claim(value, where):
        va = canonical_va(value)
        if va in owner:
            raise ValueError(f"{va} listed twice ({owner[va]}, {where})")
        owner[va] = where
        return va
    seeds = req["seeds"]
    if not isinstance(seeds, dict):
        raise ValueError("seeds must be an object of target -> evidence slots")
    canon_seeds = {}
    for k, ev in seeds.items():
        if not isinstance(k, str):
            raise ValueError("seed keys must be 0x hex strings")
        va = claim(k, "seeds")
        if not isinstance(ev, list) or not ev:
            raise ValueError(f"seed {k} needs a nonempty evidence-slot list")
        slots = [canonical_va(s) for s in ev]
        if len(set(slots)) != len(slots):
            raise ValueError(f"seed {k} repeats an evidence slot")
        canon_seeds[va] = sorted(slots, key=parse_va)
    out = {"schema": REQUEST_SCHEMA,
           "seeds": dict(sorted(canon_seeds.items(), key=lambda kv: parse_va(kv[0])))}
    for key in ("unthunk", "interior_entries_pending"):
        vals = req[key]
        if not isinstance(vals, list):
            raise ValueError(f"{key} must be a list")
        out[key] = sorted((claim(v, key) for v in vals), key=parse_va)
    blocked = req["blocked"]
    if not isinstance(blocked, list):
        raise ValueError("blocked must be a list")
    out["blocked"] = []
    for b in blocked:
        if not isinstance(b, dict) or set(b) != set(BLOCKED_KEYS):
            raise ValueError(f"blocked entries need exactly {', '.join(BLOCKED_KEYS)}")
        if not all(isinstance(b[k], str) and b[k] for k in ("class", "reason")):
            raise ValueError("blocked class and reason must be nonempty strings")
        out["blocked"].append(dict(b, target=claim(b["target"], "blocked")))
    out["blocked"].sort(key=lambda b: parse_va(b["target"]))
    if facts is not None:
        for k in list(out["seeds"]) + out["unthunk"]:
            if not facts.is_exec(parse_va(k)):
                raise ValueError(f"{k} is outside executable memory")
        for k, slots in out["seeds"].items():
            va = parse_va(k)
            if va in facts.functions:
                raise ValueError(f"seed {k} is already a function entry")
            if not facts.read(va, 1):
                raise ValueError(f"seed {k} has no file-backed bytes")
            if facts.instr_containing(va):
                raise ValueError(f"seed {k} lies inside an exported instruction; "
                                 "that is an interior entry, not a seed")
            for s in slots:
                if facts.reloc_all.get(parse_va(s)) != va:
                    raise ValueError(f"seed {k}: evidence slot {s} is not a "
                                     f"HIGHLOW relocation holding {k}")
        for k in out["unthunk"]:
            f = facts.functions.get(parse_va(k))
            if f is None or not f[2]:
                raise ValueError(f"unthunk {k} is not a metadata thunk")
    return out


def _request_body(bodies, funcs, e, label):
    """A body the request creates: exported, starting at its entry, and
    every ram BRANCH/CBRANCH/CALL lands on its own instruction or an entry."""
    b = bodies.get(e)
    if b is None:
        return [f"{label} has no exported body"]
    out = []
    if not b["pcs"] or min(b["pcs"]) != e:
        out.append(f"{label} has no exported body at its entry")
    for t in sorted(b["branches"]):
        if t not in b["pcs"] and t not in funcs:
            out.append(f"{label} transfers to {hx(t)}, neither its own "
                       "instruction nor a function entry")
    return out


def validate_generation(base_funcs, new_funcs, new_bodies, req, base_bodies):
    """Conservation check of a private generation against its base.
    base_funcs/new_funcs: {entry: (name, size, is_thunk, ...)} with every
    metadata field; base_bodies/new_bodies: {entry: summary} where equal
    summaries mean equal exported records ({"pcs", "branches", "pcodefail"}
    plus, from the loaders, a digest of the whole record). req must already
    be validated. Approved deltas: requested seeds appear as new non-thunk
    functions with new bodies; requested unthunk entries turn from thunk to
    non-thunk with an unchanged size (name, calling convention and
    parameter count may change) and gain a body. Anything else that
    differs, and any pending or blocked work, is a problem.
    Returns a list of problems (empty = conserved)."""
    problems = []
    seeds = {parse_va(k): k for k in req["seeds"]}
    unthunk = {parse_va(k): k for k in req["unthunk"]}
    for k in req["interior_entries_pending"]:
        problems.append(f"interior entry {k} is still pending; the request is incomplete")
    for b in req["blocked"]:
        problems.append(f"blocked {b['target']} ({b['class']}): {b['reason']}")
    for e, f in sorted(base_funcs.items()):
        g = new_funcs.get(e)
        if g is None:
            problems.append(f"lost function {hx(e)} {f[0]}")
        elif e not in unthunk and g != f:
            problems.append(f"function {hx(e)} metadata changed: {f!r} -> {g!r}")
    for e in sorted(set(new_funcs) - set(base_funcs) - set(seeds)):
        problems.append(f"unapproved new function {hx(e)} {new_funcs[e][0]}")
    for e, k in seeds.items():
        f = new_funcs.get(e)
        if e in base_funcs:
            problems.append(f"seed {k} was already a base function")
        elif f is None:
            problems.append(f"seed {k} did not become a function")
        elif f[2]:
            problems.append(f"seed {k} became a thunk")
        else:
            problems += _request_body(new_bodies, new_funcs, e, f"seed {k}")
    for e, k in unthunk.items():
        b, f = base_funcs.get(e), new_funcs.get(e)
        if b is None or not b[2]:
            problems.append(f"unthunk {k} was not a base metadata thunk")
        if f is None:
            problems.append(f"unthunk {k} disappeared")
        elif f[2]:
            problems.append(f"unthunk {k} is still a thunk")
        else:
            if b is not None and f[1] != b[1]:
                problems.append(f"unthunk {k} size changed {b[1]} -> {f[1]}")
            problems += _request_body(new_bodies, new_funcs, e, f"unthunk {k}")
    for e in sorted(base_bodies):
        if e not in new_bodies:
            problems.append(f"lost body {hx(e)}")
        elif new_bodies[e] != base_bodies[e]:
            problems.append(f"body {hx(e)} changed")
    for e in sorted(set(new_bodies) - set(base_bodies) - set(seeds) - set(unthunk)):
        problems.append(f"unapproved new body {hx(e)}")
    for label, funcs, bodies in (("base", base_funcs, base_bodies),
                                 ("new", new_funcs, new_bodies)):
        nonthunk = {e for e, f in funcs.items() if not f[2]}
        for e in sorted(nonthunk ^ set(bodies)):
            problems.append(f"{label}: non-thunk metadata and exported bodies "
                            f"disagree at {hx(e)}")
    for e, b in sorted(new_bodies.items()):
        if b["pcodefail"]:
            problems.append(f"{hx(e)} has {b['pcodefail']} PCODEFAIL ops")
    return problems


# ------------------------------------------------------- private loaders --

def _load_pe_facts(meta_path, exe, instrs_path):
    from pe import PEImage
    img = PEImage.from_file(exe)
    base = img.image_base
    secs = [(base + s.vaddr, base + s.vaddr + max(s.vsize, s.rawsize),
             s.chars, s.name) for s in img.sections]

    def read(va, n):
        try:
            return bytes(img.read(va - base, n))
        except Exception:
            return b""
    reloc = {}
    for page, ents in img.relocations():
        for typ, off in ents:
            if typ != 3:
                continue
            slot = base + page + off
            raw = read(slot, 4)
            if len(raw) == 4:
                reloc[slot] = int.from_bytes(raw, "little")
    meta = json.loads(Path(meta_path).read_text())
    funcs = {}
    for f in meta["functions"]:
        if f["entry"] in funcs:
            raise ValueError(f"duplicate metadata entry {hx(f['entry'])} in {meta_path}")
        funcs[f["entry"]] = (f["name"], f["size"], bool(f["is_thunk"]))
    instrs, jts = {}, {}
    if instrs_path:
        raw = json.loads(Path(instrs_path).read_text())
        instrs = {int(k): tuple(v) for k, v in raw["instrs"].items()}
        jts = {int(k): tuple(v) for k, v in raw["jumptables"].items()}
    return Facts(secs, read, reloc, funcs, instrs, jts)


def _startup_union(index_path, exe, toml_path):
    import boot_trace as bt
    idx = bt.Index(index_path)
    img = bt._image(exe)
    _, meta, stages = bt._load_boot(toml_path)
    _, union = bt._slice(idx, img, meta, stages)
    return idx, union


def _write(path, obj):
    out = Path(path)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(obj, indent=1, sort_keys=True) + "\n")


def _private_out(path):
    """Generated reports, requests and post-scripts stay under ignored
    build/ or priv/ (docs/FLEET.md rule 3)."""
    out = Path(path).resolve()
    if not any(out.is_relative_to(ROOT / d) for d in ("build", "priv")):
        raise SystemExit(f"output must resolve under build/ or priv/: {path}")
    return out


def cmd_instrs(a):
    _private_out(a.out)
    instrs, jts, conflicts = {}, {}, []
    entries = set()
    with open(a.pcode) as fh:
        for line in fh:
            f = json.loads(line)
            if f["entry"] in entries:
                conflicts.append(f"duplicate body record {hx(f['entry'])}")
            entries.add(f["entry"])
            for op in f["ops"]:
                rec = (op["next"], f["entry"])
                if instrs.setdefault(op["pc"], rec) != rec:
                    conflicts.append(f"instruction {hx(op['pc'])} claimed as "
                                     f"{instrs[op['pc']]} and {rec}")
            for j in f.get("jumptables", []):
                rec = (bool(j["resolved"]), len(j["targets"]))
                if jts.setdefault(j["pc"], rec) != rec:
                    conflicts.append(f"jump table {hx(j['pc'])} recorded as "
                                     f"{jts[j['pc']]} and {rec}")
    _write(a.out, {"instrs": {str(k): v for k, v in instrs.items()},
                   "jumptables": {str(k): v for k, v in jts.items()},
                   "conflicts": conflicts})
    print(f"recover_boot_targets instrs: {len(instrs)} instructions in "
          f"{len(entries)} exported bodies, {len(conflicts)} conflicts -> {a.out}")
    for c in conflicts[:20]:
        print("  conflict:", c)
    return 1 if conflicts else 0


def cmd_classify(a):
    _private_out(a.out)
    facts = _load_pe_facts(a.meta, a.exe, a.instrs)
    _, union = _startup_union(a.index, a.exe, a.toml)
    remaining = json.loads(Path(a.remaining).read_text())
    report = classify(facts, remaining, union)
    _write(a.out, report)
    hist = {}
    for r in report:
        k = (r["class"], r["needs_body"])
        hist[k] = hist.get(k, 0) + 1
    print(f"recover_boot_targets classify: {len(report)} residual targets -> {a.out}")
    for (c, nb), n in sorted(hist.items()):
        print(f"  {c:20s} needs_body={str(nb):5s} {n}")
    for r in report:
        if r["needs_body"]:
            print(f"  needs body: {r['target']} {r['class']} roles={','.join(r['roles'])} "
                  f"from={','.join(r['referenced_from'])} stages={','.join(r['startup_stages'])}")
    return 0


def cmd_thunks(a):
    _private_out(a.out)
    facts = _load_pe_facts(a.meta, a.exe, None)
    idx, union = _startup_union(a.index, a.exe, a.toml)
    callers = {}
    for va, issues in idx.unresolved_calls.items():
        for _sev, target, _why in issues:
            callers.setdefault(target, set()).add(va)
    recs = []
    for e, (name, size, th) in sorted(facts.functions.items()):
        if not th or e in idx.thunk_fn or e in idx.thunk_imp:
            continue
        recs.append(classify_thunk(facts, e, name, size, callers.get(e, ()), union))
    _write(a.out, recs)
    print(f"recover_boot_targets thunks: {len(recs)} undecoded metadata thunks -> {a.out}")
    for r in recs:
        print(f"  {r['entry']} {r['name']} size={r['size']} {r['class']} "
              f"tail={r['tail']}->{r.get('tail_target')} prefix={r['prefix_bytes']} "
              f"callers={','.join(r['callers'])} stages={','.join(r['startup_stages'])}")
    return 0


def _optional_facts(a):
    if bool(a.meta) != bool(a.exe):
        raise SystemExit("--meta and --exe go together")
    return _load_pe_facts(a.meta, a.exe, None) if a.exe else None


def cmd_seeds(a):
    _private_out(a.out)
    report = json.loads(Path(a.report).read_text())
    thunks = json.loads(Path(a.thunks).read_text())
    req = validate_request(build_request(report, thunks), _optional_facts(a))
    _write(a.out, req)
    print(f"recover_boot_targets seeds: {len(req['seeds'])} seeds, "
          f"{len(req['unthunk'])} unthunk, {len(req['interior_entries_pending'])} "
          f"interior entries pending, {len(req['blocked'])} blocked -> {a.out}")
    for b in req["blocked"]:
        print(f"  blocked: {b['target']} {b['class']}: {b['reason']}")
    return 2 if req["interior_entries_pending"] or req["blocked"] else 0


def render_facts(report, thunks, source_note):
    """Tracked TOML twin of the private reports: addresses, classes,
    owners and stages only (facts, no bytes)."""
    def q(v):
        return json.dumps(v)

    def arr(vs):
        return "[" + ", ".join(q(v) for v in vs) + "]"
    counts = {}
    for r in report:
        counts[r["class"]] = counts.get(r["class"], 0) + 1
    lines = [
        "# unresolved_targets.toml — residual relocated code pointers and",
        "# undecoded metadata thunks after relocation seeding (1.14b Game.exe).",
        "# Generated by tools/recomp/recover_boot_targets.py facts; see",
        "# docs/reversing/BOOT_TARGETS.md. A finite static census of one",
        "# historical generation: classes are static evidence, never runtime",
        "# proof, and computed control flow is not examined.",
        "# target needs_body = code in the declared static boot slice",
        "#   materialises the address for a non-exception use.",
        "# thunk needs_body = not a pure jump and directly called from some",
        "#   exported body (the lift is whole-program), whether or not the",
        "#   caller is in the boot slice; startup_stages may be empty.",
        f"# Source: {source_note}",
        "",
        "[summary]",
        f"residual_targets = {len(report)}",
    ]
    for c in sorted(counts):
        lines.append(f"{c} = {counts[c]}")
    lines.append(f"undecoded_thunks = {len(thunks)}")
    lines.append(f"needs_body = {sum(r['needs_body'] for r in report) + sum(t['needs_body'] for t in thunks)}")
    for t in thunks:
        lines += ["", "[[thunk]]",
                  f"entry = {q(t['entry'])}", f"name = {q(t['name'])}",
                  f"size = {t['size']}", f"class = {q(t['class'])}",
                  f"tail = {q(t['tail'])}"]
        if t.get("tail_target"):
            lines.append(f"tail_target = {q(t['tail_target'])}")
        lines += [f"prefix_bytes = {t['prefix_bytes'] if t['prefix_bytes'] is not None else -1}",
                  f"callers = {arr(t['callers'])}",
                  f"startup_stages = {arr(t['startup_stages'])}",
                  f"needs_body = {str(t['needs_body']).lower()}"]
    for r in report:
        lines += ["", "[[target]]", f"va = {q(r['target'])}",
                  f"class = {q(r['class'])}", f"roles = {arr(r['roles'])}",
                  f"slots = {arr([e['slot'] for e in r['evidence']])}",
                  f"referenced_from = {arr(r['referenced_from'])}"]
        if r.get("first_case_in_owner") is not None:
            lines.append(f"first_case_in_owner = {str(r['first_case_in_owner']).lower()}")
        nt = [e["branchind_targets"] for e in r["evidence"] if "branchind_targets" in e]
        if nt:
            lines.append(f"branchind_targets = {min(nt)}")
        for e in r["evidence"]:
            if "table" in e:
                lines.append(f"seh4_table = {q(e['table'])}")
                lines.append(f"seh4_record = {e['record']}")
            if "region" in e:
                lines.append(f"region = {arr(e['region'])}")
                lines.append(f"region_external_refs = {len(e['region_refs'])}")
        lines += [f"startup_stages = {arr(r['startup_stages'])}",
                  f"needs_body = {str(r['needs_body']).lower()}"]
    return "\n".join(lines) + "\n"


def cmd_facts(a):
    out = Path(a.out).resolve()
    if not (out.is_relative_to(ROOT / "metadata" / "boot")
            or any(out.is_relative_to(ROOT / d) for d in ("build", "priv"))):
        raise SystemExit("facts output must be under metadata/boot/, build/ or priv/")
    report = json.loads(Path(a.report).read_text())
    thunks = json.loads(Path(a.thunks).read_text())
    text = render_facts(report, thunks, a.source)
    import tomllib
    tomllib.loads(text)
    out.write_text(text)
    print(f"recover_boot_targets facts: {len(report)} targets, {len(thunks)} thunks -> {a.out}")
    return 0


# The post-script is filled by plain marker replacement (no str.format), so
# the template below is ordinary Python. Every @NAME@ is a repr() literal.
POSTSCRIPT = '''\
# Generated by tools/recomp/recover_boot_targets.py postscript - PRIVATE.
# Applies the embedded, validated d2r-boot-recovery/2 request, then runs the
# tracked tools/ghidra/seed_functions.py steps (inputs, validate_candidates,
# seed_program, analyze, export_generation) unchanged:
#   1. preflight, no mutation: arguments, private fresh outputs, base seed
#      digest, request shape, executable/thunk/evidence facts in the program;
#   2. one transaction: un-thunk, seed, analyze, assert the request held;
#      the transaction is ended uncommitted (rolled back) on any failure;
#   3. export only after the assertions pass, then assert again.
# Never writes canonical build/ghidra/game114b_* references.
import hashlib
import json
from pathlib import Path

ROOT = Path(@ROOT@)
REQUEST_TEXT = @REQUEST_TEXT@
REQUEST_SHA256 = @REQUEST_SHA256@
BASE_SEEDS = @BASE_SEEDS@   # the seed set the canonical generation used, or ""
BASE_SEEDS_SHA256 = @BASE_SEEDS_SHA256@
SEED = ROOT / "tools" / "ghidra" / "seed_functions.py"


def fail(msg):
    raise ValueError("d2r-recover: " + msg)


def va(text):
    return int(text, 16)


def canon(value, g):
    return "0x%08x" % g["address"](value)


def body_key(f):
    body = f.getBody()
    return (body.getMinAddress().getOffset(), body.getMaxAddress().getOffset(),
            body.getNumAddresses())


def load_request():
    if hashlib.sha256(REQUEST_TEXT.encode()).hexdigest() != REQUEST_SHA256:
        fail("embedded request digest mismatch")
    req = json.loads(REQUEST_TEXT)
    if req.get("schema") != "d2r-boot-recovery/2" or sorted(req) != sorted(
            ["schema", "seeds", "unthunk", "interior_entries_pending", "blocked"]):
        fail("embedded request is not d2r-boot-recovery/2")
    if req["interior_entries_pending"] or req["blocked"]:
        fail("request has pending or blocked work")
    if not req["seeds"] and not req["unthunk"]:
        fail("request asks for nothing")
    return req


def preflight(prog, args, g):
    if len(args) != 3:
        fail("script arguments must be META JSONL SUMMARY")
    req = load_request()
    meta, jsonl, summary = [g["private_path"](a, ROOT) for a in args]
    seeds_path = g["private_path"](meta.parent / "recovery_seeds.json", ROOT)
    failed = g["private_path"](meta.parent / "seed_failed.json", ROOT)
    paths = [seeds_path, meta, jsonl, summary, failed]
    if len(set(paths)) != len(paths):
        fail("seed file and all outputs must differ")
    for path in paths:
        if path.exists() or path.is_symlink():
            fail("use a fresh generation directory: %s" % path)
    for script in ("export_meta.py", "export_pcode_jsonl.py"):
        if not (ROOT / "tools" / "ghidra" / script).is_file():
            fail("missing tracked exporter: " + script)
    merged = {}
    if BASE_SEEDS:
        raw = Path(BASE_SEEDS).read_bytes()
        if hashlib.sha256(raw).hexdigest() != BASE_SEEDS_SHA256:
            fail("base seed file changed since rendering: " + BASE_SEEDS)
        doc = json.loads(raw)
        if not isinstance(doc, dict):
            fail("base seeds must be an evidence-slot map")
        g["seed_addresses"](doc)
        for k, ev in doc.items():
            merged.setdefault(canon(k, g), set()).update(canon(s, g) for s in ev)
    for k, ev in req["seeds"].items():
        merged.setdefault(k, set()).update(ev)
    af = prog.getAddressFactory().getDefaultAddressSpace()
    fm = prog.getFunctionManager()
    mem = prog.getMemory()
    for k in req["unthunk"]:
        f = fm.getFunctionAt(af.getAddress(va(k)))
        if f is None or not f.isThunk():
            fail("unthunk target is not a thunk: " + k)
    for k, ev in req["seeds"].items():
        if fm.getFunctionAt(af.getAddress(va(k))) is not None:
            fail("seed is already a function: " + k)
        for s in ev:
            if mem.getInt(af.getAddress(va(s))) & 0xFFFFFFFF != va(k):
                fail("evidence slot %s does not hold %s" % (s, k))
    g["validate_candidates"](prog, sorted(va(k) for k in merged)
                             + [va(k) for k in req["unthunk"]])
    seeds_doc = {k: sorted(v, key=va) for k, v in sorted(merged.items(), key=lambda kv: va(kv[0]))}
    return req, seeds_doc, seeds_path


def check_request(prog, req, bodies, failed):
    af = prog.getAddressFactory().getDefaultAddressSpace()
    fm = prog.getFunctionManager()
    for k in req["unthunk"]:
        f = fm.getFunctionAt(af.getAddress(va(k)))
        if f is None or f.isThunk():
            fail("unthunk did not hold: " + k)
        if body_key(f) != bodies[k]:
            fail("unthunk body changed: %s %s -> %s" % (k, bodies[k], body_key(f)))
    for k in req["seeds"]:
        f = fm.getFunctionAt(af.getAddress(va(k)))
        if va(k) in failed or f is None or f.isThunk():
            fail("seed did not become a non-thunk function: " + k)


def run(args, prog, task_monitor, analyze):
    g = dict(globals())
    g["__name__"] = "d2r_seed_functions"
    g["__file__"] = str(SEED)
    exec(compile(SEED.read_text(), str(SEED), "exec"), g)
    req, seeds_doc, seeds_path = preflight(prog, args, g)
    from ghidra.app.cmd.disassemble import DisassembleCommand
    from ghidra.app.cmd.function import CreateFunctionCmd
    fm = prog.getFunctionManager()
    af = prog.getAddressFactory().getDefaultAddressSpace()
    created = False
    committed = False
    tx = prog.startTransaction("d2r boot-target recovery")
    try:
        bodies = {}
        for k in req["unthunk"]:
            f = fm.getFunctionAt(af.getAddress(va(k)))
            bodies[k] = body_key(f)
            f.setThunkedFunction(None)
            if f.isThunk():
                fail("Ghidra kept thunk status: " + k)
            print("d2r-recover: unthunked %s body=%s" % (k, f.getBody()))
        seeds_path.parent.mkdir(parents=True, exist_ok=True)
        with open(seeds_path, "x") as fh:
            created = True
            fh.write(json.dumps(seeds_doc, sort_keys=True) + "\\n")
        print("d2r-recover: %d seeds (base + %d requested)" % (len(seeds_doc), len(req["seeds"])))
        candidates, outputs, tooldir = g["inputs"]([str(seeds_path)] + list(args), ROOT)
        g["validate_candidates"](prog, candidates)
        failed = g["seed_program"](prog, task_monitor, candidates,
                                   DisassembleCommand, CreateFunctionCmd)
        analyze(prog)
        print("d2r-seed: analyzeChanges done; functions now %d" % fm.getFunctionCount())
        check_request(prog, req, bodies, failed)
        committed = True
    finally:
        prog.endTransaction(tx, committed)
        if not committed and created:
            seeds_path.unlink()
    try:
        g["export_generation"](outputs, tooldir, prog, task_monitor, failed)
    except BaseException:
        seeds_path.unlink()
        raise
    check_request(prog, req, bodies, failed)
    print("d2r-seed: [OK] meta=%s pcode=%s summary=%s failed=%s" % tuple(outputs))
    print("d2r-recover: [OK] request held after export")


if __name__ == "__main__":
    run(list(getScriptArgs()), currentProgram, monitor, analyzeChanges)
'''


def render_postscript(request, base_seeds="", base_seeds_sha256=""):
    """Return the post-script source for an already validated request."""
    text = json.dumps(request, sort_keys=True)
    values = {"ROOT": str(ROOT), "REQUEST_TEXT": text,
              "REQUEST_SHA256": hashlib.sha256(text.encode()).hexdigest(),
              "BASE_SEEDS": base_seeds, "BASE_SEEDS_SHA256": base_seeds_sha256}
    used = set()

    def fill(m):
        used.add(m.group(1))
        return repr(values[m.group(1)])
    src = re.sub(r"@([A-Z0-9_]+)@", fill, POSTSCRIPT)     # one pass
    if used != set(values):
        raise ValueError("post-script template markers changed")
    compile(src, "recover_and_export.py", "exec")
    return src


def cmd_postscript(a):
    out = _private_out(a.out)
    if out.exists() or out.is_symlink():
        raise SystemExit(f"refusing to overwrite {out}; use a fresh path")
    req_path = Path(a.request).resolve()
    req = validate_request(json.loads(req_path.read_text()))
    if req["interior_entries_pending"] or req["blocked"]:
        raise SystemExit("request has pending or blocked work; a generation "
                         "built from it could never validate")
    if not req["seeds"] and not req["unthunk"]:
        raise SystemExit("request asks for nothing")
    facts = _optional_facts(a)
    if req["seeds"] and facts is None:
        raise SystemExit("seeds need --meta and --exe to prove their evidence relocations")
    if facts is not None:
        validate_request(req, facts)
    base, digest = "", ""
    if a.base_seeds:
        base_path = Path(a.base_seeds).resolve()
        raw = base_path.read_bytes()
        doc = json.loads(raw)
        if not isinstance(doc, dict):
            raise SystemExit("--base-seeds must be a codeptrs evidence map")
        for k, ev in doc.items():
            parse_va(k)
            [parse_va(x) for x in ev]
        base, digest = str(base_path), hashlib.sha256(raw).hexdigest()
    src = render_postscript(req, base, digest)
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "x") as fh:
        fh.write(src)
    print(f"recover_boot_targets postscript -> {out}")
    return 0


# Every raw P-code mnemonic Ghidra can emit for an instruction, plus the
# exporter's own PCODEFAIL marker (counted as a problem below).
PCODE_OPS = frozenset("""
COPY LOAD STORE BRANCH CBRANCH BRANCHIND CALL CALLIND CALLOTHER RETURN
INT_EQUAL INT_NOTEQUAL INT_SLESS INT_SLESSEQUAL INT_LESS INT_LESSEQUAL
INT_ZEXT INT_SEXT INT_ADD INT_SUB INT_CARRY INT_SCARRY INT_SBORROW
INT_2COMP INT_NEGATE INT_XOR INT_AND INT_OR INT_LEFT INT_RIGHT INT_SRIGHT
INT_MULT INT_DIV INT_SDIV INT_REM INT_SREM BOOL_NEGATE BOOL_XOR BOOL_AND
BOOL_OR FLOAT_EQUAL FLOAT_NOTEQUAL FLOAT_LESS FLOAT_LESSEQUAL FLOAT_NAN
FLOAT_ADD FLOAT_DIV FLOAT_MULT FLOAT_SUB FLOAT_NEG FLOAT_ABS FLOAT_SQRT
INT2FLOAT FLOAT2FLOAT TRUNC CEIL FLOOR ROUND PIECE SUBPIECE POPCOUNT
LZCOUNT SEGMENTOP CPOOLREF NEW INSERT EXTRACT UNIMPLEMENTED PCODEFAIL
""".split())
META_KEYS = ("binary", "language_id", "compiler_spec", "image_base",
             "function_count", "sections", "exports", "imports", "functions",
             "strings", "strings_capped")
FUNC_KEYS = ("name", "entry", "size", "calling_convention", "parameter_count",
             "is_thunk")
BODY_KEYS = ("name", "entry", "size", "op_count", "calls", "ops", "jumptables")
OP_KEYS = ("pc", "next", "seq", "op", "inputs", "out")


def _is_int(v):
    return isinstance(v, int) and not isinstance(v, bool)


def _va32(v):
    return _is_int(v) and 0 <= v < 1 << 32


def _varnode_ok(vn):
    if vn is None:
        return True
    if not isinstance(vn, dict) or not {"space", "offset", "size"} <= set(vn) \
            or set(vn) - {"space", "offset", "size", "reg"}:
        return False
    return isinstance(vn["space"], str) and bool(vn["space"]) \
        and _is_int(vn["offset"]) and vn["offset"] >= 0 \
        and _is_int(vn["size"]) and vn["size"] >= 0 \
        and isinstance(vn.get("reg", ""), str)


def load_meta(doc, label):
    """Strict export_meta.py document -> (header fields, {entry: record
    tuple}, problems). Duplicate entries are problems, never last-wins."""
    if not isinstance(doc, dict) or set(doc) != set(META_KEYS):
        return {}, {}, [f"{label}: metadata keys must be exactly {', '.join(META_KEYS)}"]
    problems, funcs = [], {}
    rows = doc["functions"]
    if not isinstance(rows, list):
        return {}, {}, [f"{label}: functions must be a list"]
    for i, f in enumerate(rows):
        if not isinstance(f, dict) or set(f) != set(FUNC_KEYS):
            problems.append(f"{label}: function record {i} keys must be exactly "
                            f"{', '.join(FUNC_KEYS)}")
            continue
        ok = _va32(f["entry"]) and isinstance(f["name"], str) and f["name"] \
            and _is_int(f["size"]) and f["size"] >= 0 \
            and isinstance(f["calling_convention"], str) \
            and _is_int(f["parameter_count"]) and f["parameter_count"] >= 0 \
            and isinstance(f["is_thunk"], bool)
        if not ok:
            problems.append(f"{label}: function record {i} has malformed fields")
            continue
        if f["entry"] in funcs:
            problems.append(f"{label}: duplicate metadata for {hx(f['entry'])}")
            continue
        funcs[f["entry"]] = tuple(f[k] for k in ("name", "size", "is_thunk",
                                                 "calling_convention", "parameter_count"))
    if doc["function_count"] != len(rows):
        problems.append(f"{label}: function_count {doc['function_count']!r} != "
                        f"{len(rows)} records")
    header = {k: doc[k] for k in META_KEYS if k not in ("functions", "function_count")}
    return header, funcs, problems


def summarize_body(rec):
    """Strictly check one export_pcode_jsonl.py record. Returns (summary or
    None, problems); the summary holds a digest of the whole record so equal
    summaries mean equal records."""
    if not isinstance(rec, dict) or set(rec) != set(BODY_KEYS):
        return None, [f"body record keys must be exactly {', '.join(BODY_KEYS)}"]
    if not _va32(rec["entry"]):
        return None, [f"body entry {rec['entry']!r} is not a 32-bit address"]
    where = hx(rec["entry"])
    problems = []
    if not isinstance(rec["name"], str) or not rec["name"]:
        problems.append(f"{where}: name must be a nonempty string")
    if not _is_int(rec["size"]) or rec["size"] <= 0:
        problems.append(f"{where}: size must be a positive integer")
    ops = rec["ops"] if isinstance(rec["ops"], list) else []
    if not ops:
        problems.append(f"{where}: body has no ops")
    if rec["op_count"] != len(ops):
        problems.append(f"{where}: op_count {rec['op_count']!r} != {len(ops)} ops")
    pcs, branches, call_targets, branchind = set(), set(), set(), []
    fail = 0
    prev = None
    for i, op in enumerate(ops):
        if not isinstance(op, dict) or set(op) != set(OP_KEYS):
            problems.append(f"{where}: op {i} keys must be exactly {', '.join(OP_KEYS)}")
            continue
        pc, nxt = op["pc"], op["next"]
        if not (_va32(pc) and _is_int(nxt) and pc < nxt <= 1 << 32):
            problems.append(f"{where}: op {i} has invalid pc/next")
            continue
        if op["seq"] != i or not _is_int(op["seq"]):
            problems.append(f"{where}: op {i} has seq {op['seq']!r}")
        if prev is not None:
            if pc == prev[0] and nxt != prev[1]:
                problems.append(f"{where}: op {i} disagrees on the length of {hx(pc)}")
            elif pc != prev[0] and pc < prev[1]:
                problems.append(f"{where}: op {i} at {hx(pc)} overlaps or precedes "
                                "the previous instruction")
        prev = (pc, nxt)
        if op["op"] not in PCODE_OPS:
            problems.append(f"{where}: op {i} has unknown mnemonic {op['op']!r}")
        ins, out = op["inputs"], op["out"]
        if not isinstance(ins, list) or not isinstance(out, list) or len(out) > 1 \
                or not all(_varnode_ok(v) for v in ins + out) \
                or (out and out[0] is None):
            problems.append(f"{where}: op {i} has malformed varnodes")
            continue
        pcs.add(pc)
        if op["op"] == "PCODEFAIL":
            fail += 1
        dest = ins[0] if ins else None
        if op["op"] in ("BRANCH", "CBRANCH", "CALL") and dest and dest["space"] == "ram":
            branches.add(dest["offset"])
        if op["op"] == "CALL" and dest and dest["space"] in ("ram", "const"):
            call_targets.add(dest["offset"])
        if op["op"] == "BRANCHIND":
            branchind.append(pc)
    calls = rec["calls"]
    if not isinstance(calls, list) or not all(_is_int(c) for c in calls) \
            or calls != sorted(set(calls)) or not set(calls) <= call_targets:
        problems.append(f"{where}: calls must be the sorted, unique direct CALL targets")
    jts = rec["jumptables"]
    if not isinstance(jts, list) or len(jts) != len(branchind):
        problems.append(f"{where}: jumptables must have one record per BRANCHIND")
    else:
        for j, (jt, pc) in enumerate(zip(jts, branchind)):
            if not isinstance(jt, dict) or set(jt) != {"pc", "targets", "resolved"} \
                    or jt["pc"] != pc or not isinstance(jt["targets"], list) \
                    or not all(_is_int(t) for t in jt["targets"]) \
                    or jt["targets"] != sorted(set(jt["targets"])) \
                    or jt["resolved"] is not bool(jt["targets"]):
                problems.append(f"{where}: jump table {j} is malformed")
    digest = hashlib.sha256(json.dumps(rec, sort_keys=True).encode()).hexdigest()
    return {"name": rec["name"], "size": rec["size"], "pcs": pcs,
            "branches": branches, "pcodefail": fail, "digest": digest}, problems


def load_bodies(lines, label):
    """export_pcode_jsonl.py lines -> ({entry: summary}, problems).
    A repeated entry is a problem, and the first record is kept."""
    bodies, problems = {}, []
    for n, line in enumerate(lines, 1):
        try:
            rec = json.loads(line)
        except ValueError as exc:
            problems.append(f"{label}:{n}: not a JSON record ({exc})")
            continue
        summary, probs = summarize_body(rec)
        problems += [f"{label}:{n}: {p}" for p in probs]
        if summary is None:
            continue
        if rec["entry"] in bodies:
            problems.append(f"{label}:{n}: duplicate body record for {hx(rec['entry'])}")
            continue
        bodies[rec["entry"]] = summary
    return bodies, problems


def validate_export(base_meta, base_lines, new_meta, new_lines, req):
    """Whole-generation gate over parsed documents: schemas, exact header
    conservation, body/metadata name and size agreement, then
    validate_generation(). Returns (problems, base funcs, new funcs, new
    bodies)."""
    bh, bf, problems = load_meta(base_meta, "base meta")
    nh, nf, probs = load_meta(new_meta, "new meta")
    problems += probs
    for k in sorted(set(bh) | set(nh)):
        if bh.get(k) != nh.get(k):
            problems.append(f"metadata field {k} changed")
    bb, probs = load_bodies(base_lines, "base pcode")
    problems += probs
    nb, probs = load_bodies(new_lines, "new pcode")
    problems += probs
    for label, funcs, bodies in (("base", bf, bb), ("new", nf, nb)):
        for e, b in sorted(bodies.items()):
            f = funcs.get(e)
            if f is not None and (f[0], f[1]) != (b["name"], b["size"]):
                problems.append(f"{label}: body {hx(e)} name/size disagree with metadata")
    problems += validate_generation(bf, nf, nb, req, bb)
    return problems, bf, nf, nb


def cmd_validate(a):
    def lines(p):
        with open(p) as fh:
            return list(fh)
    try:
        req = validate_request(json.loads(Path(a.request).read_text()))
        if a.exe:
            validate_request(req, _load_pe_facts(a.base_meta, a.exe, None))
        problems, base, new, bodies = validate_export(
            json.loads(Path(a.base_meta).read_text()), lines(a.base_pcode),
            json.loads(Path(a.meta).read_text()), lines(a.pcode), req)
    except (OSError, ValueError, KeyError, TypeError) as exc:
        print(f"recover_boot_targets validate: unusable input: {exc!r}")
        return 1
    for k in list(req["seeds"]) + req["unthunk"]:
        b = bodies.get(parse_va(k))
        if b:
            print(f"  {k}: exported {len(b['pcs'])} instructions, "
                  f"ram branch/call targets {sorted(hx(t) for t in b['branches'])}")
    print(f"recover_boot_targets validate: base {len(base)} functions, new "
          f"{len(new)} ({sum(not f[2] for f in new.values())} non-thunk), "
          f"{len(bodies)} bodies; {len(problems)} problems")
    for p in problems:
        print("  problem:", p)
    return 1 if problems else 0


# --------------------------------------------------------------------------
# gaps: decode-only recovery of code the base export never covered
# --------------------------------------------------------------------------
#
# The lifter's cross-body pass (pcodelift Module.compute_alt_entries) gives
# every instruction start some other body transfers into a lifted entry.
# What it cannot fix is code with no exported P-code at all. `gaps` finds
# such code binary-wide and decodes ONLY it with Ghidra (imported without
# auto-analysis, so no existing body changes owner):
#
#   * direct BRANCH/CBRANCH/CALL/fall-through destinations that no body
#     lists and whose first byte is not int3/NOP padding;
#   * relocated (HIGHLOW) code pointers into such unlisted code whose slot
#     is a data-section word or an immediate VALUE operand of a listed
#     instruction (not a memory-operand base such as a jump-table address);
#   * metadata thunks that are not a single jmp [iat] / jmp rel32.
#
# Each seed is decoded by following fall-through and direct jumps until the
# path re-enters listed code (an alt entry, wired by the lifter) or ends;
# direct calls into unlisted code become further seeds. The supplement is
# recomputed with its own output until no new seed appears. Address-taken
# instruction starts inside bodies (same slot rules) are emitted as
# `alt_seeds`. Output: one JSONL in the export_pcode_jsonl schema plus a
# leading {"alt_seeds": [...]} document; build_game.py merges it.

GAPS_SCRIPT = r"""# Generated by tools/recomp/recover_boot_targets.py gaps -- do not edit.
# Decode-only Ghidra post-script: disassembles the requested seeds one
# instruction at a time (no auto-analysis, no function creation) and writes
# raw P-code in the export_pcode_jsonl schema.
import json
from ghidra.app.cmd.disassemble import DisassembleCommand
from ghidra.program.model.address import AddressSet

args = getScriptArgs()
req = json.load(open(args[0]))
owned_lo = req["owned_lo"]
owned = open(args[1], "rb").read()          # 1 = listed byte, 2 = listed start
out_path = args[2]
prog = currentProgram
listing = prog.getListing()
mem = prog.getMemory()
af = prog.getAddressFactory().getDefaultAddressSpace()
entries = set(req["entries"])
max_insns = req["max_insns"]


def own(a):
    i = a - owned_lo
    return owned[i] if 0 <= i < len(owned) else 0


def vmap(vn):
    if vn is None:
        return None
    addr = vn.getAddress()
    d = {"space": str(addr.getAddressSpace().getName()),
         "offset": addr.getOffset(), "size": vn.getSize()}
    if d["space"] == "register":
        reg = prog.getRegister(vn)
        if reg is not None:
            d["reg"] = str(reg.getName())
    return d


def decode(a):
    addr = af.getAddress(a)
    if not mem.contains(addr):
        return None
    ins = listing.getInstructionAt(addr)
    if ins is None:
        DisassembleCommand(addr, AddressSet(addr, addr), False).applyTo(prog)
        ins = listing.getInstructionAt(addr)
    return ins


claimed = {}
problems = []
seeds = sorted(set(req["seeds"]))
queue = list(seeds)
seen_seed = set(queue)
records = []
while queue:
    seed = queue.pop(0)
    if seed in claimed or own(seed):
        continue
    work = [seed]
    insns = []
    while work:
        a = work.pop()
        if a in claimed or own(a) == 2:
            continue
        if len(insns) >= max_insns:
            problems.append(["bound", seed, a])
            break
        if own(a):
            problems.append(["mid-instruction", seed, a])
            continue
        ins = decode(a)
        if ins is None:
            problems.append(["undecodable", seed, a])
            continue
        n = ins.getLength()
        if any(own(a + k) for k in range(1, n)):
            problems.append(["overlaps-listed", seed, a])
            continue
        claimed[a] = seed
        insns.append(ins)
        ft = ins.getFlowType()
        if ins.hasFallthrough():
            work.append(a + n)
        for t in ins.getFlows() or []:
            t = t.getOffset()
            if ft.isCall():
                if t not in entries and not own(t) and t not in seen_seed:
                    seen_seed.add(t)
                    queue.append(t)
            elif ft.isJump():
                work.append(t)
    if not insns:
        continue
    insns.sort(key=lambda i: i.getAddress().getOffset())
    ops, calls, jts, seq = [], set(), [], 0
    for ins in insns:
        pc = ins.getAddress().getOffset()
        nxt = pc + ins.getLength()
        try:
            pcode = ins.getPcode()
        except Exception:
            pcode = None
        if pcode is None:
            ops.append({"pc": pc, "next": nxt, "seq": seq, "op": "PCODEFAIL",
                        "inputs": [], "out": []})
            seq += 1
            continue
        if len(pcode) == 0:
            # NOP-class instruction: Ghidra emits no P-code. A record must
            # still be enterable here, so state the fall-through explicitly.
            ops.append({"pc": pc, "next": nxt, "seq": seq, "op": "BRANCH",
                        "inputs": [{"space": "ram", "offset": nxt, "size": 4}],
                        "out": [], "synthetic": "nop-fallthrough"})
            seq += 1
            continue
        for p in pcode:
            mnem = str(p.getMnemonic())
            if mnem == "BRANCHIND":
                jts.append({"pc": pc, "targets": [], "resolved": False})
            if mnem == "CALL" and p.getInput(0) is not None:
                calls.add(p.getInput(0).getOffset())
            ops.append({"pc": pc, "next": nxt, "seq": seq, "op": mnem,
                        "inputs": [vmap(p.getInput(i))
                                   for i in range(p.getNumInputs())],
                        "out": [vmap(p.getOutput())]
                        if p.getOutput() is not None else []})
            seq += 1
    records.append({"name": "GAP_%08x" % seed, "entry": seed,
                    "size": sum(i.getLength() for i in insns),
                    "op_count": len(ops), "calls": sorted(calls), "ops": ops,
                    "jumptables": jts, "recovered": "gap-decode"})
with open(out_path, "w") as fh:
    for r in records:
        fh.write(json.dumps(r) + "\n")
    fh.write(json.dumps({"gap_problems": problems}) + "\n")
print("d2r-gaps: [OK] %d seeds -> %d records, %d instructions, %d problems"
      % (len(seen_seed), len(records), len(claimed), len(problems)))
"""

GHIDRA_HOME = Path.home() / ".local/share/ghidra-agent"


def _value_role(ops, target):
    """'value' when `target` is an immediate the instruction moves / pushes /
    compares, 'address' when it feeds a memory access or address arithmetic
    (jump-table / data-table base), None when absent."""
    role = None
    for op in ops:
        for i, vn in enumerate(op["inputs"]):
            if not vn or vn.get("space") != "const" or vn["offset"] != target \
                    or vn["size"] != 4:
                continue
            name = op["op"]
            if name in ("LOAD", "STORE") and i == 1 or name in (
                    "INT_ADD", "INT_SUB", "INT_MULT", "PTRADD", "PTRSUB"):
                return "address"
            role = "value"
    return role


def gap_census(module, pe, meta):
    """(seeds, alt_seeds, report) for the module as it currently stands."""
    base = pe.image_base
    secs = [(s["start"], s["end"]) for s in meta["sections"] if s.get("execute")]

    def is_exec(v):
        return any(lo <= v < hi for lo, hi in secs)

    def byte(v):
        try:
            return pe.read(v - base, 1)[0]
        except Exception:                                   # noqa: BLE001
            return None
    thunks = {f["entry"]: f for f in meta["functions"] if f.get("is_thunk")}
    insn = {}                            # pc -> (next, owner entry)
    for e, f in module.functions.items():
        for o in f["ops"]:
            insn.setdefault(o["pc"], (o["next"], e))
    starts = sorted(insn)

    def covering(va):
        i = bisect.bisect_right(starts, va) - 1
        if i >= 0 and starts[i] <= va < insn[starts[i]][0]:
            return starts[i]
        return None
    entries = set(module.functions) | set(thunks)
    seeds, why = set(), {}
    for t, refs in module.unowned_targets.items():
        if t in thunks or covering(t) is not None or not is_exec(t):
            continue
        if byte(t) in (0xCC, 0x90, None):
            continue                     # "noreturn" call really ends there
        seeds.add(t)
        why.setdefault(t, f"{refs[0][0]} from {hx(refs[0][1])}")
    for e, f in thunks.items():
        if e in module.functions:
            continue
        b = pe.read(e - base, 2)
        if not (b[:2] == b"\xff\x25" or b[:1] == b"\xe9"):
            seeds.add(e)
            why.setdefault(e, "metadata thunk that is not a pure jump")
    ops_at = {}
    for f in module.functions.values():
        for o in f["ops"]:
            ops_at.setdefault(o["pc"], []).append(o)
    alt_seeds = set()
    for page, ents in pe.relocations():
        for typ, off in ents:
            if typ != 3:
                continue
            slot = base + page + off
            v = int.from_bytes(pe.read(page + off, 4), "little")
            if not is_exec(v) or v in entries:
                continue
            if is_exec(slot):
                pc = covering(slot)
                if pc is None or _value_role(ops_at[pc], v) != "value":
                    continue             # tables / data inside .text
                src = f"immediate at {hx(pc)}"
            else:
                src = f"data slot {hx(slot)}"
            if v in insn:
                alt_seeds.add(v)
            elif covering(v) is None:
                seeds.add(v)
                why.setdefault(v, f"code pointer, {src}")
    return seeds, alt_seeds, why, entries, insn


def _owned_map(insn, lo, hi):
    m = bytearray(hi - lo)
    for pc, (nxt, _) in insn.items():
        if lo <= pc < hi:
            m[pc - lo:min(nxt, hi) - lo] = b"\x01" * (min(nxt, hi) - pc)
            m[pc - lo] = 2
    return bytes(m)


def _run_ghidra(exe, script, req_path, owned_path, out_path, log_path):
    env = dict(os.environ)
    env.setdefault("GHIDRA_INSTALL_DIR",
                   str(GHIDRA_HOME / "ghidra_12.1.4_PUBLIC"))
    env.setdefault("JAVA_HOME", str(GHIDRA_HOME / "jdk"))
    venv = Path(env.get("GHIDRA_VENV", GHIDRA_HOME / "venv"))
    env["PATH"] = f"{venv}/bin:{env['JAVA_HOME']}/bin:/usr/bin:/bin"
    env["ANONYMIZED_TELEMETRY"] = "False"
    env["_JAVA_OPTIONS"] = env.get("_JAVA_OPTIONS", "") + " -Xmx4g"
    proj = Path(tempfile.mkdtemp(prefix="d2r-gaps-", dir="/tmp"))
    try:
        cmd = [str(venv / "bin/pyghidra"), "--skip-analysis",
               "--project-path", str(proj), "--project-name", "d2r",
               "--verbose", str(exe), str(script), str(req_path),
               str(owned_path), str(out_path)]
        with open(log_path, "w") as log:
            rc = subprocess.run(cmd, env=env, stdout=log,
                                stderr=subprocess.STDOUT).returncode
    finally:
        shutil.rmtree(proj, ignore_errors=True)
    text = Path(log_path).read_text(errors="replace")
    ok = [ln for ln in text.splitlines() if "d2r-gaps: [OK]" in ln]
    if rc != 0 or not ok or not Path(out_path).exists():
        raise SystemExit(f"ghidra decode failed (rc {rc}); see {log_path}")
    return ok[-1].split("d2r-gaps: ", 1)[1]


def cmd_gaps(a):
    import pcodelift as pl
    from pe import PEImage
    outdir = _private_out(a.outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    final = _private_out(a.out)
    pe = PEImage.from_file(a.exe)
    meta = json.loads(Path(a.meta).read_text())
    module = pl.load_module(a.pcode)
    lo = min(s["start"] for s in meta["sections"] if s.get("execute"))
    hi = max(s["end"] for s in meta["sections"] if s.get("execute"))
    script = outdir / "decode_gaps.py"
    script.write_text(GAPS_SCRIPT)
    records, problems, done = [], [], set()
    why_all = {}
    for it in range(a.max_rounds):
        seeds, alt_seeds, why, entries, insn = gap_census(module, pe, meta)
        why_all.update(why)
        new = sorted(seeds - done)
        print(f"gaps round {it}: {len(seeds)} seeds ({len(new)} new), "
              f"{len(alt_seeds)} address-taken interior starts")
        if not new:
            break
        done |= set(new)
        req = {"seeds": new, "entries": sorted(entries), "owned_lo": lo,
               "max_insns": a.max_insns}
        rp, op_, jp = (outdir / f"round{it}_request.json",
                       outdir / f"round{it}_owned.bin",
                       outdir / f"round{it}.jsonl")
        rp.write_text(json.dumps(req))
        op_.write_bytes(_owned_map(insn, lo, hi))
        print("  ghidra:", _run_ghidra(a.exe, script, rp, op_, jp,
                                       outdir / f"round{it}.log"))
        sup = pl._load_module(str(jp), allow_empty=True)
        for line in jp.read_text().splitlines():
            doc = json.loads(line)
            problems.extend(doc.get("gap_problems", []))
        pl.merge_supplement(module, sup)
        records.extend(sup.functions[e] for e in sorted(sup.functions))
        module.compute_alt_entries()
    else:
        raise SystemExit(f"no fixpoint after {a.max_rounds} rounds")
    seeds, alt_seeds, _, _, _ = gap_census(module, pe, meta)
    tmp = final.with_suffix(".tmp")
    with open(tmp, "w") as fh:
        fh.write(json.dumps({"alt_seeds": sorted(alt_seeds),
                             "gap_seeds": {hx(k): v for k, v in
                                           sorted(why_all.items())}}) + "\n")
        for r in sorted(records, key=lambda r: r["entry"]):
            fh.write(json.dumps(r) + "\n")
    os.replace(tmp, final)
    rep = {"records": len(records),
           "instructions": sum(len({o["pc"] for o in r["ops"]})
                               for r in records),
           "ops": sum(len(r["ops"]) for r in records),
           "alt_seeds": len(alt_seeds), "problems": problems,
           "problem_kinds": dict(Counter(p[0] for p in problems))}
    _write(outdir / "gaps_report.json", rep)
    print(f"recover_boot_targets gaps: {rep['records']} records, "
          f"{rep['instructions']} instructions, {rep['ops']} ops, "
          f"{rep['alt_seeds']} alt seeds, problems {rep['problem_kinds']} "
          f"-> {final}")
    return 0


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("instrs")
    s.add_argument("pcode")
    s.add_argument("-o", "--out", required=True)
    s.set_defaults(fn=cmd_instrs)
    for nm, fn in (("classify", cmd_classify), ("thunks", cmd_thunks)):
        s = sub.add_parser(nm)
        s.add_argument("--meta", required=True)
        s.add_argument("--exe", required=True)
        s.add_argument("--index", required=True)
        s.add_argument("--toml", default="metadata/boot/boot_path.toml")
        s.add_argument("-o", "--out", required=True)
        if nm == "classify":
            s.add_argument("--instrs", required=True)
            s.add_argument("--remaining", required=True)
        s.set_defaults(fn=fn)
    s = sub.add_parser("seeds")
    s.add_argument("--report", required=True)
    s.add_argument("--thunks", required=True)
    s.add_argument("--meta")
    s.add_argument("--exe")
    s.add_argument("-o", "--out", required=True)
    s.set_defaults(fn=cmd_seeds)
    s = sub.add_parser("facts")
    s.add_argument("--report", required=True)
    s.add_argument("--thunks", required=True)
    s.add_argument("--source", default="historical seeded canonical generation "
                   "(13,226 non-thunk functions, 3,582,720 ops); Ghidra build "
                   "identity UNKNOWN")
    s.add_argument("-o", "--out", required=True)
    s.set_defaults(fn=cmd_facts)
    s = sub.add_parser("postscript")
    s.add_argument("--request", required=True)
    s.add_argument("--meta", help="base metadata (with --exe: proves seed evidence)")
    s.add_argument("--exe")
    s.add_argument("--base-seeds", help="codeptrs map the canonical "
                   "generation was seeded with (replayed first)")
    s.add_argument("-o", "--out", required=True)
    s.set_defaults(fn=cmd_postscript)
    s = sub.add_parser("validate")
    s.add_argument("--base-meta", required=True)
    s.add_argument("--base-pcode", required=True)
    s.add_argument("--meta", required=True)
    s.add_argument("--pcode", required=True)
    s.add_argument("--request", required=True)
    s.add_argument("--exe", help="re-check request facts against the base PE")
    s.set_defaults(fn=cmd_validate)
    s = sub.add_parser("gaps", help="decode-only supplement P-code for "
                       "code the base export never covered")
    s.add_argument("--pcode", default=str(ROOT / "build/ghidra/game114b_pcode.jsonl"))
    s.add_argument("--meta", default=str(ROOT / "build/ghidra/game114b_meta.json"))
    s.add_argument("--exe", default=str(ROOT / "priv/game/1.14b/PC/Game.exe"))
    s.add_argument("--outdir", default=str(ROOT / "build/ghidra/game114b_gaps"))
    s.add_argument("-o", "--out", default=str(ROOT / "build/ghidra/game114b_gaps.jsonl"))
    s.add_argument("--max-insns", type=int, default=4096)
    s.add_argument("--max-rounds", type=int, default=8)
    s.set_defaults(fn=cmd_gaps)
    a = p.parse_args(argv)
    return a.fn(a)


if __name__ == "__main__":
    sys.exit(main())
