#!/usr/bin/env python3
"""scale.py — multi-module corpus preparation and verdict aggregation for the
differential tester (wave 44 difftest-scale lane).

The harness (run.py) is module-agnostic: it takes --pcode (JSONL),
--meta and --pe. What it needs for a NEW module (DSETUP.dll, Storm.dll, ...)
is

  1. the P-code export as JSONL (one function per line, fields
     name/entry/size/op_count/ops) — export_pcode.py writes whole-document
     JSON, optionally filtered to selected entry addresses;
  2. a meta whose `imports` carry `iat` VAs (image.py patches every IAT slot
     to a unique import sentinel; the old DSETUP smoke meta predates that
     field) — recomputed here from the PE import directory, no Ghidra run.

Subcommands

  prepare  freeze the PE, convert P-code JSON -> JSONL, (re)build the meta
           with import-slot VAs, and print a leaf/ops census:
             python3 tools/recomp/difftest/scale.py prepare \
                 --name dsetup --pe <DSETUP.dll> \
                 --pcode-json build/dsetup_pcode.json \
                 [--meta-json build/dsetup_meta.json] \
                 --out build/glm2-difftest-scale/dsetup

  report   aggregate one or more run.py report.json files into the corpus
           table + verdict totals published in DIFFTEST_SCALE.md:
             python3 tools/recomp/difftest/scale.py report \
                 dsetup=build/glm2-difftest-scale/dsetup/report.json \
                 storm=build/glm2-difftest-scale/storm/report.json

  select   corpus candidates from a census export (export_pcode.py
           --census: per-function facts, no P-code): count non-thunk leaf
           functions bounded by instruction count, spread across the
           binary's entry range — for modules too large to export whole
           (--nonleaf N reserves further slots for non-leaf candidates,
           whose calls the harness stubs identically on both sides;
           --nonleaf-float N extends that to non-leaf FLOAT-hinted
           candidates, verified with run.py --stub callee pins):
             python3 tools/recomp/difftest/scale.py select \
                 --census build/x/census.json --count 24 \
                 --max-insns 200 --out build/x/entries.txt

Corpus categories (mission verdicts): pass -> VERIFIED-IDENTICAL,
pass-prefix -> VERIFIED-PREFIX (budget-bound agreement),
untriaged-liveness -> UNTRIAGED-LIVENESS (a budget-bound prefix whose only
differences are liveness-elided dead flag writes — its own count, never
merged into the verified totals), record-artifact -> RECORD-ARTIFACT (a
budget-bound seed whose lifted flag record is UNSAT for its own operand
images — a proven stale record, not lifted semantics; see
docs/fleet/FLAG_POLICY.md), fail -> DIVERGED,
flags -> DIVERGED-FLAGS, lift-trap -> UNSUPPORTED-OPS (with the trapped
P-code op names), lift-error / compile-error / driver-error / inconclusive
pass through unchanged. Triage facts (first diverging instruction, suspect
ops) are carried into the table so a DIVERGED row names the minimal
differing op sequence the harness reduced it to.

Run selection is run.py's own job (`--funcs leaf:all,nonleaf:8`); this
module only prepares inputs and summarizes results. Python stdlib only.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
import struct
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from pe import PEImage                                          # noqa: E402
from paths import destination                                   # noqa: E402

# verdict -> corpus category
CATEGORY = {
    "pass": "VERIFIED-IDENTICAL",
    "pass-prefix": "VERIFIED-PREFIX",
    "pass-deadflag": "VERIFIED-DEADFLAG",
    "pass-oracle-repleak": "ORACLE-REPLEAK",
    "untriaged-liveness": "UNTRIAGED-LIVENESS",
    "record-artifact": "RECORD-ARTIFACT",
    "fail": "DIVERGED",
    "flags": "DIVERGED-FLAGS",
    "lift-trap": "UNSUPPORTED-OPS",
}


# ---------------------------------------------------------------------------
# PE import directory: (dll, name|ordinal) -> FirstThunk slot VAs
# ---------------------------------------------------------------------------

def _u32(pe: PEImage, rva: int) -> int:
    return struct.unpack("<I", pe.read(rva, 4))[0]


def _cstr(pe: PEImage, rva: int, limit: int = 256) -> str:
    out = bytearray()
    while len(out) < limit:
        b = pe.read(rva + len(out), 1)
        if not b or b == b"\0":
            break
        out += b
    return out.decode("latin-1")


def import_slots(pe: PEImage) -> list[dict]:
    """One record per import slot, in descriptor/bind order:
    {library, name, iat} with `iat` = image_base + FirstThunk RVA + 4*i.
    Names come from the OriginalFirstThunk when present (the IAT of a bound
    image may have been overwritten), the slot address always from
    FirstThunk."""
    dirr = pe.directory(1)
    out: list[dict] = []
    if not dirr:
        return out
    rva = dirr[0]
    while True:
        orig, _ts, _fwd, name_rva, first = (
            _u32(pe, rva + 4 * i) for i in range(5))
        if not orig and not name_rva and not first:
            break
        dll = _cstr(pe, name_rva)
        lookup = orig if orig else first
        names: list[str] = []
        i = 0
        while True:
            v = _u32(pe, lookup + 4 * i)
            if not v:
                break
            if v & 0x80000000:
                names.append(f"Ordinal_{v & 0xFFFF}")
            else:
                names.append(_cstr(pe, v + 2))
            i += 1
        for i, name in enumerate(names):
            out.append({"library": dll, "name": name,
                        "iat": pe.image_base + first + 4 * i})
        rva += 20
    return out


def _in_section(pe: PEImage, rva: int) -> bool:
    return any(s.contains_rva(rva) for s in pe.sections)


# ---------------------------------------------------------------------------
# prepare
# ---------------------------------------------------------------------------

def census(funcs: list[dict]) -> dict:
    """index.py's leaf rule, applied to a whole-document export."""
    leaves, ops_hist = [], Counter()
    for f in funcs:
        ops = f["ops"]
        pcs = {o["pc"] for o in ops}
        names = {o["op"] for o in ops}
        out_branch = any(
            o["op"] in ("BRANCH", "CBRANCH") and o["inputs"]
            and o["inputs"][0]["space"] == "ram"
            and o["inputs"][0]["offset"] not in pcs for o in ops)
        if not ({"CALL", "CALLIND"} & names) and not out_branch:
            leaves.append(int(f["entry"]))
        ops_hist.update(names)
    return {"functions": len(funcs), "leaves": sorted(leaves),
            "ops": sum(len(f["ops"]) for f in funcs),
            "distinct_ops": sorted(ops_hist)}


