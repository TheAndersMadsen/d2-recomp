#!/usr/bin/env python3
"""boot_trace.py — static boot-path analysis over the Ghidra P-code export.

Condenses the (huge) whole-binary P-code JSONL into a small per-function
index (direct calls, IAT imports touched, function-pointer constants, string
references, and a classified CALLIND census), then answers reachability
questions against it. Feeds docs/reversing/BOOT.md and metadata/boot/.

Subcommands:
    index  <meta.json> <pcode.jsonl> [--exe Game.exe] [-o build/boot/index.json]
    reach  <index.json> --from VA [--stop VA,..] [--fnrefs] [--depth N]
           [--imports] [--tree]
    callind <index.json> --from VA [--stop VA,..] [--fnrefs]
    imports <index.json> --from VA [--stop VA,..] [--fnrefs]
    func   <index.json> VA            (one function's record, readable)
    table  <index.json> <Game.exe> VA N   (dump N dword slots of a pointer
           table: static-initializer arrays, video/sound driver vtables)
    codeptrs <meta.json> <Game.exe> [-o build/boot/missing_functions.json]
           (relocated dwords in data sections that point into .text but are
           not function entries: Ghidra-missed functions to seed)
    seedscript [-o build/boot/seed_and_export.py]   (write the Ghidra
           post-script that creates those functions and re-exports)
    check  <index.json> <boot_path.toml>   (every stage VA is a function,
           every listed import is really reached from its stage, nothing
           reached is unlisted)
    slice  <index.json> <boot_path.toml> [--imports-out F] [--callind]
           [--pcode build/boot/seeded_pcode.jsonl]
           (union reach of all stages: per-stage first-seen imports,
           required imports, indirect-call census)

All VAs are printed as 0x%08x. Stdlib only. Generated indices and analysis
dumps belong under ignored build/ or priv/ (docs/FLEET.md rule 3).
The required-imports facts may be checked into metadata/boot/.
"""
from __future__ import annotations

import argparse
import json
import sys
import tomllib
from collections import deque
from pathlib import Path

DEFAULT_INDEX = Path("build/boot/index.json")
sys.path.insert(0, str(Path(__file__).resolve().parent))


# ---------------------------------------------------------------- indexing --

def _key(vn):
    return (vn["space"], vn["offset"], vn["size"])


def _classify_target(vn, d, iat):
    """Describe a CALLIND target varnode `vn` whose def-op (at the point of
    use) is `d`. Every op carries `_d`: the def-ops of its inputs captured
    when it was visited, so reused unique temporaries resolve correctly.

    Linear-order approximation (no CFG merge): exact for straight-line
    idioms — `call [iat]`, `mov esi,[iat]; call esi`, `call [G]`,
    `mov eax,[G]; call [eax+N]` (function-pointer table at *G),
    `mov eax,[ecx]; call [eax+N]` (vtable), `call [reg+N]` (struct field).
    Returns (kind, detail), kind in import | global | table | vtable |
    struct | reg | direct_const | computed | unknown.
    """
    def resolve(vn, d, hops=0):
        # follow COPY chains; returns (varnode, def-op)
        while d is not None and d["op"] == "COPY" and hops < 12:
            vn, d = d["inputs"][0], d["_d"][0]
            hops += 1
        return vn, d

    vn, d = resolve(vn, d)
    if vn["space"] == "const":
        return ("direct_const", vn["offset"])
    if vn["space"] == "ram":
        a = vn["offset"]
        return ("import", a) if a in iat else ("global", a)
    if d is None:
        if vn["space"] == "register":
            return ("reg", vn.get("reg", hex(vn["offset"])))
        return ("unknown", None)
    if d["op"] != "LOAD":
        return ("computed", d["op"]) if d["op"].startswith("INT_") \
            else ("unknown", d["op"])
    addr, ad = resolve(d["inputs"][1], d["_d"][1])
    if addr["space"] == "const":
        a = addr["offset"]
        return ("import", a) if a in iat else ("global", a)
    base, bd, disp = addr, ad, 0
    if ad is not None and ad["op"] == "INT_ADD":
        (i0, i1), (d0, d1) = ad["inputs"], ad["_d"]
        if i1["space"] == "const":
            base, bd, disp = i0, d0, i1["offset"]
        elif i0["space"] == "const":
            base, bd, disp = i1, d1, i0["offset"]
    base, bd = resolve(base, bd)
    if base["space"] == "const":
        a = (base["offset"] + disp) & 0xFFFFFFFF
        return ("import", a) if a in iat else ("global", a)
    if base["space"] == "ram":
        # mov r,[G]; call [r+N] — function-pointer table at *G
        return ("table", [base["offset"], disp])
    if bd is not None and bd["op"] == "LOAD":
        inner, ind = resolve(bd["inputs"][1], bd["_d"][1])
        if inner["space"] in ("const", "ram"):
            return ("table", [inner["offset"], disp])
        return ("vtable", disp)
    rname = base.get("reg") or f"{base['space']}:{base['offset']:x}"
    return ("struct", [rname, disp])


