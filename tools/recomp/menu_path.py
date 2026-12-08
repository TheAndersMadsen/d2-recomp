#!/usr/bin/env python3
"""Facts-only startup hazard census; generated analysis stays in build/.

Uses boot_trace's thunk and CALLIND analysis without modifying that tool.
This is an overapproximation of the selected startup path, not execution.
Stdlib only. See docs/reversing/MENU_PATH.md for the confidence contract.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict, deque
import hashlib
import json
from pathlib import Path
import re
import sys
import tomllib

sys.path.insert(0, str(Path(__file__).resolve().parent))
import boot_trace as bt
import pcodelift as pl


DEFAULT_META = "build/ghidra/game114b_meta.json"
DEFAULT_PCODE = "build/ghidra/game114b_pcode.jsonl"
DEFAULT_EXE = "priv/game/1.14b/PC/Game.exe"
DEFAULT_STAGES = "metadata/boot/boot_path.toml"
DEFAULT_PROBE = "build/orch-boot-1007/report.json"


def hx(value):
    return f"0x{value:08x}"


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for block in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def private(path):
    """Refuse generated analysis outside the checkout's ignored directories."""
    out = Path(path).resolve()
    root = Path(__file__).resolve().parents[2]
    if not any(out.is_relative_to(root / d) for d in ("build", "priv")):
        raise ValueError(f"analysis output must be under build/ or priv/: {path}")
    return out


def import_id(full):
    dll, name = full.split("!", 1)
    dll = dll.upper().removesuffix(".DLL")
    if name.startswith("Ordinal_"):
        name = "#" + name[8:]
    return f"{dll}!{name}"


def probe_binding(report):
    """Only dispatcher IMPORT state=shim proves a bound import."""
    rows = [r["parsed"]["imports"] for r in report.get("runs", [])
            if r.get("parsed", {}).get("imports")]
    if not rows:
        raise ValueError("probe has no parsed IMPORT binding records")
    first = {import_id(k): v["state"] for k, v in rows[0].items()}
    if any({import_id(k): v["state"] for k, v in row.items()} != first
           for row in rows[1:]):
        raise ValueError("probe plans disagree on binding; select one frozen report")
    return first


def measured_edge(report):
    line = report.get("first_blocker", {}).get("blocker", {}).get("line", "")
    found = re.search(r"unresolved control transfer to (0x[0-9a-fA-F]+).*"
                      r" from (0x[0-9a-fA-F]+)", line)
    return (int(found[2], 16), int(found[1], 16)) if found else None


def word(img, addr):
    try:
        return bt._table_word(img, addr)
    except ValueError:
        return None


def expr(vn, defs):
    if vn["space"] == "const":
        return ("const", vn["offset"])
    if vn["space"] == "ram":
        return ("load", ("const", vn["offset"]))
    return defs.get(bt._key(vn), ("unknown", vn.get("reg", vn["space"])))


def combine(op, inputs):
    if op in ("COPY", "INT_ZEXT", "INT_SEXT", "INDIRECT") and inputs:
        return inputs[0]
    if op == "LOAD":
        return ("load", inputs[1])
    if op in ("INT_ADD", "INT_SUB", "INT_MULT", "INT_AND"):
        if all(v[0] == "const" for v in inputs):
            a, b = (v[1] for v in inputs)
            value = {"INT_ADD": lambda: a + b, "INT_SUB": lambda: a - b,
                     "INT_MULT": lambda: a * b, "INT_AND": lambda: a & b}[op]()
            return ("const", value & 0xffffffff)
        return (op, *inputs)
    return ("unknown", op)


def stack_offset(expression, depth=0):
    """Offset from incoming ESP, for straight-line stack argument evidence."""
    if depth > 16:
        return None
    if expression == ("unknown", "ESP"):
        return 0
    if expression[0] in ("INT_ADD", "INT_SUB") and expression[2][0] == "const":
        base = stack_offset(expression[1], depth + 1)
        if base is not None:
            displacement = pl._sext(expression[2][1], 4)
            return base + (displacement if expression[0] == "INT_ADD" else -displacement)
    return None


def milestone_path(f, milestone):
    """Instruction PCs that can still reach a direct milestone call.

    This excludes explicit failure exits and post-milestone cleanup, without
    guessing flags or interpreting OS results. It is an intra-body CFG fact.
    """
    groups = defaultdict(list)
    for op in f["ops"]:
        groups[op["pc"]].append(op)
    targets = {o["pc"] for o in f["ops"] if o["op"] == "CALL" and
               o["inputs"] and o["inputs"][0]["space"] == "ram" and
               o["inputs"][0]["offset"] == milestone}
    if not targets:
        return None
    reverse = defaultdict(set)
    for pc, ops in groups.items():
        last = ops[-1]
        for op in ops:
            if op["op"] in ("BRANCH", "CBRANCH") and op["inputs"] and \
                    op["inputs"][0]["space"] == "ram":
                reverse[op["inputs"][0]["offset"]].add(pc)
        if last["op"] not in pl.FuncLifter.TERMINAL:
            reverse[last["next"]].add(pc)
    todo, before = list(targets), set()
    while todo:
        pc = todo.pop()
        if pc in before:
            continue
        before.add(pc)
        todo.extend(reverse.get(pc, ()))
    return before


def values(expression, img, assignments, factories, override, depth=0):
    """Bounded possible-value recovery, deliberately not a CFG proof."""
    if depth > 12:
        return set(), set()
    kind = expression[0]
    if kind == "const":
        return {expression[1]}, set()
    if kind == "return":
        return set(factories.get(expression[1], ())), set()
    if kind == "load":
        addresses, evidence = values(expression[1], img, assignments,
                                     factories, override, depth + 1)
        out = set()
        for addr in addresses:
            evidence.add(addr)
            if addr in override:
                out.update(override[addr])
            else:
                initial = word(img, addr)
                if initial is not None:
                    out.add(initial)
                out.update(assignments.get(addr, ()))
        return out, evidence
    if kind.startswith("INT_"):
        a, ea = values(expression[1], img, assignments, factories, override, depth + 1)
        b, eb = values(expression[2], img, assignments, factories, override, depth + 1)
        if len(a) * len(b) > 128:
            return set(), ea | eb
        out = set()
        for x in a:
            for y in b:
                v = {"INT_ADD": lambda: x + y, "INT_SUB": lambda: x - y,
                     "INT_MULT": lambda: x * y, "INT_AND": lambda: x & y}[kind]()
                out.add(v & 0xffffffff)
        return out, ea | eb
    return set(), set()