def cmd_prepare(args: dict) -> int:
    out = destination(args["out"])
    (out / "inputs").mkdir(parents=True, exist_ok=True)
    pe_src = Path(args["pe"])
    pe_dst = out / "inputs" / pe_src.name
    if not pe_dst.exists() or pe_dst.stat().st_size != pe_src.stat().st_size:
        shutil.copyfile(pe_src, pe_dst)
    pe = PEImage.from_file(str(pe_dst))

    # 1. P-code JSON (whole document[s]; --pcode-json repeats to merge
    # batched filtered exports) -> JSONL, one function per line.
    # `jumptables` / `calls` records (per-function, export_pcode.py schema)
    # are carried through: the lifter recovers a BRANCHIND's targets from
    # the function's own record (pcodelift._normalize_jumptables).
    funcs, seen = [], set()
    for pj in args["pcode_json"]:
        doc = json.loads(Path(pj).read_text())
        for f in doc["functions"]:
            e = int(f["entry"])
            if e in seen:
                raise SystemExit(f"{pj}: duplicate function entry {e:#x}")
            seen.add(e)
            funcs.append(f)
    funcs.sort(key=lambda f: int(f["entry"]))
    jsonl = out / f"{args['name']}_pcode.jsonl"
    with open(jsonl, "w", encoding="utf-8") as fh:
        for f in funcs:
            rec = {k: f[k] for k in ("name", "entry", "size", "op_count")
                   if k in f}
            rec["entry"] = int(rec["entry"])
            rec["ops"] = f["ops"]
            for k in ("calls", "jumptables"):
                if f.get(k):
                    rec[k] = f[k]
            fh.write(json.dumps(rec, separators=(",", ":")) + "\n")

    # 2. Meta with import-slot VAs from the PE (Image() sentinel patching).
    slots = import_slots(pe)
    bad = [s for s in slots if not _in_section(pe, s["iat"] - pe.image_base)]
    if bad:
        raise SystemExit(f"{args['name']}: {len(bad)} import slots outside "
                         f"any section, e.g. {bad[0]}")
    meta = {}
    if args.get("meta_json"):
        meta = json.loads(Path(args["meta_json"]).read_text())
    old = {(i["library"].upper(), i["name"]) for i in meta.get("imports", [])}
    new = {(s["library"].upper(), s["name"]) for s in slots}
    if old and old != new:
        only_old = sorted(f"{d}!{n}" for d, n in old - new)[:5]
        only_new = sorted(f"{d}!{n}" for d, n in new - old)[:5]
        print(f"note: meta imports vs PE import directory differ; "
              f"meta-only: {only_old} PE-only: {only_new}")
    meta.update(binary=meta.get("binary", pe_src.name), image_base=pe.image_base,
                imports=slots)
    meta_path = out / f"{args['name']}_meta.json"
    meta_path.write_text(json.dumps(meta, indent=1) + "\n")

    # 3. Provenance + census.
    cen = census(funcs)
    pj_prov = [{"path": p,
                "sha256": hashlib.sha256(Path(p).read_bytes()).hexdigest()}
               for p in args["pcode_json"]]
    prov = {
        "module": args["name"],
        "pe": {"path": str(pe_src), "frozen_copy": str(pe_dst),
               "sha256": hashlib.sha256(pe_dst.read_bytes()).hexdigest()},
        "pcode_json": pj_prov[0] if len(pj_prov) == 1 else {
            "paths": pj_prov,
            "sha256": hashlib.sha256("".join(x["sha256"] for x in pj_prov)
                                     .encode()).hexdigest()},
        "meta_json": {"path": str(meta_path),
                      "sha256": hashlib.sha256(
                          meta_path.read_bytes()).hexdigest()},
        "pcode_jsonl": {"path": str(jsonl),
                        "sha256": hashlib.sha256(
                            jsonl.read_bytes()).hexdigest()},
        "functions": cen["functions"], "leaves": len(cen["leaves"]),
        "ops": cen["ops"], "distinct_ops": cen["distinct_ops"],
        "imports": len(slots),
    }
    (out / "prepare.json").write_text(json.dumps(prov, indent=1) + "\n")
    print(f"prepare: {args['name']} functions={cen['functions']} "
          f"leaves={len(cen['leaves'])} ops={cen['ops']} "
          f"distinct_ops={len(cen['distinct_ops'])} imports={len(slots)}")
    print(f"  pe       {pe_dst}")
    print(f"  pcode    {jsonl}")
    print(f"  meta     {meta_path}")
    print(f"  leaves   {' '.join(f'{e:#x}' for e in cen['leaves'][:8])}"
          + (" ..." if len(cen["leaves"]) > 8 else ""))
    return 0


