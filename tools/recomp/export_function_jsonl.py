#!/usr/bin/env python3
"""export_function_jsonl.py — per-function JSONL extractor for whole-document
Ghidra P-code exports.

Wave 44 bench #54 (glm2-ghidra-function-jsonl): renders the "manual grep
dance" (grep -a '"entry": N' | post-process, per render-lane-compare and
render-string-oracle PROPOSALS 1) obsolete. Given a whole-document export of
the shape tools/ghidra/export_pcode.py (JSON) / export_pcode_jsonl.py (JSONL)
produce — the shape every difftest lane freezes under build/glm2-*/ — plus a
function name or address, emit JSONL with that function's body and its callees:

  line 1  {"kind": "export_function_jsonl", ...}   run header (roots, depth)
  then   {"kind": "function", ...}                 body summary + xrefs
  then   {"kind": "insn", ...}                     one line per instruction

Selection: --function accepts a Ghidra name (FUN_00502320), an address
(0x502320, bare hex 502320, or decimal), repeatable. --depth controls callee
bodies: 0 = root only, 1 = direct callees (default), -1 = in-export closure.
Callees without a body in the export (thunks/imports) appear in xrefs only.

The "instructions" are the export's raw instruction-level P-code grouped by
pc (each pc = one machine instruction; its ops are the p-code ops Ghidra
lifted from it, mnemonic + varnode operands). Zero-semantics instructions
(x86 NOP) lift to NO ops; the function record reports them as
"zero_op_gaps" (census "insns" = insn_count + instructions inside gaps).

With --module PATH (the analyzed PE, MZ) or a flat blob + --module-base, each
insn line also carries "bytes": the raw instruction bytes, hex (null when
unreadable). stdlib-only; deterministic output (sorted keys, stable order,
no timestamps) — same input + args => byte-identical output.

Usage:
  python3 tools/recomp/export_function_jsonl.py \
      --input build/glm2-d2win-difftest/d2u1_pcode.json \
      --function FUN_6f901230 --out /tmp/fn.jsonl
  python3 tools/recomp/export_function_jsonl.py \
      --input build/glm2-d2cmp-difftest/d2cmp/d2cmp_pcode.jsonl \
      --function 0x6fe11660 --depth -1 \
      --module build/glm2-d2cmp-difftest/sandbox/D2CMP.dll --out -

NOTE: contains no copyrighted content — only addresses, names, facts and
user-supplied module bytes routed to build/ outputs.
"""

import argparse
import json
import os
import struct
import sys

TOOL = "export_function_jsonl"
VERSION = 1


class InputError(Exception):
    """Bad input (unreadable export, unknown function, bad module)."""


# ---------------------------------------------------------------- export I/O


class ExportReader:
    """Streams function records from a whole-document P-code export.

    Two shapes (auto-detected):
      json  — one JSON object {"binary":..., "functions":[...]} (compact or
              pretty), as tools/ghidra/export_pcode.py writes;
      jsonl — one function object per line, as tools/ghidra/
              export_pcode_jsonl.py writes (streamed; huge files stay cheap).
    """

    def __init__(self, path):
        self.path = path
        self.shape = None
        self.binary = None
        self.image_base = None
        self._doc = None
        self._sniff()

    def _sniff(self):
        try:
            with open(self.path, "r", encoding="utf-8", errors="replace") as fh:
                first = fh.readline()
        except OSError as exc:
            raise InputError("cannot read %s: %s" % (self.path, exc))
        try:
            obj = json.loads(first)
        except ValueError:
            obj = None
        if isinstance(obj, dict) and "functions" in obj:
            self.shape = "json"          # compact whole document, one line
            self._doc = obj
        elif isinstance(obj, dict) and "ops" in obj:
            self.shape = "jsonl"
        else:
            try:
                with open(self.path, "r", encoding="utf-8",
                          errors="replace") as fh:
                    doc = json.load(fh)
            except (OSError, ValueError) as exc:
                raise InputError("not a P-code export (%s): %s"
                                 % (self.path, exc))
            if isinstance(doc, dict) and "functions" in doc:
                self.shape = "json"      # pretty-printed whole document
                self._doc = doc
            else:
                raise InputError("unrecognized export shape: %s" % self.path)
        if self.shape == "json":
            self.binary = self._doc.get("binary")
            self.image_base = self._doc.get("image_base")

    def iter_functions(self):
        """Yield function records; safe to call repeatedly (JSONL re-streams,
        whole documents re-iterate the in-memory list)."""
        if self.shape == "json":
            for rec in self._doc.get("functions", ()):
                yield rec
            return
        with open(self.path, "r", encoding="utf-8", errors="replace") as fh:
            for line in fh:
                line = line.strip()
                if line:
                    yield json.loads(line)