def control_facts(f, module):
    """Mirror lifter transfers, including p-code-relative one-past exits."""
    ops = sorted(f["ops"], key=lambda o: (o["pc"], o["seq"]))
    pcs = {o["pc"] for o in ops}
    groups = defaultdict(list)
    for i, o in enumerate(ops):
        groups[o["pc"]].append(i)
    edges = []
    for i, op in enumerate(ops):
        mnem, pc = op["op"], op["pc"]
        if mnem in ("CALL", "BRANCH", "CBRANCH") and op["inputs"]:
            vn = op["inputs"][0]
            if vn["space"] == "ram" and (mnem == "CALL" or vn["offset"] not in pcs):
                edges.append((pc, vn["offset"], mnem.lower()))
            elif mnem in ("BRANCH", "CBRANCH") and vn["space"] == "const":
                destination = i + pl._sext(vn["offset"], vn["size"])
                last = groups[pc][-1]
                if destination == last + 1 and op["next"] not in pcs:
                    edges.append((pc, op["next"], "relative_fallthrough"))
        if i != groups[pc][-1] or mnem in pl.FuncLifter.TERMINAL:
            continue
        nxt = op["next"]
        following = ops[i + 1]["pc"] if i + 1 < len(ops) else None
        if nxt in pcs or following == nxt:
            continue
        if following is not None and following > nxt and module.gap_is_nops(nxt, following):
            continue
        edges.append((pc, nxt, "fallthrough"))
    for table in f.get("jumptables", []):
        for target in table.get("targets", []):
            if target not in pcs:
                edges.append((table["pc"], target, "jumptable"))
    return sorted(set(edges))


def scan_pcode(path, idx, img, milestone):
    """Keep facts/expressions, never serialized P-code or translated bodies."""
    funcs, owners = {}, defaultdict(set)
    assignments, factories = defaultdict(set), {}
    module = pl.Module()
    module.code_reader = lambda a, n: read_bytes(img, a, n)
    with open(path) as fh:
        for line in fh:
            f = json.loads(line)
            entry = f["entry"]
            pcs = {o["pc"] for o in f["ops"]}
            for pc in pcs:
                owners[pc].add(entry)
            defs, indirect, stores, data_refs = {}, [], [], set()
            stack_words, thread_arguments = {}, {}
            fp_ops, fp_pcs, fs_pcs, userops = Counter(), set(), set(), []
            imports = defaultdict(set)
            for op in f["ops"]:
                pc, kind = op["pc"], op["op"]
                operands = op["inputs"] + op["out"]
                if kind.startswith("FLOAT_") or kind in ("INT2FLOAT", "FLOAT2FLOAT", "TRUNC", "ROUND"):
                    fp_ops[kind] += 1
                    fp_pcs.add(pc)
                if any(v.get("reg") == "FS_OFFSET" for v in operands):
                    fs_pcs.add(pc)
                if kind == "CALLOTHER":
                    uid = op["inputs"][0]["offset"] if op["inputs"] else -1
                    name = module.userops.get(uid, f"userop_{uid}")
                    userops.append((pc, uid, name))
                    if name in pl.FuncLifter.X87_USEROPS:
                        fp_ops[name] += 1
                        fp_pcs.add(pc)
                ins = [expr(v, defs) for v in op["inputs"]]
                for vn in op["inputs"]:
                    if vn["space"] in ("const", "ram") and vn["offset"] in idx.iat:
                        imports[vn["offset"]].add(pc)
                    if vn["space"] == "const" and vn["size"] == 4:
                        data_refs.add(vn["offset"])
                if kind in ("CALLIND", "BRANCHIND"):
                    indirect.append({"address": pc, "op": kind, "expression": ins[0]})
                if kind == "STORE":
                    stores.append((pc, ins[1], ins[2]))
                    sp = stack_offset(ins[1])
                    if sp is not None:
                        stack_words[sp] = ins[2]
                    if ins[1][0] == ins[2][0] == "const":
                        assignments[ins[1][1]].add(ins[2][1])
                for vn in op["out"]:
                    # Keep expression trees bounded across long basic blocks.
                    ex = combine(kind, ins)
                    if len(repr(ex)) > 2048:
                        ex = ("unknown", "expression-limit")
                    defs[bt._key(vn)] = ex
                    if vn["space"] == "ram" and ex[0] == "const":
                        assignments[vn["offset"]].add(ex[1])
                if kind in ("CALL", "CALLIND"):
                    sp = stack_offset(defs.get(("register", 16, 4), ("unknown", "ESP")))
                    if sp is not None and sp + 12 in stack_words:
                        thread_arguments[pc] = stack_words[sp + 12]
                    # x86 volatile GPRs cannot retain pre-call definitions.
                    for key in list(defs):
                        if key[0] == "register" and key[1] in (0, 4, 8):
                            del defs[key]
                    if kind == "CALL" and op["inputs"][0]["space"] == "ram":
                        defs[("register", 0, 4)] = ("return", op["inputs"][0]["offset"])
            eax = defs.get(("register", 0, 4))
            if f["size"] <= 64 and eax and eax[0] == "const":
                factories[entry] = {eax[1]}
            # Boot_trace includes thunked imports not directly present as IAT operands.
            for target in idx.funcs[entry]["imports"]:
                imports.setdefault(target, set())
            funcs[entry] = {"name": f["name"], "instruction_count": len(pcs),
                            "pcs": pcs, "edges": control_facts(f, module),
                            "indirect": indirect, "stores": stores,
                            "data_refs": data_refs, "fp_ops": fp_ops,
                            "fp_pcs": fp_pcs, "fs_pcs": fs_pcs,
                            "userops": userops, "imports": imports,
                            "thread_arguments": thread_arguments,
                            "milestone_path": milestone_path(f, milestone)}
    return funcs, owners, assignments, factories


def read_bytes(img, address, size):
    try:
        return img.read(address - img.image_base, size)
    except Exception:
        return None


def target(idx, va):
    try:
        return idx.target(va)
    except ValueError:
        return "function", va


def table_refs(img, address, idx):
    """A referenced data base whose first slots form a code-pointer run.

    Deliberately a candidate only: an address reference is not a call.
    Single-slot interfaces are handled by indirect expressions/factories.
    """
    result = []
    for n in range(64):
        va = word(img, address + 4 * n)
        if va is None or va == 0:
            break
        kind, final = target(idx, va)
        if kind != "function" or final not in idx.funcs:
            break
        result.append((address + 4 * n, final))
    return result if len(result) >= 2 else []


