#!/usr/bin/env python3
"""
bin_struct_map.py — per-table struct maps for the excel .txt -> .bin lane
(wave 44 glm2-txt-bin-structs).

Joins the txt census (build/glm2-txt-census/run-001/census.json, per-column
value classes) with the revert probe's named .bin members (probe.json), then:

  1. derives a proposed C field map per table from the column classes
       int -> s32, float -> f32, flag -> u8 (bitfield), string -> u32
       (string-pool offset), empty -> u32 (reserved / padding candidate);
     predicts a record size and its ceil-to-4 alignment;
  2. extracts the real 1.14b .bin payloads budget-capped from the staged
     patch MPQ (tools/mpq.py, read-only) or reads a pre-staged bins dir;
  3. validates per table:
       - count axis:  .bin u16[0] vs census data_rows (exact / rows-1 drop);
       - size axis:   predicted record size vs the record size DERIVED from
         the payload ((filesize-4)/count when the body divides exactly).
         The 1.14b bins do NOT carry the classic "u16 record length / 4"
         field — u16[1] is 0 in every observed member — so the derived
         size stands in for the header field (formats.md §7 correction);
  4. fits the best uniform per-class byte-cost model over the derived
     sizes, quantifying how far class priors alone can explain the exe's
     internal (column-subsetting, per-column-width) schema.

Outputs (gitignored, unique dir per run): struct_map.json (per-column
field maps + verdicts), struct_map.md, bins/*.bin.

Python stdlib only. Read-only over priv/**, build/glm2-asset-sweep/**,
build/glm2-txt-census/**, build/glm2-revert-probe/**.

Run:
    python3 tools/bin_struct_map.py --out-dir build/glm2-txt-bin/run-001
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import struct
import sys
import time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

import mpq  # noqa: E402  (clean-room MPQ reader, read-only use)

CENSUS_JSON = os.path.join(
    REPO, "build", "glm2-txt-census", "run-001", "census.json")
PROBE_JSON = os.path.join(
    REPO, "build", "glm2-revert-probe", "run-001", "probe.json")
PATCH_MPQ = os.path.join(
    REPO, "build", "glm2-asset-sweep", "mpq", "patch_d2_114b.mpq")

# Brief's class -> C type map.  Sizes are the PRIOR byte costs used for
# the predicted record size; the exe's internal schema is ground truth.
CLASS_MAP = {
    "int":    {"c_type": "s32", "size": 4, "note": "signed 32-bit prior"},
    "float":  {"c_type": "f32", "size": 4, "note": "the single float column"},
    "flag":   {"c_type": "u8",  "size": 1, "note": "bitfield prior"},
    "string": {"c_type": "u32", "size": 4,
               "note": "string-pool offset prior (observed u32 AND u16 pools)"},
    "empty":  {"c_type": "u32", "size": 4,
               "note": "padding candidate: all-empty column, exe space unknown"},
}
UNKNOWN_CLASS = {"c_type": "?", "size": 0, "note": "unknown class, excluded"}


def log(msg: str) -> None:
    print(f"[bin_struct_map] {msg}", flush=True)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


class Budget:
    """Wall-clock + extracted-bytes cap (mission budget: <=10 min sweep)."""

    def __init__(self, wall_seconds: float, max_extract_bytes: int):
        self.start = time.monotonic()
        self.wall_seconds = wall_seconds
        self.extracted = 0
        self.max_extract_bytes = max_extract_bytes

    def wall_hit(self) -> bool:
        return (time.monotonic() - self.start) >= self.wall_seconds

    def bytes_hit(self, extra: int = 0) -> bool:
        return self.extracted + extra > self.max_extract_bytes


# ---------------------------------------------------------------------------
# Map derivation (pure; unit-tested on synthetic census facts)
# ---------------------------------------------------------------------------

def derive_field_map(columns: list) -> list:
    """Per-column field entries: name, class, prior C type, prior size."""
    fields = []
    for col in columns:
        spec = CLASS_MAP.get(col.get("class"), None)
        if spec is None:
            spec = UNKNOWN_CLASS
        fields.append({
            "column": col.get("name", ""),
            "class": col.get("class"),
            "c_type": spec["c_type"],
            "prior_size": spec["size"],
            "note": spec["note"],
        })
    return fields


def predict_record_size(fields: list) -> dict:
    """Sum of prior field sizes + the ceil-to-4 record alignment."""
    total = sum(f["prior_size"] for f in fields)
    unknown = [f["column"] for f in fields if f["c_type"] == "?"]
    return {
        "predicted_size": total,
        "predicted_aligned": int(4 * math.ceil(total / 4)) if total else 0,
        "unknown_columns": unknown,
    }


# ---------------------------------------------------------------------------
# .bin parsing + validation (pure; unit-tested on synthetic bytes)
# ---------------------------------------------------------------------------

def parse_bin(data: bytes) -> dict:
    """Header u16 record count, u16 word2 (the classic 'record length / 4'
    slot -- observed 0 in every 1.14b member), body, derived record size."""
    if len(data) < 4:
        return {"count": None, "word2": None, "body": None,
                "derived_record_size": None, "divisible": False,
                "truncated": True}
    count, word2 = struct.unpack_from("<HH", data, 0)
    body = len(data) - 4
    derived = None
    divisible = count > 0 and body % count == 0
    if divisible:
        derived = body // count
    return {"count": count, "word2": word2, "body": body,
            "derived_record_size": derived, "divisible": divisible,
            "truncated": False}


def count_verdict(count, data_rows: int) -> str:
    if count is None:
        return "no-bin"
    if count == data_rows:
        return "exact"
    if count == data_rows - 1:
        return "rows-1 (one compiled-out row)"
    return "mismatch"


def sniff_shape(payload: bytes, derived) -> str:
    """Qualitative record-shape observation (evidence for the future
    D2Common lane; never a size model).  'u16-index' marks tables whose
    every record is exactly its own row number -- the exe compiled the
    whole table to a single u16.  'ascii-inline' marks records made only
    of printable ASCII (e.g. char[4] code columns)."""
    if payload is None or not derived:
        return ""
    body = payload[4:]
    if derived == 2 and len(body) % 2 == 0:
        recs = [struct.unpack_from("<H", body, i)[0]
                for i in range(0, len(body), 2)]
        if recs and recs == list(range(len(recs))):
            return "u16-index"
    if all(0x20 <= b <= 0x7E for b in body):
        return "ascii-inline"
    return ""


def size_verdict(predicted_aligned, derived) -> str:
    if predicted_aligned is None or derived is None:
        return "underivable"
    if predicted_aligned == derived:
        return "match"
    return f"mismatch (predicted {predicted_aligned}, derived {derived})"


# ---------------------------------------------------------------------------
# Calibration: best uniform per-class byte-cost model over derived sizes
# ---------------------------------------------------------------------------

def fit_class_cost_model(rows: list, max_cost: int = 8) -> dict:
    """Grid-search per-class byte costs (0..max_cost) maximizing the number
    of tables whose predicted size equals the DERIVED record size.  Rows
    are dicts with class counts {'int','flag','string','empty'} plus
    'derived'.  Ties break toward the smaller total cost."""
    classes = ("int", "flag", "string", "empty")
    usable = [r for r in rows if r.get("derived") is not None]
    best = None
    for a in range(max_cost + 1):
      for f in range(max_cost + 1):
        for s in range(max_cost + 1):
          for e in range(max_cost + 1):
            hits = sum(
                1 for r in usable
                if a * r["int"] + f * r["flag"] + s * r["string"]
                + e * r["empty"] == r["derived"])
            cand = {"matches": hits, "int": a, "flag": f,
                    "string": s, "empty": e, "cost_total": a + f + s + e}
            if (best is None or cand["matches"] > best["matches"]
                    or (cand["matches"] == best["matches"]
                        and cand["cost_total"] < best["cost_total"])):
                best = cand
    best["tables"] = len(usable)
    return best


# ---------------------------------------------------------------------------
# Join + validation over census x probe
# ---------------------------------------------------------------------------

def join_tables(census_facts: list, probe_blocks: list) -> dict:
    """Match census .txt tables to probe-named .bin members by stem."""
    txt_by_stem = {}
    for fact in census_facts:
        name = fact["name"].split("\\")[-1]
        if name.lower().endswith(".txt"):
            txt_by_stem[name[:-4].lower()] = fact
    bins = {}
    for block in probe_blocks:
        for name in block.get("names", []):
            if name.lower().endswith(".bin"):
                bins[name.split("\\")[-1][:-4].lower()] = {
                    "name": name, "block": block.get("block"),
                    "size": block.get("size"),
                }
    joined, bins_no_census = [], []
    for stem, meta in sorted(bins.items()):
        if stem in txt_by_stem:
            joined.append((txt_by_stem[stem], meta))
        else:
            bins_no_census.append(meta)
    txt_no_bin = [f for s, f in sorted(txt_by_stem.items()) if s not in bins]
    return {"joined": joined, "bins_no_census": bins_no_census,
            "txt_no_bin": txt_no_bin}


def load_bins(bins_dir: str, names: list) -> dict:
    """Read <bins_dir>/<stem>.bin payloads; missing files are skipped."""
    out = {}
    for stem in names:
        path = os.path.join(bins_dir, f"{stem}.bin")
        if os.path.isfile(path):
            with open(path, "rb") as fh:
                out[stem] = fh.read()
    return out


def extract_bins(archive_path: str, wanted: dict, bins_dir: str,
                 budget: Budget) -> dict:
    """Extract the named .bin members from the staged 1.14b patch MPQ
    (budget-capped).  `wanted` maps lowercase member name -> stem."""
    out = {}
    with open(archive_path, "rb") as fh:
        arc = mpq.MpqArchive(fh, archive_path)
        for low, stem in sorted(wanted.items()):
            if budget.wall_hit() or budget.bytes_hit():
                log(f"budget hit after {len(out)} bins "
                    f"({budget.extracted:,} B extracted)")
                break
            entry = arc.find_hash(low)
            if entry is None or entry.block_index >= len(arc.blocks):
                continue
            data = arc.read_block(arc.blocks[entry.block_index], low)
            budget.extracted += len(data)
            out[stem] = data
            with open(os.path.join(bins_dir, f"{stem}.bin"), "wb") as fh:
                fh.write(data)
    return out


def analyze(census_facts: list, probe_blocks: list, payloads: dict) -> dict:
    """Full join + per-table verdicts + calibration fit."""
    join = join_tables(census_facts, probe_blocks)
    tables = []
    fit_rows = []
    for fact, meta in join["joined"]:
        stem = fact["name"].split("\\")[-1][:-4].lower()
        fields = derive_field_map(fact.get("columns", []))
        pred = predict_record_size(fields)
        classes = {"int": 0, "flag": 0, "string": 0, "empty": 0}
        for f in fields:
            if f["class"] in classes:
                classes[f["class"]] += 1
        row = {
            "table": fact["name"].split("\\")[-1],
            "bin": meta["name"],
            "columns": len(fields),
            "fields": fields,
            "classes": classes,
            "data_rows": fact.get("data_rows"),
            "predicted_size": pred["predicted_size"],
            "predicted_aligned": pred["predicted_aligned"],
            "unknown_columns": pred["unknown_columns"],
        }
        payload = payloads.get(stem)
        if payload is None:
            row.update({"bin_size": None, "count": None, "word2": None,
                        "derived_record_size": None,
                        "count_verdict": "no-bin",
                        "size_verdict": "no-bin",
                        "shape": "",
                        "extract_skipped": True})
        else:
            hdr = parse_bin(payload)
            row.update({
                "bin_size": len(payload),
                "bin_sha256": sha256_bytes(payload),
                "count": hdr["count"],
                "word2": hdr["word2"],
                "divisible": hdr["divisible"],
                "derived_record_size": hdr["derived_record_size"],
                "count_verdict": count_verdict(
                    hdr["count"], fact.get("data_rows") or 0),
                "size_verdict": size_verdict(
                    pred["predicted_aligned"], hdr["derived_record_size"]),
                "shape": sniff_shape(payload, hdr["derived_record_size"]),
            })
            fit_rows.append(dict(classes, derived=hdr["derived_record_size"]))
        tables.append(row)
    fit = fit_class_cost_model(fit_rows)
    return {"join": join, "tables": tables, "fit": fit}


# ---------------------------------------------------------------------------
# Reports
# ---------------------------------------------------------------------------

def headline(result: dict) -> str:
    tables = result["tables"]
    real = [t for t in tables if t.get("count") is not None]
    exact = sum(1 for t in real if t["count_verdict"] == "exact")
    drop = sum(1 for t in real if t["count_verdict"].startswith("rows-1"))
    div = sum(1 for t in real if t.get("divisible"))
    match = sum(1 for t in real if t["size_verdict"] == "match")
    fit = result["fit"]
    return (f"JOINED {len(tables)}/{len(tables) + len(result['join']['bins_no_census'])} "
            f"named .bins · payloads {len(real)}/{len(tables)} · count exact "
            f"{exact} + rows-1 {drop} · body÷count divisible {div}/{len(real)} "
            f"· word-model size match {match}/{len(real)} · best class-cost "
            f"fit {fit['matches']}/{fit['tables']} "
            f"(int={fit['int']} flag={fit['flag']} string={fit['string']} "
            f"empty={fit['empty']} B)")


def build_report(result: dict, headline_str: str) -> str:
    lines = [
        "# BIN_STRUCT_MAP — census class maps vs real 1.14b .bin payloads",
        "",
        f"HEADLINE: {headline_str}",
        "",
        "| table | cols i/f/s/e | rows | count | bin B | derived rec B | pred aligned | count verdict | size verdict | shape |",
        "|---|---|---:|---:|---:|---:|---:|---|---|---|",
    ]
    for t in result["tables"]:
        c = t["classes"]
        lines.append(
            f"| {t['table']} | {c['int']}/{c['flag']}/{c['string']}/{c['empty']} "
            f"| {t['data_rows']} | {t.get('count')} "
            f"| {t.get('bin_size')} | {t.get('derived_record_size')} "
            f"| {t['predicted_aligned']} | {t['count_verdict']} "
            f"| {t['size_verdict']} | {t.get('shape', '')} |")
    bins_nc = result["join"]["bins_no_census"]
    if bins_nc:
        lines += ["", "Named .bins with NO census .txt join "
                  "(no same-stem table in the 62):"]
        lines += [f"- {b['name']} (block {b.get('block')}, {b.get('size')} B)"
                  for b in bins_nc]
    lines += ["", f"Best uniform class-cost fit: {result['fit']}"]
    return "\n".join(lines) + "\n"


def write_reports(out_dir: str, result: dict, headline_str: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    payload = {
        "headline": headline_str,
        "class_map": CLASS_MAP,
        "fit": result["fit"],
        "join": {
            "bins_no_census": result["join"]["bins_no_census"],
            "txt_no_bin": [f["name"] for f in result["join"]["txt_no_bin"]],
        },
        "tables": result["tables"],
    }
    with open(os.path.join(out_dir, "struct_map.json"), "w") as fh:
        json.dump(payload, fh, indent=1)
    with open(os.path.join(out_dir, "struct_map.md"), "w") as fh:
        fh.write(build_report(result, headline_str))


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--out-dir", required=True,
                    help="output dir (use a unique dir per run)")
    ap.add_argument("--census-json", default=CENSUS_JSON)
    ap.add_argument("--probe-json", default=PROBE_JSON)
    ap.add_argument("--patch-mpq", default=PATCH_MPQ,
                    help="staged 1.14b patch MPQ holding the .bin members")
    ap.add_argument("--bins-dir", default=None,
                    help="read <stem>.bin payloads from this dir instead "
                         "of extracting from the MPQ")
    ap.add_argument("--budget-seconds", type=float, default=600.0,
                    help="extraction wall budget (mission: <=600 s)")
    ap.add_argument("--max-extract-bytes", type=int, default=8 * 1024 * 1024)
    args = ap.parse_args(argv)

    with open(args.census_json) as fh:
        census = json.load(fh)
    with open(args.probe_json) as fh:
        probe = json.load(fh)
    facts = census["facts"]
    blocks = probe["blocks"]

    join = join_tables(facts, blocks)
    log(f"join: {len(join['joined'])} census-joined .bins, "
        f"{len(join['bins_no_census'])} bins without census txt, "
        f"{len(join['txt_no_bin'])} txt without bin")

    os.makedirs(args.out_dir, exist_ok=True)
    bins_dir = args.bins_dir or os.path.join(args.out_dir, "bins")
    if not args.bins_dir:
        os.makedirs(bins_dir, exist_ok=True)
    wanted = {meta["name"].lower(): meta["name"].split("\\")[-1][:-4].lower()
              for _, meta in join["joined"]}
    if args.bins_dir:
        payloads = load_bins(bins_dir, sorted(wanted.values()))
        log(f"loaded {len(payloads)} payloads from {bins_dir}")
    else:
        if not os.path.isfile(args.patch_mpq):
            raise SystemExit(
                f"staged 1.14b patch MPQ not found: {args.patch_mpq} "
                f"(run tools/revert_probe.py or pass --bins-dir)")
        budget = Budget(args.budget_seconds, args.max_extract_bytes)
        payloads = extract_bins(args.patch_mpq, wanted, bins_dir, budget)
        log(f"extracted {len(payloads)} bins "
            f"({budget.extracted:,} B, budget "
            f"{args.max_extract_bytes:,} B / {args.budget_seconds:.0f} s)")

    result = analyze(facts, blocks, payloads)
    head = headline(result)
    log(f"HEADLINE: {head}")
    write_reports(args.out_dir, result, head)
    log(f"wrote {args.out_dir}/struct_map.{{json,md}} "
        f"({len(result['tables'])} tables)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