def _thunk_targets(meta, exe, iat):
    """Ghidra thunks are not in the P-code export, so a `call thunk` would
    dead-end reachability. Decode each thunk's single jump from the PE:
    `FF 25 [iat]` -> import, `E9 rel32` -> function. Returns
    ({thunk: iat_slot}, {thunk: target_va})."""
    img = _image(exe)
    base = img.image_base
    to_imp, to_fn = {}, {}
    for f in meta["functions"]:
        if not f["is_thunk"]:
            continue
        e = f["entry"]
        try:
            b = img.read(e - base, 6)
        except Exception:
            continue
        if b[0] == 0xFF and b[1] == 0x25:
            slot = int.from_bytes(b[2:6], "little")
            if slot in iat:
                to_imp[e] = slot
        elif b[0] == 0xE9:
            to_fn[e] = (e + 5 + int.from_bytes(b[1:5], "little",
                                                 signed=True)) & 0xFFFFFFFF
    return to_imp, to_fn


def _resolve_thunk(va, to_fn, to_imp):
    """Resolve decoded jump chains, including chains ending at an IAT slot.

    A metadata thunk name alone is not proof of an alias: its body may
    change registers or the stack. Only the decoded jump maps are followed.
    """
    path = []
    seen = set()
    while va in to_fn or va in to_imp:
        if va in seen:
            cycle = path[path.index(va):] + [va]
            raise ValueError("thunk cycle " + " -> ".join(
                f"0x{x:08x}" for x in cycle))
        seen.add(va)
        path.append(va)
        if va in to_imp:
            return "import", to_imp[va]
        va = to_fn[va]
    return "function", va


def build_index(meta_path, pcode_path, exe):
    meta = json.loads(Path(meta_path).read_text())
    iat = {}
    for imp in meta["imports"]:
        if imp.get("iat"):
            iat[imp["iat"]] = f'{imp["library"].upper()}!{imp["name"]}'
    thunk_imp, thunk_fn = _thunk_targets(meta, exe, iat)
    fn_entries = {}
    for f in meta["functions"]:
        if not f["is_thunk"] or f["entry"] not in fn_entries:
            fn_entries[f["entry"]] = f["name"]
    strings = {s["address"]: s["value"] for s in meta["strings"]}
    lo = min(s["start"] for s in meta["sections"] if s["name"] == ".rdata")
    hi = max(s["end"] for s in meta["sections"] if s["name"] == ".data")
    funcs = {}
    with open(pcode_path) as fh:
        for line in fh:
            f = json.loads(line)
            defs = {}
            imports, fnrefs, strs, globals_ = set(), set(), set(), set()
            callinds, fsrefs, tails = [], 0, set()
            jmpinds = []
            switch_pcs = {j["pc"] for j in f.get("jumptables", [])
                          if j.get("resolved") and j.get("targets")}
            for op in f["ops"]:
                for vn in op["inputs"]:
                    sp = vn["space"]
                    if sp == "ram":
                        a = vn["offset"]
                        if a in iat:
                            imports.add(a)
                    elif sp == "const" and vn["size"] == 4:
                        v = vn["offset"]
                        if v in iat:
                            imports.add(v)
                        elif v in fn_entries:
                            try:
                                kind, target = _resolve_thunk(v, thunk_fn, thunk_imp)
                            except ValueError:
                                kind, target = "function", v
                            if kind == "import":
                                imports.add(target)
                            elif target != f["entry"]:
                                fnrefs.add(target)
                        elif v in strings:
                            strs.add(v)
                        elif lo <= v <= hi:
                            globals_.add(v)
                    elif sp == "register" and vn.get("reg") == "FS_OFFSET":
                        fsrefs += 1
                if op["op"] == "BRANCH" and op["inputs"][0]["space"] == "ram":
                    t = op["inputs"][0]["offset"]
                    if (t in fn_entries or t in thunk_imp) and t != f["entry"]:
                        tails.add(t)  # tail jump into another function
                op["_d"] = [defs.get(_key(vn)) for vn in op["inputs"]]
                if op["op"] == "CALLIND":
                    kind, det = _classify_target(op["inputs"][0],
                                                 op["_d"][0], iat)
                    callinds.append([op["pc"], kind, det])
                elif op["op"] == "BRANCHIND" and op["pc"] not in switch_pcs:
                    # no recovered jump table: an indirect tail call
                    # (`mov eax,[G]; jmp [eax+N]`, `jmp [iat]`) — same
                    # dispatch problem as CALLIND, so census it as one.
                    kind, det = _classify_target(op["inputs"][0],
                                                 op["_d"][0], iat)
                    jmpinds.append([op["pc"], kind, det])
                for vn in op["out"]:
                    defs[_key(vn)] = op
            calls = set()
            for t in set(f["calls"]) | tails:
                try:
                    kind, target = _resolve_thunk(t, thunk_fn, thunk_imp)
                except ValueError:
                    kind, target = "function", t  # retain for diagnostics
                if kind == "import":
                    imports.add(target)
                else:
                    calls.add(target)
            funcs[f["entry"]] = {
                "name": f["name"],
                "size": f["size"],
                "calls": sorted(calls),
                "tails": sorted(tails),
                "imports": sorted(imports),
                "fnrefs": sorted(fnrefs),
                "strings": sorted(strs),
                "callind": callinds,
                "jmpind": jmpinds,
                "fs": fsrefs,
                "nglobals": len(globals_),
            }
    return {
        "binary": meta["binary"],
        "image_base": meta["image_base"],
        "iat": {str(k): v for k, v in iat.items()},
        "string_table": {str(a): strings[a] for a in
                         sorted({s for r in funcs.values() for s in r["strings"]})},
        "functions": {str(k): v for k, v in funcs.items()},
        "names": {str(k): v for k, v in fn_entries.items()},
        "thunk_fn": {str(k): v for k, v in thunk_fn.items()},
        "thunk_imp": {str(k): v for k, v in thunk_imp.items()},
        "unresolved_thunks": {
            str(f["entry"]): {"name": f["name"], "size": f["size"]}
            for f in meta["functions"] if f["is_thunk"]
            and f["entry"] not in funcs
            and f["entry"] not in thunk_fn and f["entry"] not in thunk_imp
        },
    }