def recover_sites(funcs, owners, idx, img, assignments, factories, mode):
    """Recover a closed reviewed driver table, plus explicitly tentative refs."""
    driver = word(img, 0x72c0d0 + 4 * mode)
    override = {0x7c0d48: {driver}} if driver else {}
    constructors = {word(img, 0x6cd574 + 4 * i) for i in range(66)} - {None, 0}
    c_initializers = {word(img, 0x6cd680 + 4 * i) for i in range(7)} - {None, 0}
    for entry, f in funcs.items():
        old = {pc: (kind, detail) for pc, kind, detail in
               idx.funcs[entry]["callind"] + idx.funcs[entry].get("jmpind", [])}
        for site in f["indirect"]:
            pc = site["address"]
            kind, detail = old.get(pc, ("jumptable", None))
            site.update(classification=kind, detail=detail, targets=[], imports=[],
                        slots=[], confidence="unresolved", recovery="none")
            recovered, slots = values(site["expression"], img, assignments,
                                       factories, override)
            if kind == "import":
                site["imports"] = [detail]
                site["confidence"], site["recovery"] = "exact", "IAT"
                continue
            if kind == "direct_const":
                recovered.add(detail)
            initializer_table = False
            if entry == 0x684ae2 and site["op"] == "CALLIND":
                recovered.update(c_initializers)
                slots.update(0x6cd680 + 4 * i for i in range(7))
                initializer_table = True
            if entry == 0x684c97 and pc == 0x684cf7:
                recovered.update(constructors)
                slots.update(0x6cd574 + 4 * i for i in range(66))
                initializer_table = True
            if kind == "table" and detail:
                base, disp = detail
                pointers = override.get(base, set()) or assignments.get(base, set())
                initial = word(img, base)
                if initial:
                    pointers = set(pointers) | {initial}
                for ptr in pointers:
                    val = word(img, (ptr + disp) & 0xffffffff)
                    if val is not None:
                        recovered.add(val)
                        slots.add(ptr + disp)
            # Some Ghidra wrappers hold the selected table in a register.
            if entry == 0x4f2870 and kind == "struct" and driver:
                val = word(img, driver + detail[1])
                if val:
                    recovered = {val}
                    slots = {driver + detail[1]}
            if entry == 0x401590:
                selected = {0x4015e0: 0x70749c, 0x4015ed: 0x7089e8,
                            0x4015fd: 0x7074a0}
                if pc in selected:
                    slot = selected[pc]
                    val = word(img, slot)
                    if val:
                        recovered = {val}
                        slots = {slot}
            for va in recovered:
                how, final = target(idx, va)
                if how == "import" or va in idx.iat:
                    site["imports"].append(final if how == "import" else va)
                elif final in idx.funcs or va in owners:
                    site["targets"].append(final)
            site["targets"] = sorted(set(site["targets"]))
            site["imports"] = sorted(set(site["imports"]))
            site["slots"] = sorted(slots)
            if site["targets"] or site["imports"]:
                reviewed = initializer_table or (kind == "table" and detail[0] == 0x7c0d48) or \
                           entry in (0x4f2870, 0x401590)
                site["confidence"] = "exact" if kind == "direct_const" else \
                                     "profile" if reviewed else "candidate"
                site["recovery"] = "constant target" if kind == "direct_const" else \
                                   "profile table" if reviewed else "linear data reference"
            site["target_owners"] = {dest: sorted(owners[dest]) for dest in site["targets"]
                                     if dest in owners}
        # Constant code refs include callback registrations, also EH filters.
        f["callback_candidates"] = [(entry, va) for va in idx.funcs[entry]["fnrefs"]]
        f["table_candidates"] = []
        for address in sorted(f["data_refs"]):
            f["table_candidates"].extend(table_refs(img, address, idx))
        f["thread_starts"] = {}
        for pc, expression in f["thread_arguments"].items():
            possible, slots = values(expression, img, assignments, factories, override)
            candidates = sorted(dest for dest in possible if dest in idx.funcs)
            if candidates:
                f["thread_starts"][pc] = {"targets": candidates,
                                          "evidence": "linear guest-stack argument 3",
                                          "slots": sorted(slots)}


def reach_stage(st, funcs, idx, img, global_stop, boundaries, diagnostics=False):
    roots = [target(idx, r)[1] for r in bt._stage_roots(st, img)]
    stop = set(global_stop) | set(st.get("stop", []))
    stop |= boundaries - set(roots)
    reached, parents, certainty = {}, {}, {}
    q = deque((r, None, "declared root", "declared") for r in roots)
    while q:
        va, parent, evidence, confidence = q.popleft()
        if va not in funcs or va in stop:
            continue
        if va in reached and not (certainty[va] == "candidate" and confidence != "candidate"):
            continue
        reached[va] = len(reached)
        parents[va] = {"parent": parent, "evidence": evidence}
        certainty[va] = confidence
        f = funcs[va]
        successors = []
        for pc, dest, kind in f["edges"]:
            how, dest = target(idx, dest)
            if how == "function":
                # Follow an interior edge into its exact instruction owners.
                for owner in f["target_owners"].get(dest, [dest]):
                    successors.append((owner, f"{kind} {hx(pc)} -> {hx(dest)}", confidence))
        for site in f["indirect"]:
            for dest in site["targets"]:
                for owner in site.get("target_owners", {}).get(dest, [dest]):
                    successors.append((owner, f"{site['op']} {hx(site['address'])}: "
                                        f"{site['recovery']}", "candidate" if
                                        site["confidence"] == "candidate" else confidence))
        for slot, dest in f["table_candidates"] + f["callback_candidates"]:
            successors.append((dest, f"pointer reference {hx(slot)} -> {hx(dest)}",
                               "candidate"))
        for dest, evidence, confidence in successors:
            q.append((dest, va, evidence, confidence))
    return reached, parents, certainty


def witness(va, parents):
    path, seen = [], set()
    while va is not None and va not in seen:
        seen.add(va)
        path.append(va)
        va = parents[va]["parent"]
    return list(reversed(path))


def hazard(address, kind, function, evidence, fix, **extra):
    return {"address": address, "kind": kind, "owning_function": function,
            "evidence": evidence, "suggested_fix_category": fix, **extra}