# ---------------------------------------------------------------------------
# report
# ---------------------------------------------------------------------------

# ---------------------------------------------------------------------------
# select: corpus candidates from a census export (export_pcode.py --census)
# ---------------------------------------------------------------------------

def _band_pick(pool: list[dict], count: int) -> tuple[list[dict], int]:
    """count candidates from `pool`, spread across its entry range: the
    range is banded into `count` equal-width bands and each contributes
    the candidate with the MOST instructions under the bound (op-type
    coverage scales with body size; entry breaks ties); unfilled bands
    return their slots to the biggest still-unpicked candidates.
    Deterministic; returns (picks, bands used)."""
    if not pool or count <= 0:
        return [], 0
    pool = sorted(pool, key=lambda f: f["entry"])
    lo, hi = pool[0]["entry"], pool[-1]["entry"]
    width = max(1, (hi - lo) // count + 1)
    bands: list[list] = [[] for _ in range(count)]
    for f in pool:
        bands[min(count - 1, (f["entry"] - lo) // width)].append(f)
    picked = [max(b, key=lambda f: (f["insns"], -f["entry"]))
              for b in bands if b]
    if len(picked) < count:
        chosen = {f["entry"] for f in picked}
        rest = sorted((f for f in pool if f["entry"] not in chosen),
                      key=lambda f: (-f["insns"], f["entry"]))
        picked += rest[:count - len(picked)]
    return picked, sum(1 for b in bands if b)


def select_candidates(cen: dict, count: int, max_insns: int,
                      allow_float: bool = False,
                      float_count: int = 0,
                      exclude: set[int] | None = None,
                      nonleaf_count: int = 0,
                      nonleaf_float_count: int = 0) -> dict:
    """~count leaf candidates spread across the binary's entry range.

    From a census export: non-thunk functions under the cheap census leaf
    rule, <= max_insns instructions, no float hint (unless allow_float,
    or float_count > 0 reserves that many slots for float-hinted
    candidates — liftable since the float lane's fp80-standalone mode,
    see DIFFTEST_FLOAT.md). Entries in `exclude` (e.g. an earlier
    corpus's selection) never come back. Banding per _band_pick; with
    float_count > 0 the first min(float_count, count) slots go to the
    float-hinted pool (same banding) and the remainder to the non-float
    pool (control rows).

    nonleaf_count > 0 reserves that many further slots for NON-leaf
    census candidates (the harness stubs every call out of the body
    identically on both sides, so isolated non-leaf bodies verify too;
    computed jumps are kept out — a BRANCHIND without a table record
    traps). Non-leaf picks are disjoint from the leaf picks by the census
    leaf rule; `entries` carries both groups sorted by entry.

    nonleaf_float_count > 0 reserves that many further slots for NON-leaf
    FLOAT-hinted candidates (in neither pool above: the leaf strata drop
    the float hint, the non-leaf stratum drops float rows). These need
    address-keyed callee stubs (run.py --stub ADDR=RET) on top of the
    default seeded stubbing when a callee's return steers control flow;
    computed jumps stay out, `--exclude` applies, disjointness from all
    other picks holds.

    Deterministic; returns entries, pool size(s), bands used and the
    rejection counts for the selection rationale.
    """
    exclude = exclude or set()
    fns = cen.get("functions", [])
    eligible = [f for f in fns if not f["thunk"] and f["leaf"]
                and f["insns"] <= max_insns and f["entry"] not in exclude]
    floats = [f for f in eligible if f["float_insn"]]
    rejected = {
        "thunks": sum(1 for f in fns if f["thunk"]),
        "non_leaf": sum(1 for f in fns
                        if not f["thunk"] and not f["leaf"]),
        "over_insns": sum(1 for f in fns if not f["thunk"] and f["leaf"]
                          and f["insns"] > max_insns),
        "float": 0 if (allow_float or float_count) else len(floats),
    }
    excluded = sum(1 for f in fns if f["entry"] in exclude)
    picked: list[dict] = []
    bands_used = 0
    float_picked = 0
    pool_key = len(eligible)
    if float_count > 0:
        fpicks, fbands = _band_pick(floats, min(float_count, count))
        float_picked = len(fpicks)
        chosen = {f["entry"] for f in fpicks}
        base = [f for f in eligible
                if not f["float_insn"] and f["entry"] not in chosen]
        bpicks, bbands = _band_pick(base, max(0, count - len(fpicks)))
        picked = sorted(fpicks + bpicks, key=lambda f: f["entry"])
        bands_used, pool_key = fbands + bbands, len(base)
    else:
        pool = [f for f in eligible if allow_float or not f["float_insn"]]
        pool_key = len(pool)
        if pool and count > 0:
            picked, bands_used = _band_pick(pool, count)
    nonleaf_picked = 0
    if nonleaf_count > 0:
        chosen = {f["entry"] for f in picked}
        nlp = [f for f in fns if not f["thunk"] and not f["leaf"]
               and not f["float_insn"] and not f["computed_jump"]
               and f["insns"] <= max_insns and f["entry"] not in exclude
               and f["entry"] not in chosen]
        npicks, nbands = _band_pick(nlp, min(nonleaf_count, len(nlp)))
        picked += npicks
        bands_used += nbands
        nonleaf_picked = len(npicks)
    nonleaf_float_picked = 0
    if nonleaf_float_count > 0:
        chosen = {f["entry"] for f in picked}
        nlfp = [f for f in fns if not f["thunk"] and not f["leaf"]
                and f["float_insn"] and not f["computed_jump"]
                and f["insns"] <= max_insns and f["entry"] not in exclude
                and f["entry"] not in chosen]
        nfpicks, nfbands = _band_pick(nlfp,
                                      min(nonleaf_float_count, len(nlfp)))
        picked += nfpicks
        bands_used += nfbands
        nonleaf_float_picked = len(nfpicks)
    picked.sort(key=lambda f: f["entry"])
    return {"entries": [f["entry"] for f in picked], "pool": pool_key,
            "float_pool": len(floats), "float_picked": float_picked,
            "nonleaf_picked": nonleaf_picked,
            "nonleaf_float_pool": sum(1 for f in fns if not f["thunk"]
                                      and not f["leaf"] and f["float_insn"]
                                      and not f["computed_jump"]
                                      and f["insns"] <= max_insns),
            "nonleaf_float_picked": nonleaf_float_picked,
            "excluded": excluded,
            "bands": bands_used, "rejected": rejected}


def cmd_select(args: dict) -> int:
    cen = json.loads(Path(args["census"]).read_text())
    excl: set[int] = set()
    if args["exclude"]:
        for path in args["exclude"]:
            excl.update(int(x, 16) for x in
                        Path(path).read_text().split())
    sel = select_candidates(cen, args["count"], args["max_insns"],
                            args["allow_float"], args["float_count"], excl,
                            args["nonleaf"], args["nonleaf_float"])
    lines = [f"{e:#08x}" for e in sel["entries"]]
    if args["out"]:
        out = destination(args["out"])
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text("\n".join(lines) + "\n")
        print(f"select: {len(lines)} entries -> {out}")
    elif lines:
        print("\n".join(lines))
    r = sel["rejected"]
    reserved = (f"; float-reserved {sel['float_picked']} of "
                f"{sel['float_pool']} float-hinted leaves"
                if args["float_count"] else "")
    nonleaf = (f"; nonleaf-reserved {sel['nonleaf_picked']} "
               f"(stubbed calls, no computed jumps)"
               if args["nonleaf"] else "")
    nonleaf_float = (f"; nonleaf-float-reserved {sel['nonleaf_float_picked']} "
                     f"of {sel['nonleaf_float_pool']} (stubbed calls + "
                     f"float hint, pin callees with run.py --stub)"
                     if args["nonleaf_float"] else "")
    print(f"  pool: {sel['pool']} qualifying leaves (non-thunk census leaf, "
          f"<= {args['max_insns']} insns"
          + ("" if args["allow_float"] else ", no float hint")
          + f"); bands used {sel['bands']}/{args['count']}"
          + reserved + nonleaf + nonleaf_float + ")")
    print(f"  rejected: {r['thunks']} thunks, {r['non_leaf']} non-leaf, "
          f"{r['over_insns']} over the insn bound, "
          f"{r['float']} float-hinted, {sel['excluded']} already in corpora")
    return 0


def trapped_ops(r: dict) -> str:
    lift = r.get("lift") or {}
    ops: list[str] = []
    for k in (lift.get("static_traps") or {}):
        ops.append(k)                       # "0xADDR:OP" keeps the site
    for k in (lift.get("trapped_opcodes") or {}):
        ops.append(k)
    return ",".join(ops[:6])


def notes(r: dict) -> str:
    parts = []
    if r["verdict"] in ("lift-error", "compile-error", "driver-error"):
        parts.append((r.get("error") or "").splitlines()[0][:90])
    if r["verdict"] == "lift-trap":
        parts.append((r.get("first") or "").split(" @ ")[0][:90])
    if r["verdict"] == "untriaged-liveness":
        # run.py records no function-level triage for this verdict; the
        # seed "why" names the elided flag images
        why = next((v.get("why", "") for v in (r.get("seeds") or {}).values()
                    if v.get("outcome") == "untriaged-liveness"), "")
        m = re.search(r"except the ([A-Z/]+) images", why)
        parts.append("liveness-elided dead flag writes"
                     + (f" ({m.group(1)})" if m else ""))
    if r["verdict"] == "pass-deadflag":
        # verified under the dead-flag comparator policy: the witness (a
        # triage "deadflag" datum, or the seed "why") names the images
        m = re.search(r"except the ([A-Z/]+) images",
                      next((v.get("why", "") for v in
                            (r.get("seeds") or {}).values()
                            if v.get("outcome") == "pass-deadflag"), ""))
        parts.append("dead-flag images treated as identical (witnessed "
                     "elision" + (f": {m.group(1)})" if m else ")"))
    tri = r.get("triage") or {}
    if tri.get("pc") is not None:
        mn = tri.get("mnemonic") or "?"
        sus = ",".join(tri.get("ops", {}).get("suspect_ops", []) or [])
        parts.append(f"first divergence @ {tri['pc']:#x} ({mn})"
                     + (f" [{sus}]" if sus else ""))
    if r.get("dt") and r["dt"] != "untriaged":
        parts.append(f"root cause {r['dt']}")
    return "; ".join(parts)


def cmd_report(args: dict) -> int:
    rows, totals = [], Counter()
    per_module: dict[str, dict] = {}
    for spec in args["report"]:
        module, _, path = spec.partition("=")
        path = path or module
        module = module.partition("=")[0] if "=" in spec else Path(path).parent.name
        doc = json.loads(Path(path).read_text())
        spec_rows = []
        for r in doc["functions"]:
            cat = CATEGORY.get(r["verdict"], r["verdict"].upper())
            totals[cat] += 1
            totals["TOTAL"] += 1
            row = {
                "module": module, "entry": r["entry"], "name": r["name"],
                "size": r.get("size", 0), "ops": r.get("ops", 0),
                "leaf": r["group"] in ("leaf",),
                "coverage": r.get("coverage"),
                "verdict": r["verdict"], "category": cat,
                "seeds": {k: v["outcome"]
                          for k, v in (r.get("seeds") or {}).items()},
                "note": notes(r),
                "trapped_ops": trapped_ops(r) if cat == "UNSUPPORTED-OPS" else "",
            }
            if row["trapped_ops"]:
                row["note"] = (row["note"] + "; " if row["note"] else "") \
                    + f"unsupported: {row['trapped_ops']}"
            rows.append(row)
            spec_rows.append(row)
        inputs = (doc.get("meta") or {}).get("inputs") or {}
        m = per_module.setdefault(module, {"functions": 0, "categories": {},
                                           "_cov": (0.0, 0)})
        m["functions"] += len(spec_rows)
        merged = Counter(m["categories"])
        merged.update(x["category"] for x in spec_rows)
        m["categories"] = dict(merged)
        n_pass = sum(1 for x in spec_rows if x["verdict"] == "pass")
        cov = sum(x["coverage"] or 0 for x in spec_rows
                  if x["verdict"] == "pass")
        m["_cov"] = (m["_cov"][0] + cov, m["_cov"][1] + n_pass)
        m["mean_coverage_pass"] = m["_cov"][0] / max(1, m["_cov"][1])
        m["pcode_sha256"] = (inputs.get("pcode") or {}).get("sha256")
        m["pe_sha256"] = (inputs.get("pe") or {}).get("sha256")
    rows.sort(key=lambda x: (x["module"], x["entry"]))

    lines = []
    order = ["VERIFIED-IDENTICAL", "VERIFIED-PREFIX", "VERIFIED-DEADFLAG",
             "UNTRIAGED-LIVENESS", "RECORD-ARTIFACT", "DIVERGED",
             "DIVERGED-FLAGS", "UNSUPPORTED-OPS", "INCONCLUSIVE",
             "LIFT-ERROR", "COMPILE-ERROR", "DRIVER-ERROR"]
    hdr = [k for k in order if totals.get(k)] + ["TOTAL"]
    lines.append("| module | " + " | ".join(hdr) + " |")
    lines.append("|---|" + "---|" * len(hdr))
    for module in sorted(per_module):
        c = per_module[module]["categories"]
        cells = [str(c.get(k, 0)) if k != "TOTAL"
                 else str(per_module[module]["functions"]) for k in hdr]
        lines.append(f"| {module} | " + " | ".join(cells) + " |")
    lines.append(f"| **total** | " + " | ".join(f"**{totals.get(k, 0)}**"
                                                for k in hdr) + " |")
    lines.append("")
    lines.append("| module | function | entry | size B | ops | leaf | "
                 "verdict | category | cov | notes |")
    lines.append("|---|---|---|---|---|---|---|---|---|---|")
    for x in rows:
        cov = f"{100 * x['coverage']:.0f}%" if x["coverage"] is not None else "-"
        lines.append(
            f"| {x['module']} | {x['name']} | `{x['entry']:#010x}` "
            f"| {x['size']} | {x['ops']} | {'yes' if x['leaf'] else 'no'} "
            f"| {x['verdict']} | {x['category']} | {cov} "
            f"| {x['note']} |")
    text = "\n".join(lines) + "\n"
    if args["md"]:
        md = destination(args["md"])
        md.parent.mkdir(parents=True, exist_ok=True)
        md.write_text(text)
        print(f"report: {md}")
    print(text)
    print("per-module:")
    for module, m in sorted(per_module.items()):
        cov = 100 * m["mean_coverage_pass"]
        print(f"  {module}: {m['functions']} functions, "
              f"mean pass coverage {cov:.1f}%")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("prepare", help="freeze inputs, JSON->JSONL, meta iat")
    p.add_argument("--name", required=True, help="module label (dsetup, storm)")
    p.add_argument("--pe", required=True, help="module PE (original location)")
    p.add_argument("--pcode-json", required=True, action="append",
                   help="export_pcode.py whole-document JSON (repeat to "
                        "merge batched filtered exports)")
    p.add_argument("--meta-json", help="Ghidra export_meta.py JSON (imports "
                                       "are recomputed from the PE)")
    p.add_argument("--out", required=True, help="output dir (under build/)")
    p.set_defaults(fn=lambda a: cmd_prepare(vars(a)))
    p = sub.add_parser("select", help="corpus candidates from a census "
                                      "export (export_pcode.py --census)")
    p.add_argument("--census", required=True,
                   help="export_pcode.py --census JSON")
    p.add_argument("--count", type=int, default=24,
                   help="target corpus size (default: %(default)s)")
    p.add_argument("--max-insns", type=int, default=200,
                   help="instruction-count bound (default: %(default)s)")
    p.add_argument("--allow-float", action="store_true",
                   help="keep float-hinted candidates (default: drop them)")
    p.add_argument("--float-count", type=int, default=0, metavar="N",
                   help="reserve N slots for float-hinted candidates "
                        "(fp80-liftable; the rest come from the non-float "
                        "pool as control rows)")
    p.add_argument("--nonleaf", type=int, default=0, metavar="N",
                   help="reserve N further slots for NON-leaf census "
                        "candidates (the harness stubs every call out of "
                        "the body identically on both sides; computed "
                        "jumps and float hints stay out)")
    p.add_argument("--nonleaf-float", type=int, default=0, metavar="N",
                   help="reserve N further slots for NON-leaf FLOAT-hinted "
                        "candidates (in no other pool; verify with "
                        "run.py --stub ADDR=RET pins on their callees; "
                        "computed jumps stay out)")
    p.add_argument("--exclude", action="append", default=[],
                   help="file(s) with hex entries to skip (repeatable; "
                        "keeps a new corpus disjoint from earlier ones)")
    p.add_argument("--out", help="write one hex entry per line here")
    p.set_defaults(fn=lambda a: cmd_select(vars(a)))
    p = sub.add_parser("report", help="aggregate report.json files")
    p.add_argument("report", nargs="+", metavar="MODULE=REPORT.json")
    p.add_argument("--md", help="also write the markdown fragment here")
    p.set_defaults(fn=lambda a: cmd_report(vars(a)))
    args = ap.parse_args(argv)
    return args.fn(args)


if __name__ == "__main__":
    raise SystemExit(main())