# ------------------------------------------------------------ reachability --

class Index:
    def __init__(self, path):
        d = json.loads(Path(path).read_text())
        self.iat = {int(k): v for k, v in d["iat"].items()}
        self.strings = {int(k): v for k, v in d["string_table"].items()}
        self.funcs = {int(k): v for k, v in d["functions"].items()}
        self.names = {int(k): v for k, v in d["names"].items()}
        self.thunk_fn = {int(k): v for k, v in d.get("thunk_fn", {}).items()}
        self.thunk_imp = {int(k): v for k, v in d.get("thunk_imp", {}).items()}
        self.unresolved_thunks = {
            int(k): v for k, v in d.get("unresolved_thunks", {}).items()}
        self.unresolved_calls = {}
        # Normalize older indices too, so a function -> import thunk chain
        # never looks like a missing function edge.
        for va, f in self.funcs.items():
            calls, imports, issues = set(), set(f["imports"]), []
            for original in f["calls"]:
                try:
                    kind, target = self.target(original)
                except ValueError as exc:
                    calls.add(original)
                    issues.append(("error", original, str(exc)))
                    continue
                if kind == "import":
                    imports.add(target)
                else:
                    calls.add(target)
                    if target not in self.funcs:
                        thunk = self.unresolved_thunks.get(target)
                        if thunk:
                            reason = (f"metadata thunk {thunk['name']} "
                                      f"(size {thunk['size']}) has no exported "
                                      "P-code body or decoded jump target")
                        else:
                            reason = "target has no exported P-code function"
                        issues.append(("warning" if thunk else "error", target, reason))
            f["calls"], f["imports"] = sorted(calls), sorted(imports)
            if issues:
                self.unresolved_calls[va] = issues

    def target(self, va):
        return _resolve_thunk(va, self.thunk_fn, self.thunk_imp)

    def resolve(self, va):
        """Return the terminal function VA or import slot; reject cycles."""
        return self.target(va)[1]

    def call_issues(self, vertices):
        for va in sorted(vertices):
            for severity, target, reason in self.unresolved_calls.get(va, []):
                yield severity, va, target, reason

    def name(self, va):
        f = self.funcs.get(va)
        return f["name"] if f else self.names.get(va, "?")

    def succ(self, va, fnrefs):
        f = self.funcs.get(va)
        if not f:
            return []
        out = list(f["calls"])
        if fnrefs:
            out += f["fnrefs"]
        resolved = set()
        for t in out:
            try:
                kind, target = self.target(t)
            except ValueError:
                kind, target = "function", t
            if kind == "function":
                resolved.add(target)
        # Keep missing targets visible to callers. reach() counts only
        # exported function bodies; call_issues() explains any omitted edge.
        return sorted(resolved)

    def reach(self, roots, stop=(), fnrefs=False, depth=None):
        stop = {self.resolve(r) for r in stop}
        roots = [self.resolve(r) for r in roots]
        dist = {}
        parent = {}
        q = deque()
        for r in roots:
            if r not in self.funcs:
                raise ValueError(f"root 0x{r:08x} has no exported P-code function")
            dist[r] = 0
            q.append(r)
        while q:
            v = q.popleft()
            if depth is not None and dist[v] >= depth:
                continue
            for t in self.succ(v, fnrefs):
                if t in stop or t not in self.funcs:
                    continue        # stop = never entered (owned elsewhere)
                if t not in dist:
                    dist[t] = dist[v] + 1
                    parent[t] = v
                    q.append(t)
        return dist, parent