def function_hazards(va, funcs, owners, idx, binding):
    f = funcs[va]
    out = []
    for pc, original, transfer in f["edges"]:
        how, dest = target(idx, original)
        if how == "import" or dest in f["pcs"]:
            continue
        if dest not in funcs:
            owning = sorted(owners.get(dest, ()))
            kind = "cross_function_interior" if owning else "missing_control_target"
            out.append(hazard(pc, kind, va,
                              f"exported {transfer} to {hx(original)}; terminal {hx(dest)} "
                              f"has no dispatch entry; exact instruction owners="
                              + ",".join(map(hx, owning)),
                              "recover_tail_entry" if owning else "recover_missing_body",
                              target=dest, target_owners=owning, transfer=transfer,
                              conditional=transfer in ("cbranch", "fallthrough", "relative_fallthrough"),
                              confidence="exact"))
    overlapping = sorted(pc for pc in f["pcs"] if len(owners[pc]) > 1)
    if overlapping:
        out.append(hazard(overlapping[0], "overlapping_body", va,
                          f"{len(overlapping)} instruction starts have multiple exported owners",
                          "reconcile_body_ownership", addresses=overlapping, confidence="exact"))
    for site in f["indirect"]:
        for dest in site["targets"]:
            if dest not in funcs and dest not in f["pcs"]:
                owning = sorted(owners.get(dest, ()))
                out.append(hazard(site["address"], "cross_function_interior", va,
                                  f"{site['op']} recovered target {hx(dest)} has no "
                                  "dispatch entry; candidate/profile conditions apply",
                                  "recover_tail_entry", target=dest, target_owners=owning,
                                  conditional=True, confidence=site["confidence"]))
        if site["confidence"] not in ("exact", "profile"):
            out.append(hazard(site["address"], "unresolved_indirect", va,
                              f"{site['op']} classified {site['classification']}; "
                              f"detail={site['detail']}; recovery={site['recovery']}; "
                              "candidate targets are not a complete-target proof",
                              "resolve_callback_or_vtable", op=site["op"],
                              targets=site["targets"], data_slots=site["slots"],
                              confidence=site["confidence"]))
    imp_sites = {slot: set(pcs) for slot, pcs in f["imports"].items()}
    for site in f["indirect"]:
        for slot in site["imports"]:
            imp_sites.setdefault(slot, set()).add(site["address"])
    for pc, dest, kind in f["edges"]:
        how, slot = target(idx, dest)
        if how == "import":
            imp_sites.setdefault(slot, set()).add(pc)
    for slot, pcs in imp_sites.items():
        identity = import_id(idx.iat[slot])
        state = binding.get(identity, "unreported")
        if state != "shim":
            out.append(hazard(min(pcs) if pcs else va, "unbound_import", va,
                              f"{identity} IAT={hx(slot)} frozen probe IMPORT state={state}",
                              "bind_import_contract", import_name=identity, iat=slot,
                              binding=state, addresses=sorted(pcs), confidence="exact"))
        if identity == "KERNEL32!CreateThread":
            matched = {pc: f["thread_starts"][pc] for pc in pcs if pc in f["thread_starts"]}
            starts = sorted({dest for v in matched.values() for dest in v["targets"]})
            if not starts:
                starts = sorted(dest for _, dest in f["callback_candidates"])
            out.append(hazard(min(pcs) if pcs else va, "thread_creation", va,
                              f"CreateThread import reference; start candidates="
                              + ",".join(map(hx, starts)) + ("; linear stack argument-3 evidence"
                              if matched else "; same-function code references only; argument-3 unconfirmed"),
                              "guest_thread_teb_stack_dispatch", targets=starts,
                              argument3_recovered=bool(matched),
                              confidence="candidate"))
        if identity in ("KERNEL32!RaiseException", "KERNEL32!UnhandledExceptionFilter",
                        "KERNEL32!SetUnhandledExceptionFilter"):
            out.append(hazard(min(pcs) if pcs else va, "exception_api", va,
                              f"{identity} on the static path; registration is not unwinding",
                              "exception_policy_or_unwind", import_name=identity,
                              confidence="exact"))
    if f["fp_ops"]:
        out.append(hazard(min(f["fp_pcs"]), "fpu_semantics", va,
                          f"{sum(f['fp_ops'].values())} floating/FPU ops at "
                          f"{len(f['fp_pcs'])} instruction starts; double-backed x87; "
                          "sticky exceptions/tag word/extended range remain fidelity risks",
                          "verify_x87_semantics", operation_counts=dict(sorted(f["fp_ops"].items())),
                          heavy=sum(f["fp_ops"].values()) >= 20, confidence="exact"))
    if f["fs_pcs"]:
        out.append(hazard(min(f["fs_pcs"]), "seh_fs_dependence", va,
                          f"FS_OFFSET at {len(f['fs_pcs'])} instructions; requires thread TEB "
                          "and exception-chain memory; FS use alone does not prove exception dispatch",
                          "guest_thread_teb_stack_dispatch", addresses=sorted(f["fs_pcs"]),
                          confidence="exact"))
    seh = sorted(t for t in idx.funcs[va]["calls"] if
                 any(n in idx.name(t) for n in ("SEH", "EH_prolog", "EH_epilog", "CxxFrameHandler")))
    if seh:
        out.append(hazard(va, "seh_helper_dependence", va,
                          "direct SEH/EH helper targets=" + ",".join(map(hx, seh)) +
                          "; caller-frame manipulation requires literal guest stack semantics",
                          "verify_seh_frame_semantics", targets=seh, confidence="exact"))
    supported = {"LOCK", "UNLOCK", "XACQUIRE", "XRELEASE", "rdtsc", "segment"} | \
                set(pl.FuncLifter.X87_USEROPS)
    for pc, uid, name in f["userops"]:
        if name in ("swi", "in", "out"):
            # INT n / INTO / IN / OUT: the instruction raises a guest
            # exception when it executes. The runtime has no SEH delivery, so
            # it stops there (d2r_interrupt / d2r_privileged -> d2r_trap).
            out.append(hazard(pc, "lift_trap", va,
                              f"CALLOTHER id={uid} name={name}; intentional CPU exception trap",
                              "exception_policy_or_unwind", confidence="exact"))
        elif name not in supported and not name.startswith("cpuid"):
            out.append(hazard(pc, "userop_hook", va,
                              f"CALLOTHER id={uid} name={name}; d2r_callother hook",
                              "implement_userop", confidence="exact"))
    return out


