"""Ghidra/PyGhidra post-script: seed candidate entries, analyze, export.

Usage via run_headless.sh:
    seed_functions.py SEEDS META JSONL SUMMARY [tools/ghidra]

SEEDS is a JSON object mapping hex VAs to lists of hex evidence-slot VAs
(boot_trace.py codeptrs), or a JSON list of integer/hex VAs. Addresses are
candidates, not proof of function boundaries. Inputs and generated outputs
must resolve beneath this checkout's ignored build/ or priv/ directories.
Use fresh output paths; publish a validated generation separately.
"""

import json
import os
from pathlib import Path
import re
import tempfile


def address(value):
    if isinstance(value, bool):
        raise ValueError("boolean is not a seed address")
    if isinstance(value, int):
        va = value
    elif isinstance(value, str) and re.fullmatch(r"0[xX][0-9a-fA-F]+", value):
        va = int(value, 16)
    else:
        raise ValueError("seed/evidence addresses must be integers or 0x hex strings")
    if not 0 <= va < (1 << 64):
        raise ValueError("seed/evidence address is outside unsigned 64-bit range")
    return va


def seed_addresses(doc):
    if isinstance(doc, dict):
        for key, evidence in doc.items():
            if not isinstance(key, str):
                raise ValueError("seed map keys must be 0x hex strings")
            address(key)
            if not isinstance(evidence, list):
                raise ValueError("seed map values must be evidence-slot lists")
            for slot in evidence:
                address(slot)
        values = doc.keys()
    elif isinstance(doc, list):
        values = doc
    else:
        raise ValueError("seeds must be an address list or an evidence-slot map")
    return sorted({address(value) for value in values})


def private_path(value, root):
    root = Path(root).resolve()
    path = Path(value).resolve()
    if not any(path.is_relative_to(root / name) for name in ("build", "priv")):
        raise ValueError("seed source and outputs must resolve under build/ or priv/: %s" % value)
    return path


def inputs(args, root):
    if len(args) not in (4, 5):
        raise ValueError("usage: seed_functions.py SEEDS META JSONL SUMMARY [tools/ghidra]")
    tooldir = Path(root).resolve() / "tools" / "ghidra"
    if len(args) == 5 and Path(args[4]).resolve() != tooldir:
        raise ValueError("export scripts must come from this checkout's tools/ghidra")
    source, meta, jsonl, summary = [private_path(value, root) for value in args[:4]]
    failed = private_path(meta.parent / "seed_failed.json", root)
    paths = [source, meta, jsonl, summary, failed]
    if len(set(paths)) != len(paths):
        raise ValueError("source and all output paths (including seed_failed.json) must differ")
    if not source.is_file():
        raise ValueError("seed source must be an existing file")
    for path in paths[1:]:
        if path.exists() or path.is_symlink():
            raise ValueError("use fresh output paths; refusing to overwrite %s" % path)
    for script in ("export_meta.py", "export_pcode_jsonl.py"):
        if not (tooldir / script).is_file():
            raise ValueError("missing tracked exporter: %s" % script)
    with source.open() as fh:
        candidates = seed_addresses(json.load(fh))
    return candidates, [meta, jsonl, summary, failed], tooldir


def validate_candidates(prog, candidates):
    af = prog.getAddressFactory().getDefaultAddressSpace()
    for va in candidates:
        try:
            block = prog.getMemory().getBlock(af.getAddress(va))
        except Exception as exc:
            raise ValueError("seed is outside the program address space: %s" % hex(va)) from exc
        if block is None or not block.isExecute():
            raise ValueError("seed is outside executable memory: %s" % hex(va))


def seed_program(prog, monitor, missing, DisassembleCommand, CreateFunctionCmd):
    # Keep the generated boot_trace.py seedscript's recovery algorithm.
    af = prog.getAddressFactory().getDefaultAddressSpace()
    fm = prog.getFunctionManager()
    listing = prog.getListing()
    made = 0
    failed = []
    for va in missing:
        a = af.getAddress(va)
        if fm.getFunctionAt(a) is not None:
            continue
        if listing.getInstructionAt(a) is None:
            DisassembleCommand(a, None, True).applyTo(prog, monitor)
        if CreateFunctionCmd(a).applyTo(prog, monitor):
            made += 1
        else:
            failed.append(va)
    print("d2r-seed: created %d functions, %d failed of %d candidates" %
          (made, len(failed), len(missing)))
    return failed


def run_export(script, sargs, prog, task_monitor):
    g = dict(globals())
    g["getScriptArgs"] = lambda: [str(arg) for arg in sargs]
    g["currentProgram"] = prog  # PyGhidra injects these outside globals().
    g["monitor"] = task_monitor
    g["__file__"] = str(script)
    exec(compile(script.read_text(), str(script), "exec"), g)


def export_generation(outputs, tooldir, prog, task_monitor, failed):
    # Exporters write directly, so give each a private temporary file. Link
    # complete files into fresh destinations only after both exports succeed.
    # Each temporary file shares its destination's filesystem. os.link also
    # refuses to overwrite an output created by another process meanwhile.
    staged = []
    try:
        for destination in outputs:
            destination.parent.mkdir(parents=True, exist_ok=True)
            fd, name = tempfile.mkstemp(prefix=".seed-", dir=destination.parent)
            os.close(fd)
            staged.append(Path(name))
        run_export(tooldir / "export_meta.py", [staged[0]], prog, task_monitor)
        run_export(tooldir / "export_pcode_jsonl.py", staged[1:3], prog, task_monitor)
        staged[3].write_text(json.dumps([hex(va) for va in failed]) + "\n")
        for path in staged:
            if not path.stat().st_size:
                raise ValueError("exporter did not produce a nonempty output")
            with path.open("rb") as fh:
                os.fsync(fh.fileno())
        for path, destination in zip(staged, outputs):
            os.link(path, destination)
    finally:
        for path in staged:
            path.unlink()


def main(args, prog, task_monitor, analyze):
    root = Path(__file__).resolve().parents[2]
    candidates, outputs, tooldir = inputs(list(args), root)
    validate_candidates(prog, candidates)
    from ghidra.app.cmd.disassemble import DisassembleCommand
    from ghidra.app.cmd.function import CreateFunctionCmd

    failed = seed_program(prog, task_monitor, candidates, DisassembleCommand, CreateFunctionCmd)
    analyze(prog)
    print("d2r-seed: analyzeChanges done; functions now %d" % prog.getFunctionManager().getFunctionCount())
    export_generation(outputs, tooldir, prog, task_monitor, failed)
    print("d2r-seed: [OK] meta=%s pcode=%s summary=%s failed=%s" % tuple(outputs))


if __name__ == "__main__":
    main(getScriptArgs(), currentProgram, monitor, analyzeChanges)
