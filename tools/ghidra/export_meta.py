# Ghidra headless post-script: export d2-recomp module metadata as JSON.
#
# Usage (via run_headless.sh):
#   tools/ghidra/run_headless.sh [-k PROJ] <binary> <out.json>
# or directly:
#   pyghidra --project-path P --project-name N --verbose <binary> \
#       tools/ghidra/export_meta.py <out.json>
#
# Works under Jython and PyGhidra script runners; uses only the classic
# GhidraScript API. Emits: image info, memory blocks, exported entry points,
# external imports with their IAT slot VAs, every recovered function
# (entry/size/calling convention), and capped defined-string harvest.
#
# NOTE: contains no copyrighted content — only addresses, names, and facts.

import json

STRINGS_CAP = 250000

args = getScriptArgs()
out_path = args[0] if args else "module_meta.json"

prog = currentProgram
fm = prog.getFunctionManager()
base = prog.getImageBase().getOffset()

sections = []
for blk in prog.getMemory().getBlocks():
    sections.append({
        "name": blk.getName(),
        "start": blk.getStart().getOffset(),
        "end": blk.getEnd().getOffset(),
        "initialized": blk.isInitialized(),
        "execute": blk.isExecute(),
        "write": blk.isWrite(),
    })

exports = []
for sym in prog.getSymbolTable().getAllSymbols(True):
    if sym.isExternalEntryPoint():
        exports.append({
            "name": sym.getName(),
            "address": sym.getAddress().getOffset(),
        })

imports = []
extmgr = prog.getExternalManager()
refmgr = prog.getReferenceManager()
for lib in extmgr.getExternalLibraryNames():
    for loc in extmgr.getExternalLocations(lib):
        try:
            addr = loc.getExternalSpaceAddress().getOffset()
        except Exception:
            addr = None
        entry = {"library": lib, "name": loc.getLabel(), "address": addr, "iat": None}
        if addr is not None:
            # The IAT slot is the in-binary address holding an EXTERNAL-space
            # reference (the qword in .idata that call thunks jump through).
            try:
                for ref in refmgr.getReferencesTo(
                        loc.getExternalSpaceAddress()):
                    if ref.getFromAddress().isMemoryAddress():
                        entry["iat"] = ref.getFromAddress().getOffset()
                        break
            except Exception:
                pass
        imports.append(entry)

functions = []
for f in fm.getFunctions(True):
    try:
        size = f.getBody().getNumAddresses()
    except Exception:
        size = 0
    functions.append({
        "name": f.getName(),
        "entry": f.getEntryPoint().getOffset(),
        "size": size,
        "calling_convention": str(f.getCallingConventionName()),
        "parameter_count": f.getParameterCount(),
        "is_thunk": f.isThunk(),
    })

strings = []
strings_capped = False
try:
    for d in prog.getListing().getDefinedData(True):
        name = d.getDataType().getName().lower()
        if "char" in name or "unicode" in name or "string" in name:
            try:
                val = d.getValue()
            except Exception:
                continue
            s = str(val)
            if len(s) >= 4:
                strings.append({"address": d.getAddress().getOffset(), "value": s})
        if len(strings) >= STRINGS_CAP:
            strings_capped = True
            break
except Exception as e:
    print("d2r-export: string harvest stopped: %s" % e)

doc = {
    "binary": prog.getDomainFile().getName(),
    "language_id": str(prog.getLanguageID()),
    "compiler_spec": str(prog.getCompilerSpec().getCompilerSpecID()),
    "image_base": base,
    "function_count": len(functions),
    "sections": sections,
    "exports": exports,
    "imports": imports,
    "functions": functions,
    "strings": strings,
    "strings_capped": strings_capped,
}

fh = open(out_path, "w")
try:
    json.dump(doc, fh, indent=1)
finally:
    fh.close()
print("d2r-export: wrote %s (functions=%d exports=%d imports=%d strings=%d capped=%s)"
      % (out_path, len(functions), len(exports), len(imports), len(strings), strings_capped))