def lift_check(pcode, reached, img, idx):
    """Ask the actual lifter for static traps; don't save its translated C."""
    class Capture(pl.FuncLifter):
        def __init__(self, *args):
            super().__init__(*args)
            self.sites = []

        def trap(self, reason):
            self.sites.append((self.cur["pc"], reason))
            super().trap(reason)

    module = pl.Module()
    module.code_reader = lambda a, n: read_bytes(img, a, n)
    module.functions = {e: {} for e in idx.funcs}
    hazards, reasons = defaultdict(list), Counter()
    with open(pcode) as fh:
        for line in fh:
            f = json.loads(line)
            if f["entry"] not in reached:
                continue
            lifter = Capture(f, module, set(idx.funcs))
            try:
                lifter.emit()
            except pl.LiftError as exc:
                hazards[f["entry"]].append(hazard(f["entry"], "lift_error", f["entry"],
                                                  str(exc), "repair_lifter", confidence="exact"))
            for pc, reason in sorted(set(lifter.sites)):
                reasons[reason] += 1
                if reason.startswith("INT") and reason.endswith("-swi"):
                    continue  # already classified, at the exact pc above
                hazards[f["entry"]].append(hazard(pc, "lift_trap", f["entry"],
                                                  "current FuncLifter.trap: " + reason,
                                                  "repair_lifter", confidence="exact"))
    return hazards, dict(sorted(reasons.items()))


def analyze(args):
    out = private(args.out)
    out.mkdir(parents=True, exist_ok=True)
    paths = {"meta": args.meta, "pcode": args.pcode, "exe": args.exe,
             "stages": args.stages, "probe": args.probe,
             "analyzer": "tools/recomp/menu_path.py", "boot_trace": "tools/recomp/boot_trace.py",
             "lifter": "tools/recomp/pcodelift.py"}
    hashes = {k: digest(p) for k, p in paths.items()}
    print("menu_path: building fresh boot_trace index", flush=True)
    raw = bt.build_index(args.meta, args.pcode, args.exe)
    index_path = out / "index.json"
    index_path.write_text(json.dumps(raw))
    idx = bt.Index(index_path)
    img = bt._image(args.exe)
    _, profile, stages = bt._load_boot(args.stages)
    report = json.loads(Path(args.probe).read_text())
    binding = probe_binding(report)
    print("menu_path: scanning exact instruction owners and control transfers", flush=True)
    funcs, owners, assignments, factories = scan_pcode(args.pcode, idx, img,
                                                     next(s["va"] for s in stages if s["id"] == "winmain"))
    for f in funcs.values():
        f["target_owners"] = {dest: sorted(owners[dest]) for _, dest, _ in f["edges"]
                              if dest in owners}
    # Recovered jump-table targets come from the export, already in control edges.
    # Exclude these sites from the unresolved-indirect census when in-body.
    for va, f in funcs.items():
        unresolved_pcs = {x[0] for x in idx.funcs[va].get("jmpind", [])}
        f["indirect"] = [s for s in f["indirect"] if
                         s["op"] == "CALLIND" or s["address"] in unresolved_pcs]
    recover_sites(funcs, owners, idx, img, assignments, factories, profile.get("video_mode", 1))
    boundaries = {s["va"] for s in stages}
    stage_rows, union, first = [], {}, {}
    all_hazards = []
    per_function = {va: function_hazards(va, funcs, owners, idx, binding) for va in funcs}
    for st in sorted(stages, key=lambda s: s["order"]):
        # "replace" is a proposed seam, not evidence that the frozen library
        # already overrides this address. Keep its hazards in the inventory.
        skip = st.get("action") == "skip"
        reached, parents, certainty = reach_stage(st, funcs, idx, img,
                                                profile.get("stop", []), boundaries)
        diag_stop = profile.get("stop", []) + profile.get("diag_stop", [])
        core, _, _ = reach_stage(st, funcs, idx, img, diag_stop, boundaries)
        new = [va for va in reached if va not in union] if not skip else []
        row = {"id": st["id"], "order": st["order"], "root": st["va"],
               "action": st["action"], "excluded": skip,
               "function_count": len(reached), "core_function_count": len(core),
               "new_function_count": len(new), "functions": sorted(reached),
               "core_functions": sorted(core), "new_functions": sorted(new),
               "candidate_function_count": sum(certainty[v] == "candidate" for v in reached)}
        stage_rows.append(row)
        for va in new:
            union[va] = st["id"]
            first[va] = (st, parents, certainty, core)
            for h in per_function[va]:
                h.update(stage=st["id"], stage_order=st["order"],
                         owning_name=funcs[va]["name"], path=witness(va, parents),
                         reach_confidence=certainty[va], lane="core" if va in core else "diagnostic")
                if funcs[va]["milestone_path"] is not None:
                    h["can_continue_to_winmain"] = h["address"] in funcs[va]["milestone_path"]
                all_hazards.append(h)
    print(f"menu_path: checking current lifter on {len(union)} reached bodies", flush=True)
    extra, trap_reasons = lift_check(args.pcode, union, img, idx)
    for va, hazards in extra.items():
        st, parents, certainty, core = first[va]
        for h in hazards:
            h.update(stage=st["id"], stage_order=st["order"], owning_name=funcs[va]["name"],
                     path=witness(va, parents), reach_confidence=certainty[va],
                     lane="core" if va in core else "diagnostic")
            all_hazards.append(h)
    all_hazards.sort(key=lambda h: (h["stage_order"], h["address"], h["kind"], h["owning_function"]))
    for i, h in enumerate(all_hazards):
        h["id"] = f"MP-{i + 1:04d}"
    resolutions = []
    for va in union:
        for s in funcs[va]["indirect"]:
            if not s["targets"] and s["confidence"] != "profile":
                continue
            resolutions.append({"address": s["address"], "owning_function": va,
                                "stage": union[va], "stage_order": first[va][0]["order"],
                                "op": s["op"], "targets": s["targets"],
                                "data_slots": s["slots"], "confidence": s["confidence"],
                                "evidence": s["recovery"],
                                "complete_under_profile": s["confidence"] in ("exact", "profile")})
    resolutions.sort(key=lambda s: (s["stage_order"], s["address"], s["owning_function"]))
    counts = dict(sorted(Counter(h["kind"] for h in all_hazards).items()))
    for row in stage_rows:
        row["new_hazards"] = dict(sorted(Counter(h["kind"] for h in all_hazards
                                                 if h["stage"] == row["id"]).items()))
    # Stage order is not instruction order. Rank unconditional interior jumps
    # with the shortest stage-local call witness first. Conditioned fall-outs,
    # diagnostic branches and speculative pointer refs follow them.
    blocking = [h for h in all_hazards if h["kind"] == "cross_function_interior" and
                not h.get("conditional") and h["lane"] == "core" and
                h["reach_confidence"] != "candidate" and h.get("can_continue_to_winmain", True)]
    blocking.sort(key=lambda h: (h["stage_order"], len(h["path"]), h["address"]))
    predicted = (blocking[0]["address"], blocking[0]["target"]) if blocking else None
    measured = measured_edge(report)
    matching = [h["id"] for h in all_hazards if h["address"] == (measured or (None,))[0]
                and h.get("target") == (measured or (None, None))[1]]
    result = {"schema": "d2r-menu-path/1", "inputs": paths, "sha256": hashes,
              "profile": {k: profile[k] for k in ("entry", "cmdline", "video_mode", "first_frame")},
              "function_count": len(funcs), "reached_functions": len(union),
              "probe_bound": sum(v == "shim" for v in binding.values()),
              "probe_imports": len(binding), "counts": counts, "stages": stage_rows,
              "hazards": all_hazards, "resolutions": resolutions,
              "unique_unbound_imports": len({h["import_name"] for h in all_hazards if h["kind"] == "unbound_import"}),
              "lifter_trap_reasons": trap_reasons,
              "validation": {"prediction_method": "exclude CRT transfers unable to continue to WinMain; earliest core stage, unconditional interior transfer, shortest witness",
                             "predicted_first": list(predicted) if predicted else [],
                             "measured_first": list(measured) if measured else [],
                             "first_matches": predicted == measured and measured is not None,
                             "measured_edge_present": bool(matching), "matching_hazard_ids": matching}}
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n")
    # No raw ops, bytes, strings, or generated C in these fact reports.
    (out / "reach.json").write_text(json.dumps({hx(va): {
        "stage": union[va], "name": funcs[va]["name"],
        "parent": first[va][1][va], "confidence": first[va][2][va],
        "indirect": [{k: v for k, v in s.items() if k != "expression"}
                     for s in funcs[va]["indirect"]]}
        for va in sorted(union)}, indent=2) + "\n")
    if {k: digest(p) for k, p in paths.items()} != hashes:
        raise ValueError("inputs changed during analysis; reports are provisional")
    if args.facts:
        write_facts(result, args.facts)
    if args.doc:
        write_doc(result, args.doc, args.out)
    print_summary(result)
    return 0