def _va(s):
    return int(s, 16) if s.lower().startswith("0x") else int(s, 16)


def _vas(s):
    return [_va(x) for x in s.split(",") if x.strip()] if s else []


def _fmt_callind(c, idx):
    pc, kind, det = c
    if kind == "import":
        return f"0x{pc:08x} import {idx.iat.get(det, hex(det))}"
    if kind == "global":
        return f"0x{pc:08x} global [0x{det:08x}]"
    if kind == "table":
        return f"0x{pc:08x} table [[0x{det[0]:08x}]+0x{det[1]:x}]"
    if kind == "vtable":
        return f"0x{pc:08x} vtable [[obj]+0x{det:x}]"
    if kind == "struct":
        return f"0x{pc:08x} struct [{det[0]}+0x{det[1]:x}]"
    return f"0x{pc:08x} {kind} {det}"


def cmd_index(a):
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    d = build_index(a.meta, a.pcode, a.exe)
    out.write_text(json.dumps(d))
    n = len(d["functions"])
    ci = sum(len(f["callind"]) for f in d["functions"].values())
    ji = sum(len(f["jmpind"]) for f in d["functions"].values())
    print(f"boot_trace: indexed {n} functions, {ci} CALLIND sites, "
          f"{ji} unresolved BRANCHIND (indirect tail jumps) -> {out}")
    idx = Index(out)
    errors, warnings = _report_call_issues(idx, idx.funcs)
    print(f"boot_trace: direct-call coverage: {errors} errors, "
          f"{warnings} warnings", file=sys.stderr)
    return 1 if errors else 0


def _report_call_issues(idx, vertices, file=None):
    """Report each unresolved target once, with all reached callers."""
    if file is None:
        file = sys.stderr
    grouped = {}
    for severity, caller, target, reason in idx.call_issues(vertices):
        grouped.setdefault((severity, target, reason), set()).add(caller)
    errors = warnings = 0
    for (severity, target, reason), callers in sorted(grouped.items()):
        users = ", ".join(f"0x{x:08x}" for x in sorted(callers))
        print(f"{severity}: unresolved call target 0x{target:08x}: "
              f"{reason}; callers {users}", file=file)
        errors += severity == "error"
        warnings += severity == "warning"
    return errors, warnings


def cmd_func(a):
    idx = Index(a.index)
    va = _va(a.va)
    f = idx.funcs.get(va)
    if not f:
        print(f"no function at 0x{va:08x}")
        return 1
    print(f"0x{va:08x} {f['name']} size={f['size']} fs_refs={f['fs']}")
    for t in f["calls"]:
        print(f"  call   0x{t:08x} {idx.name(t)}")
    for t in f["fnrefs"]:
        print(f"  fnref  0x{t:08x} {idx.name(t)}")
    for t in f["imports"]:
        print(f"  import {idx.iat[t]}")
    for c in f["callind"]:
        print(f"  callind {_fmt_callind(c, idx)}")
    for c in f.get("jmpind", []):
        print(f"  jmpind  {_fmt_callind(c, idx)}")
    for s in f["strings"]:
        print(f"  str    0x{s:08x} {idx.strings.get(s, '')!r}")
    return 0


def cmd_reach(a):
    idx = Index(a.index)
    roots = _vas(a.frm)
    dist, parent = idx.reach(roots, _vas(a.stop), a.fnrefs, a.depth)
    if a.tree:
        children = {}
        for c, p in parent.items():
            children.setdefault(p, []).append(c)
        def walk(v, ind):
            f = idx.funcs.get(v, {})
            imps = ",".join(idx.iat[i].split("!")[1] for i in f.get("imports", []))
            print(f"{'  ' * ind}0x{v:08x} {idx.name(v)}"
                  + (f"  [{imps}]" if a.imports and imps else ""))
            for c in sorted(children.get(v, [])):
                walk(c, ind + 1)
        for r in dict.fromkeys(idx.resolve(x) for x in roots):
            walk(r, 0)
    else:
        for v in sorted(dist, key=lambda x: (dist[x], x)):
            print(f"{dist[v]:3d} 0x{v:08x} {idx.name(v)}")
    print(f"# reached {len(dist)} functions", file=sys.stderr)
    _report_call_issues(idx, dist)
    return 0


def _reached_imports(idx, dist):
    imps = {}
    for v in dist:
        for i in idx.funcs.get(v, {}).get("imports", []):
            imps.setdefault(idx.iat[i], set()).add(v)
    return imps