def require_body(rec):
    """Validate a function record has a P-code body; reject census exports."""
    if not isinstance(rec, dict) or not isinstance(rec.get("entry"), int):
        raise InputError("malformed function record (no int entry)")
    if not isinstance(rec.get("ops"), list):
        raise InputError("function %s: export has no P-code bodies — this is "
                         "a census export, re-export with "
                         "tools/ghidra/export_pcode.py (no --census)"
                         % rec.get("name"))
    return rec


# ------------------------------------------------------------- call graph


def call_sites(rec):
    """{target_va: [call-site pcs]} for one function's direct CALL ops.

    Mirrors tools/ghidra/export_pcode_jsonl.py: a direct call's target is
    input 0 of the raw CALL op — const space (offset IS the VA) or ram space
    (a code address). CALLIND has no static target and is ignored.
    """
    out = {}
    for op in rec.get("ops", ()):
        if op.get("op") != "CALL":
            continue
        ins = op.get("inputs") or []
        if not ins:
            continue
        i0 = ins[0]
        if i0.get("space") in ("const", "ram") \
                and isinstance(i0.get("offset"), int):
            out.setdefault(i0["offset"], []).append(op.get("pc"))
    return {t: sorted(pcs) for t, pcs in out.items()}


def index_export(reader):
    """Pass 1: {entry: name}, {entry: {target: [pcs]}} for every function."""
    names = {}
    graph = {}
    for rec in reader.iter_functions():
        require_body(rec)
        entry = rec["entry"]
        if entry in names:
            raise InputError("duplicate function entry 0x%x in %s"
                             % (entry, reader.path))
        names[entry] = rec.get("name")
        graph[entry] = call_sites(rec)
    return names, graph


# --------------------------------------------------------------- selection


def parse_function_ref(text):
    """--function value -> ("name", str) | ("addr", int)."""
    t = text.strip()
    if not t:
        raise InputError("empty --function value")
    if t.lower().startswith("fun_"):
        return ("name", t)
    try:
        return ("addr", int(t, 0))       # 0x... hex or decimal
    except ValueError:
        pass
    try:
        return ("addr", int(t, 16))      # bare hex like 502320
    except ValueError:
        return ("name", t)


def resolve_roots(refs, names):
    """Resolve --function refs to root entries; friendly errors on misses."""
    by_name = {}
    for entry, name in names.items():
        by_name.setdefault(name, set()).add(entry)

    roots = set()
    for text in refs:
        kind, val = parse_function_ref(text)
        if kind == "addr":
            if val in names:
                roots.add(val)
                continue
            near = sorted(names, key=lambda e: (abs(e - val), e))[:5]
            hint = ", ".join("0x%x (%s)" % (e, names[e]) for e in near)
            raise InputError("no function with entry 0x%x in the export; "
                             "nearest entries: %s" % (val, hint or "none"))
        hits = by_name.get(val)
        if not hits:
            ci = {}
            for name, es in by_name.items():
                if isinstance(name, str) and name.lower() == val.lower():
                    ci.update(es)
            hits = ci
        if not hits:
            subs = sorted(e for e, n in names.items()
                          if isinstance(n, str) and val.lower() in n.lower())
            hint = ", ".join(names[e] for e in subs[:5])
            raise InputError("no function named %r in the export%s"
                             % (val, "; similar: %s" % hint if hint else ""))
        if len(hits) > 1:
            lst = ", ".join("0x%x" % e for e in sorted(hits))
            raise InputError("name %r matches %d functions: %s"
                             % (val, len(hits), lst))
        roots.add(next(iter(hits)))
    return roots


def select_closure(roots, graph, names, depth):
    """Roots plus up to `depth` callee hops that have bodies in the export
    (depth < 0: full in-export closure). Returns the selected entry set."""
    selected = set(roots)
    frontier = set(roots)
    while frontier and depth != 0:
        if depth > 0:
            depth -= 1
        nxt = set()
        for entry in frontier:
            for target in graph.get(entry, ()):
                if target in names and target not in selected:
                    nxt.add(target)
        selected |= nxt
        frontier = nxt
    return selected