def toml_value(value):
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, str):
        return json.dumps(value, ensure_ascii=False)
    if isinstance(value, int):
        return str(value)
    if isinstance(value, list):
        return "[" + ", ".join(toml_value(v) for v in value) + "]"
    if isinstance(value, dict):
        return "{ " + ", ".join(f"{toml_value(k)} = {toml_value(v)}" for k, v in value.items()) + " }"
    raise ValueError(f"unsupported TOML value {type(value)}")


def write_facts(result, path):
    lines = ["# Facts only; generated by tools/recomp/menu_path.py. No game code.",
             '# Stage order is a static first-reached attribution, not an execution trace.',
             f'schema = "{result["schema"]}"', f'cmdline = {toml_value(result["profile"]["cmdline"])}',
             f'reached_functions = {result["reached_functions"]}',
             f'probe_bound = {result["probe_bound"]}', f'probe_imports = {result["probe_imports"]}',
             f'unique_unbound_imports = {result["unique_unbound_imports"]}',
             "", "[inputs]"]
    for k, v in result["inputs"].items():
        lines.append(f"{k} = {toml_value(v)}")
        lines.append(f"{k}_sha256 = {toml_value(result['sha256'][k])}")
    lines.extend(["", "[validation]"])
    lines.extend(f"{k} = {toml_value(v)}" for k, v in result["validation"].items())
    lines.extend(["", "[hazard_counts]"])
    lines.extend(f"{k} = {v}" for k, v in result["counts"].items())
    for stage in result["stages"]:
        lines.extend(["", "[[stage]]"])
        for k, v in stage.items():
            lines.append(f"{k} = {toml_value(v)}")
    for resolution in result["resolutions"]:
        lines.extend(["", "[[resolution]]"])
        for k, v in resolution.items():
            lines.append(f"{k} = {hx(v) if k in ('address', 'owning_function') else toml_value(v)}")
    for h in result["hazards"]:
        lines.extend(["", "[[hazard]]"])
        for k, v in h.items():
            if k in ("address", "owning_function", "target", "iat"):
                lines.append(f"{k} = {hx(v)}")
            else:
                lines.append(f"{k} = {toml_value(v)}")
    content = "\n".join(lines) + "\n"
    parsed = tomllib.loads(content)
    assert len(parsed["hazard"]) == len(result["hazards"])
    Path(path).write_text(content)


def print_summary(result):
    print(f"menu_path: functions exported={result['function_count']} reached={result['reached_functions']}")
    print(f"menu_path: frozen probe binding={result['probe_bound']}/{result['probe_imports']}")
    print(f"menu_path: non-IAT target recoveries={len(result['resolutions'])} "
          f"unique unbound imports={result['unique_unbound_imports']}")
    for st in result["stages"]:
        print(f"stage {st['order']:02d} {st['id']}: functions={st['function_count']} "
              f"core={st['core_function_count']} new={st['new_function_count']} "
              f"hazards={sum(st['new_hazards'].values())} excluded={st['excluded']}")
    print("hazards: " + ", ".join(f"{k}={v}" for k, v in result["counts"].items()))
    val = result["validation"]
    print("predicted first: " + " -> ".join(map(hx, val["predicted_first"])))
    print("measured first: " + " -> ".join(map(hx, val["measured_first"])))
    print(f"first matches={val['first_matches']} measured edge present={val['measured_edge_present']}")
    print("current-lifter trap reasons: " + json.dumps(result["lifter_trap_reasons"], sort_keys=True))