def cmd_imports(a):
    idx = Index(a.index)
    dist, _ = idx.reach(_vas(a.frm), _vas(a.stop), a.fnrefs, a.depth)
    imps = _reached_imports(idx, dist)
    for name in sorted(imps, key=str.lower):
        users = ",".join(f"0x{u:08x}" for u in sorted(imps[name])[:4])
        print(f"{name}\t{len(imps[name])}\t{users}")
    print(f"# {len(imps)} of {len(idx.iat)} imports reached from "
          f"{len(dist)} functions", file=sys.stderr)
    _report_call_issues(idx, dist)
    return 0


def cmd_callind(a):
    idx = Index(a.index)
    dist, _ = idx.reach(_vas(a.frm), _vas(a.stop), a.fnrefs, a.depth)
    hist = {}
    for v in sorted(dist):
        f = idx.funcs.get(v, {})
        for how, c in ([("call", c) for c in f.get("callind", [])] +
                       [("jmp", c) for c in f.get("jmpind", [])]):
            hist[c[1]] = hist.get(c[1], 0) + 1
            if not a.summary:
                print(f"0x{v:08x} {idx.name(v):24s} {how:4s} "
                      f"{_fmt_callind(c, idx)}")
    print("# kinds: " + ", ".join(f"{k}={n}" for k, n in sorted(hist.items())),
          file=sys.stderr)
    _report_call_issues(idx, dist)
    return 0


def _imp_short(full):
    """'KERNEL32.DLL!GetTickCount' -> 'KERNEL32!GetTickCount'."""
    dll, name = full.split("!", 1)
    return f"{dll[:-4] if dll.endswith('.DLL') else dll}!{name}"


def _table_word(img, slot):
    try:
        raw = img.read(slot - img.image_base, 4)
        if len(raw) != 4:
            raise ValueError(f"short read: {len(raw)} of 4 bytes")
    except Exception as exc:
        raise ValueError(f"cannot read table word 0x{slot:08x}: {exc}") from exc
    return int.from_bytes(raw, "little")


def _stage_roots(st, img):
    roots = [st["va"]] + list(st.get("roots", []))
    for tva, n in st.get("tables", []):
        for i in range(n):
            try:
                v = _table_word(img, tva + 4 * i)
            except ValueError as exc:
                raise ValueError(f"stage {st['id']}: {exc}") from exc
            if v and v not in st.get("exclude", ()):
                roots.append(v)
    return roots


def _load_boot(path):
    doc = tomllib.loads(Path(path).read_text())
    return doc, doc.get("meta", {}), doc.get("stage", [])


def _slice(idx, img, doc_meta, stages, extra_stop=()):
    """Per-stage reach in declared order. Returns
    [(stage, dist, new_import_names)], union dist. Stages with
    action = "skip" (not executed) or "replace" (native body) are reported
    but stay out of the union."""
    gstop = list(doc_meta.get("stop", [])) + list(extra_stop)
    seen_imp, union, out = set(), {}, []
    for st in stages:
        roots = []
        for va in _stage_roots(st, img):
            try:
                r = idx.resolve(va)
            except ValueError:
                continue  # check reports invalid/cyclic stage roots
            if r in idx.funcs:
                roots.append(r)
        dist, _ = idx.reach(roots, gstop + list(st.get("stop", [])), False,
                            st.get("depth"))
        imps = {_imp_short(n) for n in _reached_imports(idx, dist)}
        skip = st.get("action") in ("skip", "replace")
        out.append((st, dist, sorted(imps - seen_imp, key=str.lower)))
        if skip:
            continue
        seen_imp |= imps
        for v in dist:
            union.setdefault(v, st["id"])
    return out, union


def cmd_check(a):
    """Validate metadata/boot/boot_path.toml against the index: every stage
    VA/root is a function entry (after thunk resolution), every listed import
    is a Game.exe import and is statically reached from that stage (or the
    stage is marked dynamic), and nothing reached is left unlisted."""
    idx = Index(a.index)
    img = _image(a.exe)
    doc, meta, stages = _load_boot(a.toml)
    errors = warnings = 0
    known = {_imp_short(v).lower() for v in idx.iat.values()}
    readable_stages = []
    for order, st in enumerate(stages):
        if st.get("order") != order:
            print(f"error: stage {st['id']}: order {st.get('order')} "
                  f"does not match declared position {order}")
            errors += 1
        try:
            roots = _stage_roots(st, img)
        except ValueError as exc:
            print(f"error: {exc}")
            errors += 1
            continue
        readable_stages.append(st)
        for r in roots:
            try:
                resolved = idx.resolve(r)
            except ValueError as exc:
                print(f"error: stage {st['id']}: {exc}")
                errors += 1
                continue
            if resolved not in idx.funcs:
                print(f"error: stage {st['id']}: root 0x{r:08x} is not a "
                      f"function entry")
                errors += 1
    results, union = _slice(idx, img, meta, readable_stages)
    graph_errors, graph_warnings = _report_call_issues(idx, union, sys.stdout)
    errors += graph_errors
    warnings += graph_warnings
    reached_before = set()
    for st, dist, new in results:
        reached = {_imp_short(n).lower() for n in _reached_imports(idx, dist)}
        listed = {i.lower() for i in st.get("imports", [])}
        for imp in st.get("imports", []):
            if imp.lower() not in known:
                print(f"error: stage {st['id']}: {imp} is not a Game.exe import")
                errors += 1
            elif imp.lower() not in reached and not st.get("dynamic", False):
                print(f"warning: stage {st['id']}: {imp} not statically "
                      f"reached from its roots")
                warnings += 1
        for imp in new:
            if imp.lower() not in listed and imp.lower() not in reached_before:
                print(f"error: stage {st['id']}: reaches {imp} but does not "
                      f"list it")
                errors += 1
        if st.get("action") not in ("skip", "replace"):
            reached_before |= reached | listed
    nimp = len({_imp_short(n) for n in _reached_imports(idx, union)})
    print(f"boot_trace check: {len(stages)} stages, {len(union)} functions, "
          f"{nimp} imports in slice; {errors} errors, {warnings} warnings")
    return 1 if errors else 0


