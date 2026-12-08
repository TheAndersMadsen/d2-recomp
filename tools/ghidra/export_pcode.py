# Ghidra headless post-script: export raw per-function P-code as JSON.
#
# Usage (via the PyGhidra headless CLI, mirroring run_headless.sh):
#   $VENV/bin/pyghidra --project-path <proj> --project-name d2r <binary> \
#       tools/ghidra/export_pcode.py <out.json> [entry_filter ...]
#   $VENV/bin/pyghidra --project-path <proj> --project-name d2r <binary> \
#       tools/ghidra/export_pcode.py --census <out.json>
#
# Census mode (first arg --census) exports NO P-code: per-function facts
# only (entry/size/instruction count, call flow facts, a conservative
# float-instruction hint, the cheap leaf rule) so a filtered corpus can be
# selected over a large binary without ever dumping all of its P-code.
#
# Classic GhidraScript API (currentProgram / getScriptArgs), PyGhidra runner.
# For every non-thunk function this dumps a FLAT op list of raw
# instruction-level P-code (listing.getInstructions(body, true) +
# instr.getPcode()): no SSA, hence no MULTIEQUAL/phi/INDIRECT bookkeeping.
#
# Varnodes are recorded as {space, offset, size}; `space` is one of
# register/unique/const/ram/stack. For register-space varnodes an extra `reg`
# name (e.g. "EAX", "AL", "CF") is added when Ghidra can resolve it. In the
# const space the offset IS the value.
#
# Instructions whose P-code generation fails are recorded as a single op
# "PCODEFAIL" (lifters must trap on it loudly).
#
# Per function this also emits `jumptables`: one record per BRANCHIND op,
# {pc, targets[], resolved} — the resolved target VAs Ghidra's jump-table /
# switch analysis knows for that indirect branch (one jump reference per
# target is stored on the BRANCHIND instruction), so a filtered export can
# verify switch dispatchers (same schema as export_pcode_jsonl.py).
#
# NOTE: contains no copyrighted content — only addresses, names, and facts.

import json

args = getScriptArgs()
census_mode = bool(args) and args[0] == "--census"
if census_mode:
    args = args[1:]
out_path = args[0] if args else "pcode.json"
filters = set()
for a in args[1:]:
    filters.add(int(a, 0))

prog = currentProgram
fm = prog.getFunctionManager()
listing = prog.getListing()
refmgr = prog.getReferenceManager()
mem = prog.getMemory()
af = prog.getAddressFactory().getDefaultAddressSpace()


def vmap(vn):
    if vn is None:
        return None
    addr = vn.getAddress()
    d = {
        "space": str(addr.getAddressSpace().getName()),
        "offset": addr.getOffset(),
        "size": vn.getSize(),
    }
    if d["space"] == "register":
        reg = prog.getRegister(vn)
        if reg is not None:
            d["reg"] = str(reg.getName())
    return d


if census_mode:
    # Per-function FACTS only: a cheap flow-type scan (no p-code
    # generation) + a conservative mnemonic float hint (x87 F* mnemonics,
    # SSE SS/SD/PS/PD suffixes). `leaf` here is the cheap census rule
    # (no call flow, no out-of-body or unresolved indirect jump); the
    # authoritative p-code leaf rule is index.py's, applied after prepare.
    functions = []
    thunks = 0
    for f in fm.getFunctions(True):
        body = f.getBody()
        insns = 0
        calls = 0
        callind = False
        out_jump = False
        comp_jump = False
        float_insn = 0
        for instr in listing.getInstructions(body, True):
            insns += 1
            ft = instr.getFlowType()
            if ft.isCall():
                if ft.isComputed():
                    callind = True          # CALLIND: indirect call site
                else:
                    calls += 1
            elif ft.isJump():
                tgts = list(instr.getFlows())
                if ft.isComputed():
                    # indirect jump (BRANCHIND): Ghidra resolving the
                    # jump table (flow targets on the instruction)
                    # yields `resolved` jumptable records; an
                    # UNRESOLVED one gets targets=[] resolved=false.
                    # BRANCHIND_CLOSURE (2026-10-10): an unresolved
                    # marker is NOT unliftable — runtime d2r_dispatch
                    # resolves dynamic targets identically on both
                    # sides (vtable/IAT tail-jumps verify pass x2);
                    # always probe before naming a body a gap.
                    if tgts:
                        out_jump = out_jump or any(
                            not body.contains(t) for t in tgts)
                    else:
                        comp_jump = True
                else:
                    out_jump = out_jump or any(
                        not body.contains(t) for t in tgts)
            mnem = instr.getMnemonicString()
            if mnem[:1] == "F" and len(mnem) > 1 and mnem[1].isupper():
                float_insn += 1             # x87 FADD/FLD/FSTP/...
            elif len(mnem) > 2 and mnem[-2:] in ("SS", "SD", "PS", "PD") \
                    and mnem[:-2].isalpha():
                float_insn += 1             # SSE scalar/packed float
        if f.isThunk():
            thunks += 1
        functions.append({
            "name": str(f.getName()),
            "entry": f.getEntryPoint().getOffset(),
            "size": body.getNumAddresses(),
            "insns": insns,
            "thunk": bool(f.isThunk()),
            "calls": calls,
            "callind": callind,
            "computed_jump": comp_jump,
            "out_jump": out_jump,
            "float_insn": float_insn,
            "leaf": not (calls or callind or out_jump or comp_jump),
        })

    doc = {
        "binary": prog.getDomainFile().getName(),
        "image_base": prog.getImageBase().getOffset(),
        "function_count": len(functions),
        "thunk_count": thunks,
        "functions": functions,
    }
    fh = open(out_path, "w")
    try:
        json.dump(doc, fh)
    finally:
        fh.close()
    leaves = sum(1 for x in functions if x["leaf"] and not x["thunk"])
    print("d2r-pcode-export: census %s (functions=%d thunks=%d "
          "non-thunk-leaves=%d)" % (out_path, len(functions), thunks, leaves))