def write_doc(result, path, out):
    lines = ["# Main-menu path hazard map", "",
             "Static census of the 1.14b process-entry-to-menu slice for `-w -ns`. "
             "This predicts repair candidates ahead of the native probe. It does not "
             "claim that every enumerated hazard will execute or that the menu has run.", "",
             "Reproduce from the repository root:", "", "```sh",
             f"python3 tools/recomp/menu_path.py analyze --out {out} "
             "--facts metadata/boot/menu_path.toml --doc docs/reversing/MENU_PATH.md",
             "python3 tools/recomp/menu_path.py check metadata/boot/menu_path.toml",
             "python3 tools/recomp/menu_path.py selftest", "```", "",
             "The tool reuses `boot_trace.py` read-only: import-thunk decoding, "
             "per-op indirect classification, stage declarations and PE reads. "
             "It builds a fresh private index, streams the canonical P-code to "
             "map exact instruction owners, and follows direct calls, direct tail "
             "branches, non-NOP fallthroughs, and recovered jump-table targets. "
             "P-code-relative one-past branches are treated as architectural "
             "fallthroughs. Function size is not used to guess body membership.", "",
             "Declared initializer arrays and callback roots are expanded. "
             "The video profile selects `[0x72c0d0 + 4*1] = 0x747e00` for the active "
             "table at `0x7c0d48`. Modstate 4 uses the launcher getter/release slots "
             "at `0x70749c/0x7074a0`, interface `0x7089e8` and run `0x430fc0`. "
             "These are reviewed profile assumptions from BOOT.md. Generic table "
             "values are recovered from bounded linear expressions, PE data words, "
             "constant global writes and small constant-return factories. "
             "Same-function code references and referenced contiguous pointer "
             "runs add tentative callback/vtable roots. Candidate recovery never "
             "removes an unresolved-indirect hazard.", "",
             "Each primary stage VA is a traversal boundary for other stages. "
             "Explicit stop lists and skipped sound are honored. Stages marked "
             "`replace` remain included: a proposed native seam is not evidence "
             "of an installed override in the frozen probe. Counts describe per-stage reachability, with hazards "
             "attributed once to the first stage reaching their owning function. "
             "`core` traversal stops the diagnostic helpers declared in boot_path.toml; "
             "the full traversal retains their hazards, marked `diagnostic`.", "",
             "Import binding comes from the frozen probe's parsed `IMPORT` records. "
             "Only `state=shim` is bound; declarations, registrar counts and live "
             "adapter edits are not substituted. DLL suffixes and ordinal spellings "
             "are normalized. The actual current `FuncLifter` is run in memory on "
             "all reached bodies to capture static lift traps, without saving "
             "translated game code. FPU and FS/SEH dependencies are requirements "
             "and fidelity risks, not automatically traps. Historical DT-004/005/006/008/009 "
             "bugs documented as fixed are not counted as current failures.", "",
             f"Exported bodies: **{result['function_count']}**. Reached union: "
             f"**{result['reached_functions']}**. Frozen probe binding: "
             f"**{result['probe_bound']}/{result['probe_imports']}**. "
             f"Non-IAT target recoveries: **{len(result['resolutions'])}** "
             f"(including tentative candidates). Unique unbound imported APIs: "
             f"**{result['unique_unbound_imports']}**. Hazard counts below are records "
             "per owner/API or transfer site, so the same API can appear more than once.", "",
             "| Stage | Reach | Core | New | Tentative reach | New hazards |",
             "| --- | ---: | ---: | ---: | ---: | ---: |"]
    for st in result["stages"]:
        label = st["id"] + (" (excluded)" if st["excluded"] else "")
        lines.append(f"| {st['order']}: {label} | {st['function_count']} | "
                     f"{st['core_function_count']} | {st['new_function_count']} | "
                     f"{st['candidate_function_count']} | {sum(st['new_hazards'].values())} |")
    lines.extend(["", "| Hazard kind | Count |", "| --- | ---: |"])
    lines.extend(f"| {k} | {v} |" for k, v in result["counts"].items())
    val = result["validation"]
    predicted = " → ".join(map(hx, val["predicted_first"])) or "none"
    measured = " → ".join(map(hx, val["measured_first"])) or "none"
    lines.extend(["", f"Predicted first ranked interior transfer: **{predicted}**. "
                  f"Measured first blocker: **{measured}**. "
                  f"First-edge match: **{val['first_matches']}**; "
                  f"measured edge in inventory: **{val['measured_edge_present']}**.", "",
                  "The first edge is attributed to `crt_entry`: its direct witness "
                  "is `0x6854f2 → 0x685312 → 0x68e2a7 (__ioinit) → 0x68c945`. "
                  "This precedes `__cinit`. The probe's `crt_static_init` label comes "
                  "from first-import stage metadata, not an observed function-entry "
                  "trace; the source and target addresses agree.", "",
                  "The prediction first excludes transfers in the CRT main body "
                  "whose intra-body CFG cannot continue to the WinMain call "
                  "(failure exits and later cleanup). It then ranks unconditional interior transfers in the "
                  "earliest core stage by shortest root-to-owner witness, then "
                  "instruction address. The probe is read only for binding and "
                  "comparison; its blocker does not influence ranking. This is "
                  "a repair-priority heuristic, not a path-sensitive execution-order proof. "
                  "Conditional branches, returning fatal helpers, worker schedules "
                  "and guarded unbound imports can change the actual first blocker.", "",
                  "Machine-readable facts are in `metadata/boot/menu_path.toml`; "
                  "each hazard records a source address, owning function, stage, "
                  "evidence, confidence, witness path and suggested fix category. "
                  "`functions` and `new_functions` list addresses per stage. "
                  "`[[resolution]]` records preserve non-IAT target recovery, "
                  "including driver slot addresses, constructor arrays and tentative "
                  "targets. `complete_under_profile` is conditional on the reviewed "
                  "bring-up configuration; candidate records always set it false. "
                  f"`{out}/report.json` and `reach.json` add per-function "
                  "indirect recovery and parent-edge evidence. Input SHA-256 values "
                  "are pinned in the TOML; input drift during a run fails the tool.", "",
                  "Limits: raw exports omit unrecovered instructions, noncontiguous "
                  "bodies may have gaps, and jump tables may be incomplete. "
                  "Linear expressions have no CFG join proof or alias analysis; "
                  "global writes are possibilities without initialization-order proof. "
                  "Function-pointer references can be destructors, exception filters "
                  "or later gameplay callbacks. Referenced pointer runs may overreach "
                  "adjacent tables. Runtime-created control-list callbacks and "
                  "GetProcAddress results may remain unknown. Every such unresolved "
                  "site stays listed; no finite target list here proves completeness. "
                  "Thread starts from code references are candidates pending "
                  "argument-3 confirmation; the metadata flags sites with additional "
                  "linear guest-stack evidence. OS/profile branches and fatal/error paths "
                  "are not interpreted symbolically. There is no native Apple, "
                  "gameplay or first-menu-frame execution claim.", ""])
    Path(path).write_text("\n".join(lines))