def _hazards(pcode_path, union):
    """Count floating widths and userops in the declared slice.

    These are fidelity/coverage inputs, not emitted-trap counts: current
    runtime support must be checked separately. Streams the JSONL once.
    """
    want = set(union)
    x87, sse, other, fns = 0, 0, {}, {}
    with open(pcode_path) as fh:
        for line in fh:
            f = json.loads(line)
            if f["entry"] not in want:
                continue
            n10 = n16 = 0
            for op in f["ops"]:
                sizes = {v["size"] for v in op["inputs"] + op["out"]}
                if 10 in sizes:
                    n10 += 1
                if 16 in sizes:
                    n16 += 1
                if op["op"] == "CALLOTHER":
                    k = op["inputs"][0]["offset"]
                    other[k] = other.get(k, 0) + 1
            if n10 or n16:
                fns[f["entry"]] = (n10, n16)
            x87 += n10
            sse += n16
    print(f"# hazards: x87-80bit ops {x87}, SSE-128 ops {sse} in "
          f"{len(fns)} functions; CALLOTHER ids {dict(sorted(other.items()))}",
          file=sys.stderr)
    for e, (a10, a16) in sorted(fns.items(), key=lambda kv: -sum(kv[1]))[:25]:
        print(f"#   0x{e:08x} {union[e]:16s} x87={a10} sse={a16}",
              file=sys.stderr)


def cmd_slice(a):
    """Union boot slice from boot_path.toml: per-stage reach + first-seen
    imports (to write/refresh the toml), the required-imports list, and the
    indirect-call census of the slice."""
    idx = Index(a.index)
    img = _image(a.exe)
    doc, meta, stages = _load_boot(a.toml)
    results, union = _slice(idx, img, meta, stages)
    for st, dist, new in results:
        print(f"[{st['id']}] 0x{st['va']:08x} reach={len(dist)} "
              f"new_imports={len(new)}")
        for n in new:
            print(f"    {n}")
    imps = _reached_imports(idx, union)
    # "core" = still reached when the declared diagnostic helpers are cut
    # off. This graph classification does not establish runtime execution.
    _, core_union = _slice(idx, img, meta, stages, meta.get("diag_stop", []))
    core = {_imp_short(n) for n in _reached_imports(idx, core_union)}
    if a.imports_out:
        firsts = {}
        for st, dist, new in results:
            if st.get("action") in ("skip", "replace"):
                continue
            for n in new:
                firsts.setdefault(n, st["id"])
        rows = sorted((_imp_short(n) for n in imps), key=str.lower)
        lines = [f"# required_imports.txt — Win32 imports statically reachable "
                 f"from {Path(a.toml).name}",
                 "# (declared roots include callbacks; skip/replace stages excluded). Columns: import, "
                 "first stage, core|diag",
                 "# core = reachable with meta.diag_stop cut; diag = removed by that cut. Neither proves runtime use.",
                 "# This declared static slice is not a complete-game or complete-boot coverage proof.",
                 "# Regenerate: python3 tools/recomp/boot_trace.py slice "
                 "build/boot/index.json metadata/boot/boot_path.toml "
                 "--imports-out metadata/boot/required_imports.txt"]
        lines += [f"{n}\t{firsts.get(n, '?')}\t{'core' if n in core else 'diag'}"
                  for n in rows]
        Path(a.imports_out).write_text("\n".join(lines) + "\n")
    print(f"# core imports: {len(core)} (functions {len(core_union)}); "
          f"diag-only: {len(imps) - len(core)}", file=sys.stderr)
    _report_call_issues(idx, union)
    hist = {}
    sites = []
    for v in sorted(union):
        f = idx.funcs[v]
        for how, c in ([("call", c) for c in f["callind"]] +
                       [("jmp", c) for c in f.get("jmpind", [])]):
            k = c[1]
            if k == "table":
                k = f"table[0x{c[2][0]:08x}]"
            hist[k] = hist.get(k, 0) + 1
            sites.append((v, how, c))
    if a.pcode:
        _hazards(a.pcode, union)
    if a.callind:
        for v, how, c in sites:
            print(f"0x{v:08x} {union[v]:16s} {how:4s} {_fmt_callind(c, idx)}")
    print(f"# slice: {len(union)} functions, {len(imps)} imports, "
          f"{len(sites)} indirect sites", file=sys.stderr)
    for k, n in sorted(hist.items(), key=lambda kv: -kv[1]):
        print(f"#   {k:24s} {n}", file=sys.stderr)
    return 0