# --------------------------------------------------------------- instructions


def assemble_insns(rec):
    """Group raw P-code ops into pc-keyed instruction records.

    Every machine instruction appears in the export as one or more p-code
    ops sharing its pc; `next - pc` is the instruction length. Ops within an
    instruction are ordered by their export `seq`. Zero-semantics
    instructions (x86 NOP) produce no ops at all — see zero_op_gaps().
    """
    by_pc = {}
    for op in rec["ops"]:
        by_pc.setdefault(op["pc"], []).append(op)
    insns = []
    for pc in sorted(by_pc):
        group = sorted(by_pc[pc], key=lambda o: o.get("seq", 0))
        nxt = max(o.get("next", pc) for o in group)
        insns.append({"pc": pc, "next": nxt, "len": nxt - pc, "ops": group})
    return insns


def zero_op_gaps(entry, size, insns):
    """Body byte ranges no p-code-backed instruction covers (start, end, len).

    Census mode counts these as instructions (x86 NOP lifts to zero ops), so
    census "insns" == insn_count + instructions packed in the gaps.
    """
    gaps = []
    covered = entry
    for ins in insns:
        if ins["pc"] > covered:
            gaps.append({"start": covered, "end": ins["pc"],
                         "len": ins["pc"] - covered})
        covered = max(covered, ins["next"])
    end = entry + size
    if covered < end:
        gaps.append({"start": covered, "end": end, "len": end - covered})
    return gaps


# ------------------------------------------------------------- module bytes


class ModuleMap:
    """Raw byte lookup for instruction bytes: a PE32 module (MZ) or a flat
    blob mapped at --module-base."""

    def __init__(self, path, flat_base=None):
        try:
            with open(path, "rb") as fh:
                self.data = fh.read()
        except OSError as exc:
            raise InputError("cannot read module %s: %s" % (path, exc))
        self.segs = []                    # (va_start, vsize, rawsize, raw_ptr)
        if self.data[:2] == b"MZ":
            self.base = self._parse_pe()
        else:
            if flat_base is None:
                raise InputError("module %s is not a PE (no MZ); "
                                 "--module-base is required" % path)
            self.base = flat_base
            self.segs.append((flat_base, len(self.data), len(self.data), 0))

    def _parse_pe(self):
        d = self.data
        try:
            pe = struct.unpack_from("<I", d, 0x3C)[0]
            if d[pe:pe + 4] != b"PE\0\0":
                raise InputError("module has MZ but no PE signature")
            nsec = struct.unpack_from("<H", d, pe + 6)[0]
            optsz = struct.unpack_from("<H", d, pe + 20)[0]
            magic = struct.unpack_from("<H", d, pe + 24)[0]
            if magic != 0x10B:
                raise InputError("only PE32 (0x10b) modules supported")
            image_base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
            off = pe + 24 + optsz
            for _ in range(nsec):
                vsz, va, rsz, ra = struct.unpack_from("<IIII", d, off + 8)
                if rsz:
                    self.segs.append((image_base + va, vsz or rsz, rsz, ra))
                off += 40
        except struct.error as exc:
            raise InputError("malformed PE module: %s" % exc)
        return image_base

    def read(self, va, n):
        for start, vsize, rawsize, ra in self.segs:
            if start <= va < start + vsize:
                off = va - start
                if off + n <= rawsize:
                    return self.data[ra + off:ra + off + n]
                return None                 # tail into virtual padding
        return None


# -------------------------------------------------------------------- main


def emit_line(fh, obj):
    fh.write(json.dumps(obj, sort_keys=True, separators=(",", ":")) + "\n")