def check(path):
    facts = tomllib.loads(Path(path).read_text())
    assert facts["schema"] == "d2r-menu-path/1"
    hazards = facts["hazard"]
    assert len({h["id"] for h in hazards}) == len(hazards)
    assert [h["stage_order"] for h in hazards] == sorted(h["stage_order"] for h in hazards)
    assert dict(Counter(h["kind"] for h in hazards)) == facts["hazard_counts"]
    stmap = {s["id"]: s for s in facts["stage"]}
    for h in hazards:
        assert h["owning_function"] in stmap[h["stage"]]["new_functions"]
        assert h["evidence"] and h["suggested_fix_category"]
        assert h["path"][-1] == h["owning_function"]
    for st in facts["stage"]:
        assert len(st["functions"]) == st["function_count"]
        assert len(st["new_functions"]) == st["new_function_count"]
    for resolution in facts.get("resolution", []):
        assert resolution["complete_under_profile"] == (resolution["confidence"] in ("exact", "profile"))
        assert resolution["owning_function"] in stmap[resolution["stage"]]["functions"]
    for k in facts["inputs"]:
        if k.endswith("_sha256"):
            continue
        assert digest(facts["inputs"][k]) == facts["inputs"][k + "_sha256"], f"input drift: {k}"
    print(f"menu_path check: {len(stmap)} stages, {len(hazards)} hazards, schema/counts/owners/provenance OK")
    val = facts["validation"]
    print(f"first matches={val['first_matches']} measured edge present={val['measured_edge_present']}")
    return 0


def selftest():
    # Independently authored miniature control-flow facts, no game bytes.
    c = lambda n: {"space": "const", "offset": n, "size": 4}
    r = lambda n: {"space": "ram", "offset": n, "size": 4}
    def op(pc, nxt, seq, kind, ins):
        return {"pc": pc, "next": nxt, "seq": seq, "op": kind, "inputs": ins, "out": []}
    m = pl.Module()
    f = {"entry": 0x1000, "ops": [op(0x1000, 0x1005, 0, "CALL", [r(0x2000)])]}
    assert control_facts(f, m) == [(0x1000, 0x1005, "fallthrough"), (0x1000, 0x2000, "call")]
    f["ops"] = [op(0x1000, 0x1002, 0, "BRANCH", [r(0x2010)])]
    assert control_facts(f, m) == [(0x1000, 0x2010, "branch")]
    f["ops"] = [op(0x1000, 0x1002, 0, "CBRANCH", [c(1), c(1)])]
    assert (0x1000, 0x1002, "relative_fallthrough") in control_facts(f, m)
    m.code_reader = lambda a, n: b"\x90" * n
    f["ops"] = [op(0x1000, 0x1001, 0, "COPY", []), op(0x1003, 0x1004, 1, "RETURN", [])]
    assert control_facts(f, m) == []
    assert import_id("ws2_32.DLL!Ordinal_23") == "WS2_32!#23"
    assert probe_binding({"runs": [{"parsed": {"imports": {"X.dll!F": {"state": "none"}}}}]}) == {"X!F": "none"}
    assert measured_edge({"first_blocker": {"blocker": {"line":
        "unresolved control transfer to 0x00002010 (f+0x10) from 0x00001000"}}}) == (0x1000, 0x2010)
    class Image:
        image_base = 0
        def read(self, addr, n):
            return {0x3000: 0x4000, 0x4004: 0x2010}.get(addr, 0).to_bytes(n, "little")
    vals, evidence = values(("load", ("INT_ADD", ("load", ("const", 0x3000)),
                                     ("const", 4))), Image(), {}, {}, {})
    assert vals == {0x2010} and evidence == {0x3000, 0x4004}
    sample = toml_value({"pc": 0x1000, "kind": "branch", "a": [True, "x"]})
    assert tomllib.loads("x = " + sample)["x"]["a"] == [True, "x"]
    assert stack_offset(("INT_SUB", ("unknown", "ESP"), ("const", 12))) == -12
    f["ops"] = [op(0x1000, 0x1002, 0, "CBRANCH", [r(0x1008), c(1)]),
                op(0x1002, 0x1004, 1, "CALL", [r(0x9000)]),
                op(0x1004, 0x1005, 2, "RETURN", []),
                op(0x1008, 0x1009, 3, "BRANCH", [r(0xdead)])]
    assert milestone_path(f, 0x9000) == {0x1000, 0x1002}
    class FakeIndex:
        funcs = {0x1000: {"imports": [], "calls": []}, 0x2000: {"imports": [], "calls": []}}
        iat = {}
        def target(self, address):
            return "function", address
    fake = {0x1000: {"pcs": {0x1000}, "edges": [(0x1000, 0x2010, "branch")],
                     "indirect": [], "imports": {}, "fp_ops": {}, "fs_pcs": set(),
                     "userops": [], "thread_starts": {}}}
    owners = {0x1000: {0x1000}, 0x2010: {0x2000}}
    hs = function_hazards(0x1000, fake, owners, FakeIndex(), {})
    assert hs[0]["kind"] == "cross_function_interior" and hs[0]["target_owners"] == [0x2000]
    fake[0x1000]["edges"] = []
    fake[0x1000]["indirect"] = [{"address": 0x1000, "op": "CALLIND", "targets": [0x1000],
                               "imports": [], "confidence": "candidate", "classification": "global",
                               "detail": 0x3000, "recovery": "linear data reference", "slots": [0x3000]}]
    hs = function_hazards(0x1000, fake, owners, FakeIndex(), {})
    assert len(hs) == 1 and hs[0]["kind"] == "unresolved_indirect"
    print("menu_path selftest: 13 synthetic control-flow/binding/data-recovery/TOML checks OK")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    subs = parser.add_subparsers(dest="command", required=True)
    run = subs.add_parser("analyze")
    for key, default in (("meta", DEFAULT_META), ("pcode", DEFAULT_PCODE),
                         ("exe", DEFAULT_EXE), ("stages", DEFAULT_STAGES),
                         ("probe", DEFAULT_PROBE), ("out", "build/menu-path-map")):
        run.add_argument("--" + key, default=default)
    run.add_argument("--facts", help="facts-only TOML output (owned metadata file)")
    run.add_argument("--doc", help="facts-only narrative output (owned document)")
    verify = subs.add_parser("check")
    verify.add_argument("path", nargs="?", default="metadata/boot/menu_path.toml")
    subs.add_parser("selftest")
    args = parser.parse_args(argv)
    try:
        return {"analyze": lambda: analyze(args), "check": lambda: check(args.path),
                "selftest": selftest}[args.command]()
    except (ValueError, OSError, AssertionError) as exc:
        print(f"menu_path: {type(exc).__name__}: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
