# Ghidra headless post-script: export WHOLE-BINARY raw per-function P-code as
# JSON Lines (one function per line) plus a plain-text summary.
#
# Usage (via run_headless.sh):
#   tools/ghidra/run_headless.sh [-k PROJ] <binary> \
#       tools/ghidra/export_pcode_jsonl.py <out.jsonl> [out.summary.txt]
#
# For every non-thunk function this dumps a FLAT op list of raw
# instruction-level P-code (listing.getInstructions(body, true) +
# instr.getPcode()): no SSA, hence no MULTIEQUAL/phi/INDIRECT bookkeeping.
#
# Per-function line schema:
#   name, entry, size, op_count, calls[],
#   ops[]: {pc, next, seq, op, inputs[], out[]}
#   jumptables[]: {pc, targets[], resolved} — one entry per BRANCHIND op;
#       targets are the resolved target VAs Ghidra knows for that indirect
#       branch (jump-table / computed-flow references), possibly empty.
#   calls[]: sorted target VAs of every direct CALL op (raw p-code CALL:
#       input 0 is the target VA — a const-space varnode or a ram-space
#       code address — filtered to loaded memory).
#
# Varnodes are recorded as {space, offset, size}; `space` is one of
# register/unique/const/ram/stack. For register-space varnodes an extra `reg`
# name (e.g. "EAX", "AL", "CF", "ZF") is added via Program.getRegister(vn)
# (resolved on Ghidra 12.1.4; Program.getRegisterManager() does NOT exist
# there). In the const space the offset IS the value.
#
# Instructions whose P-code generation fails are recorded as a single op
# "PCODEFAIL" (lifters must trap on it loudly).
#
# NOTE: contains no copyrighted content — only addresses, names, and facts.

import json
import time

T0 = time.time()

args = getScriptArgs()
out_path = args[0]
summary_path = args[1] if len(args) > 1 else None

prog = currentProgram
fm = prog.getFunctionManager()
listing = prog.getListing()
refmgr = prog.getReferenceManager()
mem = prog.getMemory()
af = prog.getAddressFactory().getDefaultAddressSpace()

FLOAT_OPS = {"INT2FLOAT", "FLOAT2FLOAT", "TRUNC"}


def is_float_op(mnem):
    return mnem.startswith("FLOAT_") or mnem in FLOAT_OPS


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


histogram = {}
total_ops = 0
branchind_total = 0
branchind_resolved = 0
callind_count = 0
call_count = 0
pcodefail_count = 0
n_float_funcs = 0
sizes = []
n_funcs = 0

fh = open(out_path, "w")
try:
    for f in fm.getFunctions(True):
        if f.isThunk():
            continue
        n_funcs += 1
        body = f.getBody()
        entry = f.getEntryPoint().getOffset()
        ops = []
        branchind_pcs = []
        calls = set()
        has_float = False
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
                pcodefail_count += 1
                seq += 1
                continue
            for p in pcode:
                mnem = str(p.getMnemonic())
                if mnem == "BRANCHIND":
                    branchind_pcs.append(seq)
                elif mnem == "CALLIND":
                    callind_count += 1
                elif mnem == "CALL":
                    call_count += 1
                    ins = p.getInput(0)
                    # direct-call target: const space (offset IS the VA) or a
                    # ram-space code address
                    if ins is not None:
                        sp = str(ins.getAddress().getAddressSpace().getName())
                        if sp == "const":
                            tgt = af.getAddress(ins.getOffset())
                        elif sp == "ram":
                            tgt = ins.getAddress()
                        else:
                            tgt = None
                        if tgt is not None and mem.contains(tgt):
                            calls.add(tgt.getOffset())
                if not has_float and is_float_op(mnem):
                    has_float = True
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
        if has_float:
            n_float_funcs += 1
        size = body.getNumAddresses()
        sizes.append((size, entry, str(f.getName()), len(ops)))

        # Resolved indirect-branch targets: Ghidra's jump-table / switch
        # analysis stores one jump reference per target on the BRANCHIND.
        jumptables = []
        for sq in branchind_pcs:
            branchind_total += 1
            ia = af.getAddress(ops[sq]["pc"])
            targets = set()
            try:
                for r in refmgr.getReferencesFrom(ia):
                    if r.getReferenceType().isJump() and \
                            mem.contains(r.getToAddress()):
                        targets.add(r.getToAddress().getOffset())
            except Exception:
                pass
            if targets:
                branchind_resolved += 1
            jumptables.append({
                "pc": ops[sq]["pc"],
                "targets": sorted(targets),
                "resolved": bool(targets),
            })

        fh.write(json.dumps({
            "name": str(f.getName()),
            "entry": entry,
            "size": size,
            "op_count": len(ops),
            "calls": sorted(calls),
            "ops": ops,
            "jumptables": jumptables,
        }) + "\n")
finally:
    fh.close()

top20 = sorted(sizes, key=lambda t: (-t[0], t[1]))[:20]
lines = []
lines.append("binary: %s" % prog.getDomainFile().getName())
lines.append("language_id: %s" % prog.getLanguageID())
lines.append("compiler_spec: %s" % prog.getCompilerSpec().getCompilerSpecID())
lines.append("image_base: 0x%x" % prog.getImageBase().getOffset())
lines.append("functions (non-thunk): %d" % n_funcs)
lines.append("total p-code ops: %d" % total_ops)
lines.append("PCODEFAIL ops: %d" % pcodefail_count)
lines.append("BRANCHIND ops: %d (with resolved targets: %d, without: %d)"
             % (branchind_total, branchind_resolved,
                branchind_total - branchind_resolved))
lines.append("CALLIND ops: %d" % callind_count)
lines.append("direct CALL ops: %d" % call_count)
lines.append("functions with x87 float ops: %d" % n_float_funcs)
lines.append("export wall seconds: %.1f (p-code walk + JSONL write; excludes JVM"
             " startup/import/analysis)" % (time.time() - T0))
lines.append("")
lines.append("opcode histogram (op: count, descending):")
for mnem, cnt in sorted(histogram.items(), key=lambda kv: (-kv[1], kv[0])):
    lines.append("  %-16s %d" % (mnem, cnt))
lines.append("")
lines.append("top-20 largest functions (entry, name, size bytes, ops):")
for size, entry, name, nops in top20:
    lines.append("  0x%08x  %-28s %7d  %6d" % (entry, name, size, nops))

out = "\n".join(lines) + "\n"
if summary_path:
    open(summary_path, "w").write(out)
print(out)
print("d2r-pcode-jsonl: wrote %s (functions=%d ops=%d distinct_ops=%d) [OK]"
      % (out_path, n_funcs, total_ops, len(histogram)))
