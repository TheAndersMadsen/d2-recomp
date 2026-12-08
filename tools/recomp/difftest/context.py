#!/usr/bin/env python3
"""context.py — whole-module lift context for the differential tester.

Production (tools/recomp/build_game.py) lifts every function against the
whole module: `pcodelift.load_module(export, supplements)` merges the gap
supplement (code the export never covered) and computes cross-body alt
entries (instruction starts inside body O that another body branches /
falls / calls into; LIFTER.md "shared-state transfer"). A body with alt
entries is emitted differently (static `b_<entry>(c, at)` + `switch (at)`
prologue + one C entry per alt), so testing functions one by one without
that context would not test the code the game runs.

Loading the whole export takes ~20 s and ~6 GB, so this runs once per
(export, supplements, lifter) in a subprocess and caches the small result:

    alt_owner   {alt address: owner entry}
    jumptables  {pc: [targets]}            module-level (supplements)
    alt_sources {alt address: [[kind, source pc, source function], ...]}
    supplement_entries [entry, ...]        functions the supplements add

Usage (run.py does this): context.py --lifter SNAP/pcodelift.py --pcode P
    [--supplement S ...] --out build/difftest/.../context.json
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from paths import destination                              # noqa: E402

CONTEXT_VERSION = 2


def _ident(path: str) -> dict:
    st = os.stat(path)
    return {"path": os.path.realpath(path), "size": st.st_size,
            "mtime_ns": st.st_mtime_ns, "ctime_ns": st.st_ctime_ns,
            "device": st.st_dev, "inode": st.st_ino}


def key(lifter: str, pcode: str, supplements: list[str]) -> str:
    h = hashlib.sha256()
    h.update(str(CONTEXT_VERSION).encode())
    h.update(Path(lifter).read_bytes())
    h.update((HERE / "context.py").read_bytes())
    for p in [pcode] + list(supplements):
        h.update(json.dumps(_ident(p), sort_keys=True).encode())
    return h.hexdigest()[:16]


def compute(lifter: str, pcode: str, supplements: list[str]) -> dict:
    spec = importlib.util.spec_from_file_location("pcodelift", lifter)
    pl = importlib.util.module_from_spec(spec)
    sys.modules["pcodelift"] = pl
    spec.loader.exec_module(pl)
    if not hasattr(pl.Module, "compute_alt_entries"):
        # lifter predates cross-body entries: empty context
        return {"alt_owner": {}, "jumptables": {}, "alt_sources": {},
                "supplement_entries": [], "unowned_targets": 0}
    mod = pl._load_module(pcode)
    base = set(mod.functions)
    for sp in supplements:
        pl.merge_supplement(mod, pl._load_module(sp, allow_empty=True))
    mod.compute_alt_entries()
    alt = mod.alt_owner
    # who transfers into each alt entry (selection data for chain mode;
    # mirrors compute_alt_entries' edge kinds)
    sources: dict[int, set] = {}
    term = getattr(pl.FuncLifter, "TERMINAL", set())
    aliases = getattr(pl, "OP_ALIASES", {})
    for e, f in mod.functions.items():
        ops = sorted(f["ops"], key=lambda o: (o["pc"], o["seq"]))
        pcs = {o["pc"] for o in ops}
        for i, o in enumerate(ops):
            name = aliases.get(o["op"], o["op"])
            ins = o.get("inputs") or []
            if name in ("BRANCH", "CBRANCH", "CALL") and ins and ins[0] \
                    and ins[0].get("space") == "ram":
                t = ins[0]["offset"]
                if t in alt and t not in pcs:
                    sources.setdefault(t, set()).add((name, o["pc"], e))
            last = i + 1 == len(ops) or ops[i + 1]["pc"] != o["pc"]
            if last and name not in term:
                nxt = o.get("next")
                if nxt in alt and nxt not in pcs:
                    sources.setdefault(nxt, set()).add(("FALL", o["pc"], e))
        jts: dict = {}
        pl._normalize_jumptables(f, jts)
        for pc, targets in list(jts.items()) + [
                (p, t) for p, t in mod.jumptables.items() if p in pcs]:
            for t in targets:
                if t in alt and t not in pcs:
                    sources.setdefault(t, set()).add(("JUMPTABLE", pc, e))
    return {"alt_owner": {str(a): o for a, o in sorted(alt.items())},
            "jumptables": {str(p): t for p, t in sorted(mod.jumptables.items())},
            "alt_sources": {str(a): sorted(v) for a, v in sorted(sources.items())},
            "supplement_entries": sorted(set(mod.functions) - base),
            "unowned_targets": len(mod.unowned_targets)}


def load(lifter: str, pcode: str, supplements: list[str],
         cache_dir: Path) -> dict:
    """Cached context (computed in a subprocess: keeps ~6 GB out of the
    parent that forks the workers)."""
    k = key(lifter, pcode, supplements)
    path = destination(Path(cache_dir) / f"context-{k}.json")
    if not path.exists():
        print(f"context: whole-module pass ({Path(pcode).name}"
              + "".join(f" + {Path(s).name}" for s in supplements)
              + ", one-time ~30 s) ...", flush=True)
        path.parent.mkdir(parents=True, exist_ok=True)
        cmd = [sys.executable, str(HERE / "context.py"), "--lifter", lifter,
               "--pcode", pcode, "--out", str(path)]
        for s in supplements:
            cmd += ["--supplement", s]
        subprocess.run(cmd, check=True)
    doc = json.loads(path.read_text())
    doc["key"] = k
    doc["alt_owner"] = {int(a): o for a, o in doc["alt_owner"].items()}
    doc["jumptables"] = {int(p): t for p, t in doc["jumptables"].items()}
    doc["alt_sources"] = {int(a): [tuple(x) for x in v]
                          for a, v in doc["alt_sources"].items()}
    return doc


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--lifter", required=True)
    ap.add_argument("--pcode", required=True)
    ap.add_argument("--supplement", action="append", default=[])
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    doc = compute(a.lifter, a.pcode, a.supplement)
    out = destination(a.out)
    tmp = destination(str(out) + ".tmp")
    tmp.write_text(json.dumps(doc) + "\n")
    os.replace(tmp, out)
    print(f"context: {len(doc['alt_owner'])} alt entries in "
          f"{len(set(doc['alt_owner'].values()))} bodies, "
          f"{len(doc['supplement_entries'])} supplement functions, "
          f"{doc['unowned_targets']} unowned targets -> {out}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