else:
    functions = []
    histogram = {}
    total_ops = 0

    for f in fm.getFunctions(True):
        if f.isThunk():
            continue
        entry = f.getEntryPoint().getOffset()
        if filters and entry not in filters:
            continue
        body = f.getBody()
        ops = []
        branchind_pcs = []
        seq = 0
        for instr in listing.getInstructions(body, True):
            pc = instr.getAddress().getOffset()
            nxt = pc + instr.getLength()
            try:
                pcode = instr.getPcode()
                if pcode is None:
                    raise Exception("no p-code")
            except Exception:
                ops.append({"pc": pc, "next": nxt, "seq": seq,
                            "op": "PCODEFAIL", "inputs": [], "out": []})
                histogram["PCODEFAIL"] = histogram.get("PCODEFAIL", 0) + 1
                seq += 1
                continue
            for p in pcode:
                mnem = str(p.getMnemonic())
                if mnem == "BRANCHIND":
                    branchind_pcs.append(seq)
                ops.append({
                    "pc": pc,
                    "next": nxt,
                    "seq": seq,
                    "op": mnem,
                    "inputs": [vmap(p.getInput(i)) for i in range(p.getNumInputs())],
                    "out": [vmap(p.getOutput())] if p.getOutput() is not None else [],
                })
                histogram[mnem] = histogram.get(mnem, 0) + 1
                seq += 1
        total_ops += len(ops)
        # resolved indirect-branch targets: Ghidra's jump-table / switch
        # analysis stores one jump reference per target on the BRANCHIND
        # instruction (empty targets = unresolved).
        jumptables = []
        for sq in branchind_pcs:
            ia = af.getAddress(ops[sq]["pc"])
            targets = set()
            try:
                for r in refmgr.getReferencesFrom(ia):
                    if r.getReferenceType().isJump() and \
                            mem.contains(r.getToAddress()):
                        targets.add(r.getToAddress().getOffset())
            except Exception:
                pass
            jumptables.append({
                "pc": ops[sq]["pc"],
                "targets": sorted(targets),
                "resolved": bool(targets),
            })
        functions.append({
            "name": str(f.getName()),
            "entry": entry,
            "size": body.getNumAddresses(),
            "op_count": len(ops),
            "ops": ops,
            "jumptables": jumptables,
        })

    doc = {
        "binary": prog.getDomainFile().getName(),
        "language_id": str(prog.getLanguageID()),
        "compiler_spec": str(prog.getCompilerSpec().getCompilerSpecID()),
        "image_base": prog.getImageBase().getOffset(),
        "function_count": len(functions),
        "op_count": total_ops,
        "opcode_histogram": histogram,
        "functions": functions,
    }

    fh = open(out_path, "w")
    try:
        json.dump(doc, fh)          # compact: raw p-code dumps get large
    finally:
        fh.close()
    resolved = sum(1 for f in functions for t in f["jumptables"] if t["resolved"])
    print("d2r-pcode-export: wrote %s (functions=%d ops=%d distinct_ops=%d "
          "branchind=%d resolved=%d)"
          % (out_path, len(functions), total_ops, len(histogram),
             sum(len(f["jumptables"]) for f in functions), resolved))