def run(argv=None):
    parser = argparse.ArgumentParser(
        prog=TOOL,
        description="Extract per-function JSONL (body + callee bodies + "
                    "xrefs) from a whole-document Ghidra P-code export.")
    parser.add_argument("--input", required=True,
                        help="whole-document export (.json) or JSONL "
                             "(.jsonl) from tools/ghidra/export_pcode*.py")
    parser.add_argument("--function", action="append", required=True,
                        metavar="NAME|ADDR",
                        help="function name (FUN_...) or address "
                             "(0x.., bare hex, decimal); repeatable")
    parser.add_argument("--out", required=True,
                        help="output JSONL path, or '-' for stdout")
    parser.add_argument("--depth", type=int, default=1, metavar="N",
                        help="callee body hops: 0 none, 1 direct (default), "
                             "-1 whole in-export call closure")
    parser.add_argument("--module", metavar="PATH",
                        help="analyzed PE module (or flat blob) to attach "
                             "raw instruction bytes per insn")
    parser.add_argument("--module-base", type=lambda s: int(s, 0),
                        metavar="ADDR",
                        help="base address when --module is a flat blob")
    args = parser.parse_args(argv)

    reader = ExportReader(args.input)
    names, graph = index_export(reader)
    roots = resolve_roots(args.function, names)
    selected = select_closure(roots, graph, names, args.depth)

    records = {}
    for rec in reader.iter_functions():         # pass 2: bodies of interest
        if rec["entry"] in selected:
            records[rec["entry"]] = rec

    callers = {}                                # target -> {caller: [sites]}
    for entry, sites in graph.items():
        for target, pcs in sites.items():
            if target in selected:
                callers.setdefault(target, {})[entry] = pcs

    module = None
    if args.module:
        module = ModuleMap(args.module, args.module_base)
        if reader.image_base is not None \
                and module.data[:2] == b"MZ" \
                and module.base != reader.image_base:
            print("%s: warning: module base 0x%x != export image_base 0x%x"
                  % (TOOL, module.base, reader.image_base), file=sys.stderr)

    totals = {"insn": 0, "op": 0}
    lines = [{
        "kind": TOOL,
        "v": VERSION,
        "input": os.path.basename(args.input),
        "binary": reader.binary,
        "image_base": reader.image_base,
        "depth": args.depth,
        "module": os.path.basename(args.module) if args.module else None,
        "module_base": module.base if module else None,
        "roots": sorted(roots),
        "functions": sorted(selected),
        "function_count": len(selected),
        "insn_count": 0,
        "op_count": 0,
    }]

    for entry in sorted(selected):
        rec = records[entry]
        size = rec.get("size", 0)
        insns = assemble_insns(rec)
        totals["insn"] += len(insns)
        totals["op"] += len(rec["ops"])
        sites = callers.get(entry, {})
        lines.append({
            "kind": "function",
            "root": entry in roots,
            "name": rec.get("name"),
            "entry": entry,
            "end": entry + size,
            "size": size,
            "op_count": len(rec["ops"]),
            "insn_count": len(insns),
            "zero_op_gaps": zero_op_gaps(entry, size, insns),
            "callees": [{"target": t,
                         "name": names.get(t),
                         "in_export": t in names}
                        for t in sorted(graph.get(entry, ()))],
            "callers": [{"caller": c,
                         "name": names.get(c),
                         "sites": sites[c]}
                        for c in sorted(sites)],
            "jumptables": sorted(rec.get("jumptables", ()),
                                 key=lambda j: j.get("pc", 0)),
        })
        for ins in insns:
            line = {"kind": "insn",
                    "fn": entry,
                    "pc": ins["pc"],
                    "next": ins["next"],
                    "len": ins["len"],
                    "ops": ins["ops"]}
            if module is not None:
                raw = module.read(ins["pc"], ins["len"])
                line["bytes"] = raw.hex() if raw is not None else None
            lines.append(line)

    lines[0]["insn_count"] = totals["insn"]
    lines[0]["op_count"] = totals["op"]

    if args.out == "-":
        for obj in lines:
            emit_line(sys.stdout, obj)
    else:
        out_dir = os.path.dirname(os.path.abspath(args.out))
        if out_dir and not os.path.isdir(out_dir):
            os.makedirs(out_dir, exist_ok=True)
        with open(args.out, "w", encoding="utf-8", newline="\n") as fh:
            for obj in lines:
                emit_line(fh, obj)
    return 0


def main(argv=None):
    try:
        return run(argv)
    except InputError as exc:
        print("%s: error: %s" % (TOOL, exc), file=sys.stderr)
        return 2
    except BrokenPipeError:
        # consumer closed the pipe (e.g. `| head`): silence the traceback
        devnull = os.open(os.devnull, os.O_WRONLY)
        os.dup2(devnull, sys.stdout.fileno())
        return 0


if __name__ == "__main__":
    sys.exit(main())