# --------------------------------------------------- data-side code pointers --

def _image(path):
    from pe import PEImage
    return PEImage.from_file(path)


def _reloc_slots(img):
    """Linear VAs of every HIGHLOW (type 3) relocation."""
    out = []
    for page, ents in img.relocations():
        for typ, off in ents:
            if typ == 3:
                out.append(img.image_base + page + off)
    return out


def cmd_codeptrs(a):
    """Every relocated dword in a data section whose value lands in an
    executable section is a real code pointer (the relocation proves it is
    an address, not data). Scan per section — a single [.rdata, .data] span
    once skipped 0x706000-0x709000 because of a boundary off-by-one."""
    meta = json.loads(Path(a.meta).read_text())
    img = _image(a.exe)
    base = img.image_base
    secs = [(base + s.vaddr, base + s.vaddr + max(s.vsize, s.rawsize), s)
            for s in img.sections]
    text = [(lo, hi) for lo, hi, s in secs if s.chars & 0x20000000]
    entries = {f["entry"] for f in meta["functions"]}
    spans = sorted((f["entry"], f["entry"] + max(f["size"], 1))
                   for f in meta["functions"] if not f["is_thunk"])
    import bisect
    starts = [x[0] for x in spans]

    def inside(v):
        i = bisect.bisect_right(starts, v) - 1
        return i >= 0 and spans[i][0] <= v < spans[i][1]

    missing, orphan, nslots = {}, set(), 0
    for slot in _reloc_slots(img):
        sec = next((s for lo, hi, s in secs if lo <= slot < hi), None)
        if sec is None:
            continue
        if slot - base + 4 > sec.vaddr + sec.rawsize:
            continue        # bss tail: no file bytes, value is 0 at load
        v = int.from_bytes(img.read(slot - base, 4), "little")
        if not any(lo <= v < hi for lo, hi in text):
            continue
        if sec.chars & 0x20000000:
            # instruction operand (`push offset cb`, `mov [G], offset fn`):
            # also hits inline switch tables, so only accept targets that
            # look like an MSVC function start — 16-byte aligned, preceded
            # by int3/nop padding or a ret.
            if not a.code or v & 15:
                continue
            prev = img.read(v - base - 3, 3)
            if not (prev[2] in (0xCC, 0x90, 0xC3)
                    or (prev[0] == 0xC2 and prev[2] == 0)):
                continue
        nslots += 1
        if v in entries:
            continue
        if inside(v):
            orphan.add(v)       # label inside a known function (SEH, switch)
        else:
            missing.setdefault(f"0x{v:x}", []).append(f"0x{slot:x}")
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(missing, indent=0, sort_keys=True))
    (out.parent / "orphan_codeptrs.json").write_text(json.dumps(sorted(orphan)))
    print(f"boot_trace codeptrs: {nslots} relocated code pointers in data; "
          f"{len(missing)} targets outside any function -> {out}; "
          f"{len(orphan)} inside function bodies")
    return 0


def cmd_table(a):
    idx = Index(a.index)
    img = _image(a.exe)
    base = img.image_base
    va = _va(a.va)
    for i in range(a.n):
        slot = va + 4 * i
        v = _table_word(img, slot)
        f = idx.funcs.get(v)
        tag = ""
        if f:
            dist, _ = idx.reach([v], depth=a.depth)
            imps = sorted({idx.iat[m].split("!")[1] for x in dist
                           for m in idx.funcs.get(x, {}).get("imports", [])})
            tag = f"{f['name']:24s} reach={len(dist):4d} " + ",".join(imps[:a.maximp])
        elif v:
            tag = "(not a function entry)"
        print(f"[{i:2d}] +0x{4*i:03x} 0x{slot:08x} -> 0x{v:08x} {tag}")
    return 0


