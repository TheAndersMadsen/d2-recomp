#!/usr/bin/env python3
"""index.py — one-pass function index over the whole-binary P-code JSONL.

The raw dump (build/ghidra/game114b_pcode.jsonl) is ~700 MB; parsing it for
every difftest run is too slow. This module scans it once and caches a small
JSON index next to the other difftest artifacts:

    entry -> {name, size, ops, off, len, leaf, calls, ...}

`off`/`len` are byte offsets of the function's JSONL line, so the driver can
seek straight to the few functions it needs. The cache is invalidated when
the JSONL/PE identity, size or nanosecond mtime/ctime change (build/ghidra/*.jsonl may be
a symlink the pipeline re-points, e.g. to the seeded export).

Classification used by the batch selector (`run.py --funcs`):
  leaf     no CALL / CALLIND and no BRANCH out of the function's own
           instruction set (no tail calls)
  nonleaf  everything else
`ranges` lists the body's instruction byte ranges [lo, hi), so trace
addresses map back to functions (boot.py).
Extra facts recorded for triage: has_float (FLOAT_*/INT2FLOAT/...),
has_callother, has_branchind, ret_n (stack bytes the function's `ret imm16`
pops, read from the image bytes at its RETURN pcs; None when it never returns).
Python stdlib only; image bytes come from tools/recomp/pe.py.
"""
from __future__ import annotations

import hashlib
import json
import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from pe import PEImage                                     # noqa: E402
from paths import destination                              # noqa: E402

FLOAT_OPS = {"INT2FLOAT", "UINT2FLOAT", "FLOAT2FLOAT", "TRUNC", "ROUND"}
INDEX_VERSION = 5


def identity(path: str) -> dict:
    st = os.stat(path)
    return {"path": os.path.realpath(path), "size": st.st_size,
            "mtime_ns": st.st_mtime_ns, "ctime_ns": st.st_ctime_ns,
            "device": st.st_dev, "inode": st.st_ino}


def _ret_n(image: PEImage, pcs: list[int]) -> int | None:
    """Bytes popped by `ret`/`ret imm16` at the RETURN pcs (first wins)."""
    for pc in pcs:
        rva = pc - image.image_base
        try:
            b = image.read(rva, 3)
        except Exception:                                  # noqa: BLE001
            continue
        if not b:
            continue
        if b[0] == 0xC3:
            return 0
        if b[0] == 0xC2 and len(b) == 3:
            return b[1] | (b[2] << 8)
    return None


def summarize(func: dict, image: PEImage) -> dict:
    ops = func["ops"]
    pcs = {o["pc"] for o in ops}
    names = {o["op"] for o in ops}
    out_branch = False
    for o in ops:
        if o["op"] in ("BRANCH", "CBRANCH") and o["inputs"]:
            t = o["inputs"][0]
            if t["space"] == "ram" and t["offset"] not in pcs:
                out_branch = True
    ret_pcs = sorted({o["pc"] for o in ops if o["op"] == "RETURN"})
    # instruction byte ranges [lo, hi) of the body: maps a return address
    # or trace pc back to its function (boot.py)
    nxt = {o["pc"]: o.get("next") or o["pc"] + 1 for o in ops}
    ranges: list[list[int]] = []
    for pc in sorted(pcs):
        end = max(nxt[pc], pc + 1)
        if ranges and pc <= ranges[-1][1]:
            ranges[-1][1] = max(ranges[-1][1], end)
        else:
            ranges.append([pc, end])
    return {
        "name": func.get("name", "?"),
        "size": func.get("size", 0),
        "ops": len(ops),
        "insns": len(pcs),
        "has_call": "CALL" in names,
        "has_callind": "CALLIND" in names,
        "has_branchind": "BRANCHIND" in names,
        "has_callother": "CALLOTHER" in names,
        "has_float": any(n.startswith("FLOAT_") or n in FLOAT_OPS
                         for n in names),
        "out_branch": out_branch,
        "leaf": not ({"CALL", "CALLIND"} & names) and not out_branch,
        "calls": func.get("calls", []),
        "ret_n": _ret_n(image, ret_pcs),
        "ranges": ranges,
    }


def build(jsonl: str, pe_path: str) -> dict:
    sources = {"pcode": identity(jsonl), "pe": identity(pe_path)}
    image = PEImage.from_file(pe_path)
    funcs: dict[str, dict] = {}
    digest = hashlib.sha256()
    with open(jsonl, "rb") as fh:
        off = 0
        for raw in fh:
            digest.update(raw)
            ln = len(raw)
            line = raw.strip()
            if line and not line.startswith(b"//"):
                obj = json.loads(line)
                if "ops" in obj:
                    rec = summarize(obj, image)
                    rec["off"], rec["len"] = off, ln
                    funcs[str(obj["entry"])] = rec
            off += ln
    if sources != {"pcode": identity(jsonl), "pe": identity(pe_path)}:
        raise RuntimeError("difftest inputs changed while building the index")
    st = os.stat(jsonl)
    return {"version": INDEX_VERSION, "jsonl": os.path.realpath(jsonl),
            "jsonl_size": st.st_size, "jsonl_mtime": int(st.st_mtime),
            "sources": sources, "jsonl_sha256": digest.hexdigest(),
            "pe_sha256": hashlib.sha256(image.data).hexdigest(),
            "functions": funcs}


def cache_path(jsonl: str) -> str:
    """Per-dump index cache, keyed by the dump's resolved path."""
    real = os.path.realpath(jsonl)
    tag = hashlib.sha256(real.encode()).hexdigest()[:8]
    return str(HERE.parents[2] / "build/difftest" /
               f"index-{Path(real).stem}-{tag}.json")


def load(jsonl: str, pe_path: str, cache: str | None = None) -> dict:
    """Return the cached index, rebuilding when stale or missing."""
    cache = destination(cache or cache_path(jsonl))
    sources = {"pcode": identity(jsonl), "pe": identity(pe_path)}
    try:
        with open(cache, "r", encoding="utf-8") as fh:
            idx = json.load(fh)
        if (idx.get("version") == INDEX_VERSION
                and idx.get("sources") == sources):
            return idx
    except (OSError, json.JSONDecodeError):
        pass
    print(f"index: scanning {jsonl} (one-time, ~1 min) ...", flush=True)
    idx = build(jsonl, pe_path)
    Path(cache).parent.mkdir(parents=True, exist_ok=True)
    tmp = destination(str(cache) + ".tmp")
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump(idx, fh)
    os.replace(tmp, cache)
    print(f"index: {len(idx['functions'])} functions -> {cache}", flush=True)
    return idx


def read_function(jsonl: str, rec: dict) -> dict:
    with open(jsonl, "rb") as fh:
        fh.seek(rec["off"])
        return json.loads(fh.read(rec["len"]))


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--pcode", default="build/ghidra/game114b_pcode.jsonl")
    ap.add_argument("--pe", default="priv/game/1.14b/PC/Game.exe")
    ap.add_argument("--cache", help="default: per-dump, see cache_path()")
    a = ap.parse_args()
    ix = load(a.pcode, a.pe, a.cache)
    fs = ix["functions"].values()
    print(f"functions={len(ix['functions'])} "
          f"leaf={sum(f['leaf'] for f in fs)} "
          f"nonleaf={sum(not f['leaf'] for f in fs)}")