SEED_SCRIPT = r"""# Ghidra post-script written by tools/recomp/boot_trace.py seedscript.
# Creates functions at the code pointers listed in missing_functions.json,
# re-runs analysis on the changes, then exports meta JSON + P-code JSONL by
# exec'ing the tracked export scripts (tools/ghidra/).
#   tools/ghidra/run_headless.sh priv/game/1.14b/PC/Game.exe \
#       build/boot/seed_and_export.py build/boot/missing_functions.json \
#       build/boot/seeded_meta.json build/boot/seeded_pcode.jsonl \
#       build/boot/seeded_summary.txt tools/ghidra
import json
import os

from ghidra.app.cmd.disassemble import DisassembleCommand
from ghidra.app.cmd.function import CreateFunctionCmd

args = list(getScriptArgs())
missing_path, out_meta, out_jsonl, out_summary, tooldir = args[:5]
prog = currentProgram
af = prog.getAddressFactory().getDefaultAddressSpace()
fm = prog.getFunctionManager()
listing = prog.getListing()

missing = sorted(int(k, 16) for k in json.load(open(missing_path)))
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
analyzeChanges(prog)
print("d2r-seed: analyzeChanges done; functions now %d" % fm.getFunctionCount())
with open(os.path.join(os.path.dirname(out_meta), "seed_failed.json"), "w") as fh:
    json.dump([hex(v) for v in failed], fh)


def run_export(script, sargs):
    g = dict(globals())
    g["getScriptArgs"] = lambda: sargs
    g["currentProgram"] = prog  # PyGhidra injects these outside globals()
    g["monitor"] = monitor
    exec(compile(open(os.path.join(tooldir, script)).read(), script, "exec"), g)


run_export("export_meta.py", [out_meta])
run_export("export_pcode_jsonl.py", [out_jsonl, out_summary])
print("d2r-seed: [OK]")
"""


def cmd_seedscript(a):
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(SEED_SCRIPT)
    print(f"boot_trace: wrote Ghidra seed post-script -> {out}")
    return 0


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("index")
    s.add_argument("meta")
    s.add_argument("pcode")
    s.add_argument("--exe", default="priv/game/1.14b/PC/Game.exe",
                   help="the PE itself (thunk decoding)")
    s.add_argument("-o", "--out", default=str(DEFAULT_INDEX))
    s.set_defaults(fn=cmd_index)
    s = sub.add_parser("func")
    s.add_argument("index")
    s.add_argument("va")
    s.set_defaults(fn=cmd_func)
    for nm, fn in (("reach", cmd_reach), ("imports", cmd_imports),
                   ("callind", cmd_callind)):
        s = sub.add_parser(nm)
        s.add_argument("index")
        s.add_argument("--from", dest="frm", required=True)
        s.add_argument("--stop", default="")
        s.add_argument("--fnrefs", action="store_true",
                       help="also follow function-pointer constants")
        s.add_argument("--depth", type=int)
        if nm == "reach":
            s.add_argument("--tree", action="store_true")
            s.add_argument("--imports", action="store_true")
        if nm == "callind":
            s.add_argument("--summary", action="store_true")
        s.set_defaults(fn=fn)
    s = sub.add_parser("table")
    s.add_argument("index")
    s.add_argument("exe")
    s.add_argument("va")
    s.add_argument("n", type=int)
    s.add_argument("--depth", type=int, default=2,
                   help="reach depth for the per-slot import summary")
    s.add_argument("--maximp", type=int, default=8)
    s.set_defaults(fn=cmd_table)
    s = sub.add_parser("codeptrs")
    s.add_argument("meta")
    s.add_argument("exe")
    s.add_argument("-o", "--out", default="build/boot/missing_functions.json")
    s.add_argument("--code", action="store_true",
                   help="also take relocated .text operands (callbacks "
                        "passed as immediates), filtered to function-start "
                        "shapes")
    s.set_defaults(fn=cmd_codeptrs)
    s = sub.add_parser("seedscript")
    s.add_argument("-o", "--out", default="build/boot/seed_and_export.py")
    s.set_defaults(fn=cmd_seedscript)
    s = sub.add_parser("check")
    s.add_argument("index")
    s.add_argument("toml")
    s.add_argument("--exe", default="priv/game/1.14b/PC/Game.exe")
    s.set_defaults(fn=cmd_check)
    s = sub.add_parser("slice")
    s.add_argument("index")
    s.add_argument("toml")
    s.add_argument("--exe", default="priv/game/1.14b/PC/Game.exe")
    s.add_argument("--imports-out", help="write required-imports list here")
    s.add_argument("--callind", action="store_true",
                   help="list every indirect call/jump site in the slice")
    s.add_argument("--pcode", help="P-code JSONL: also report lifter "
                   "hazards (x87-80, SSE-128, CALLOTHER) inside the slice")
    s.set_defaults(fn=cmd_slice)
    a = p.parse_args(argv)
    try:
        return a.fn(a) or 0
    except (OSError, ValueError) as exc:
        print(f"boot_trace: error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
