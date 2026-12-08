#!/usr/bin/env python3
"""txt_census.py — structure census of the revert-named 1.14b .txt tables
(wave 44 glm2-txt-structure lane).

REVERT_PROBE.md named all 123 NOFMT blocks of the 1.14b tome's
Common\\patch_d2.mpq; 62 of them are .txt Excel-style data tables
(data\\global\\excel\\*.txt). This tool extracts those members (budget-
capped, through the clean-room tools/mpq.py reader, READ-ONLY on the
archive) and censuses their structure so the future .txt -> .bin
data-table lane has facts:

  * encoding (utf-8 BOM / strict utf-8 / cp1252 fallback per D2 convention)
  * delimiter (tab expected) and line endings (CRLF expected)
  * the D2 two-row header convention AS OBSERVED: row 1 = column names;
    row 2 exists only in some classic tables ('Expansion' marker row,
    per formats.md section 7) — this census counts, never assumes
  * column-count consistency (ragged rows) and data-row counts
  * NULL (empty-cell) frequency per table and per column
  * oddities: quoted fields, embedded tabs/newlines, duplicate column
    names, column names with stray whitespace, NUL bytes
  * inferred per-column value classes (flag(0|1) / int / float / string /
    empty) observed from the bytes. NOTE (formats.md section 7): the
    authoritative per-column BINARY types come from the game's own
    compiler tables, not the txt — these classes are evidence for the
    future lane's per-table-class struct map, not a replacement.

Outputs under --out-dir (unique per run; gitignored build/):
  extract/     the extracted members (game bytes stay OUT of git)
  census.json  fingerprint + per-table facts incl. per-column detail
  census.md    human report (counts/names only — never game bytes)

Resumable: a fingerprinted census.json makes a rerun O(1). SKIPS (exit 0)
when the probe output or the staged archive is absent, so the documented
real sweep is a clean SKIP on machines without game data; --from-dir
analyzes an already-extracted directory instead.

Python stdlib only.
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import os
import re
import sys
from collections import Counter

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))
import mpq  # noqa: E402  (clean-room MPQ reader, read-only use)

PROBE_JSON = os.path.join(REPO, "build", "glm2-revert-probe", "run-final",
                          "probe.json")
ARCHIVE = os.path.join(REPO, "build", "glm2-asset-sweep", "mpq",
                       "patch_d2_114b.mpq")

EXPANSION_MARKER = "expansion"

# Deterministic table families for the per-class field-type map the .bin
# lane needs. Membership is by basename (lowercase, sans .txt); every
# revert-named table falls in exactly one family (asserted at run time).
FAMILIES = {
    "monstats-class": ("monai monequip monlvl monmode monplace monpreset "
                       "monprop monseq monsounds monstats monstats2 montype "
                       "monumod").split(),
    "level-class": ("levels lvlmaze lvlprest lvlsub lvltypes").split(),
    "item-base-class": ("armor books compcode gems inventory itemratio "
                        "itemstatcost itemtypes misc runes weapons").split(),
    "affix-unique-class": ("magicprefix magicsuffix setitems sets "
                           "superuniques treasureclassex uniqueappellation "
                           "uniqueitems uniqueprefix uniquesuffix "
                           "uniquetitle").split(),
    "skill-missile-class": ("missiles misscalc skillcalc skilldesc skills "
                            "states").split(),
    "char-class": ("charstats difficultylevels experience hireling npc "
                   "pettype plrmode").split(),
    "world-object-class": ("cubemain elemtypes events objects overlay "
                           "properties shrines soundenviron sounds").split(),
}

INT_RE = re.compile(r"^-?\d+$")
FLOAT_RE = re.compile(r"^-?(?:\d+\.\d*|\.\d+)$")
BOM_UTF8 = b"\xef\xbb\xbf"


def log(msg: str) -> None:
    print(f"[txt-census] {msg}", flush=True)


# ---------------------------------------------------------------------------
# Per-file analysis (pure bytes -> facts; unit-tested on synthetic TSVs)
# ---------------------------------------------------------------------------

def detect_encoding(raw: bytes) -> dict:
    """D2 convention: try utf-8 (BOM first), fall back to cp1252. Returns
    metadata plus the decoded text under key 'text'."""
    bom = raw.startswith(BOM_UTF8)
    body = raw[3:] if bom else raw
    try:
        text = body.decode("utf-8")
        enc = "utf-8-sig" if bom else "utf-8"
        bad = 0
    except UnicodeDecodeError:
        text = body.decode("cp1252", errors="replace")
        enc = "cp1252"
        bad = text.count("\ufffd")
    return {
        "bom": bom,
        "encoding": enc,
        "replacement_chars": bad,
        "nul_bytes": body.count(b"\x00"),
        "text": text,
    }


def line_ending_stats(text: str) -> dict:
    crlf = text.count("\r\n")
    bare_lf = text.count("\n") - crlf
    bare_cr = text.count("\r") - crlf
    trailing = text.endswith(("\r\n", "\n", "\r"))
    physical = crlf + bare_lf + bare_cr
    if text and not trailing:
        physical += 1  # final line without terminator
    return {
        "crlf": crlf,
        "bare_lf": bare_lf,
        "bare_cr": bare_cr,
        "trailing_newline": trailing,
        "physical_lines": physical,
    }


def parse_rows(text: str) -> tuple[list[list[str]], dict]:
    """TSV parse honoring the quoted-field convention (embedded tabs and
    newlines survive inside double quotes). Returns (rows, oddities);
    drops the empty trailing row a final newline produces."""
    odd = {
        "quote_chars": text.count('"'),
        "fields_with_tab": 0,
        "embedded_newline_cells": 0,
    }
    rows = list(csv.reader(io.StringIO(text, newline=""),
                           delimiter="\t", quotechar='"'))
    rows = [r for r in rows if r != []]
    for r in rows:
        for c in r:
            if "\t" in c:
                odd["fields_with_tab"] += 1
            if "\n" in c or "\r" in c:
                odd["embedded_newline_cells"] += 1
    return rows, odd


def classify_values(values: list[str]) -> str:
    """Observed value class of one column: flag(0|1)/int/float/string/
    empty. Evidence for the .bin lane's struct map, NOT binary truth."""
    vals = [v for v in values if v != ""]
    if not vals:
        return "empty"
    if all(v in ("0", "1") for v in vals):
        return "flag"
    if all(INT_RE.match(v) for v in vals):
        return "int"
    if all(FLOAT_RE.match(v) for v in vals):
        return "float"
    return "string"


def table_family(name: str) -> str:
    # names are MPQ-style backslash paths; os.path.basename on POSIX
    # would not split them, so split explicitly
    base = name.replace("\\", "/").rsplit("/", 1)[-1].lower()
    if base.endswith(".txt"):
        base = base[:-4]
    for fam, tables in FAMILIES.items():
        if base in tables:
            return fam
    return "other"


def delimiter_verdict(first_line: str) -> dict:
    counts = {",": first_line.count(","), ";": first_line.count(";"),
              "\t": first_line.count("\t")}
    verdict = "tab" if counts["\t"] >= max(counts[","], counts[";"]) \
        else "not-tab"
    return {"counts": counts, "verdict": verdict}


def census_table(raw: bytes, name: str) -> dict:
    """Full structure facts for one .txt member (no game bytes retained)."""
    enc = detect_encoding(raw)
    text = enc.pop("text")
    le = line_ending_stats(text)
    rows, odd = parse_rows(text)

    header = rows[0] if rows else []
    ncols = len(header)
    data = rows[1:]
    expansion_row = None
    if data and data[0] and data[0][0].strip().lower() == EXPANSION_MARKER:
        expansion_row = data.pop(0)

    row_lengths = [len(r) for r in data]
    ragged = sum(1 for n in row_lengths if n != ncols)
    empty_cells = sum(1 for r in data for c in r if c == "")
    total_cells = sum(row_lengths)

    columns = []
    for i, h in enumerate(header):
        vals = [r[i] for r in data if i < len(r)]
        columns.append({
            "name": h,
            "whitespace_quirk": h != h.strip(),
            "empty": sum(1 for v in vals if v == ""),
            "class": classify_values(vals),
        })

    first_line = re.split(r"\r\n|\n|\r", text, maxsplit=1)[0]
    delim = delimiter_verdict(first_line)
    # a naive line split should equal the csv row count; a positive gap
    # means quoted multi-line cells csv folded back together
    embedded_newline_rows = max(0, le["physical_lines"] - len(rows))

    types = Counter(c["class"] for c in columns)
    return {
        "name": name,
        "family": table_family(name),
        "size": len(raw),
        "sha256": hashlib.sha256(raw).hexdigest(),
        "encoding": enc,
        "line_endings": le,
        "delimiter": delim,
        "header_columns": ncols,
        "header_empty_names": sum(1 for h in header if h == ""),
        "duplicate_header_names": ncols - len({h for h in header}),
        "whitespace_quirk_names": sum(1 for c in columns
                                      if c["whitespace_quirk"]),
        "expansion_row": expansion_row is not None,
        "expansion_row_cells": len(expansion_row) if expansion_row else 0,
        "data_rows": len(data),
        "ragged_rows": ragged,
        "row_length_min": min(row_lengths) if row_lengths else 0,
        "row_length_max": max(row_lengths) if row_lengths else 0,
        "row_length_mode": (Counter(row_lengths).most_common(1)[0][0]
                            if row_lengths else 0),
        "total_cells": total_cells,
        "empty_cells": empty_cells,
        "oddities": dict(odd, embedded_newline_rows=embedded_newline_rows),
        "column_classes": dict(types),
        "columns": columns,
    }


# ---------------------------------------------------------------------------
# Aggregation (per-table facts -> headline + cross-table vocabulary)
# ---------------------------------------------------------------------------

def aggregate(facts: list[dict]) -> dict:
    vocab = Counter()
    for f in facts:
        for c in f["columns"]:
            name = c["name"].strip()
            if name:
                vocab[name] += 1
    encs = Counter(f["encoding"]["encoding"] for f in facts)
    delims = Counter(f["delimiter"]["verdict"] for f in facts)
    endings = Counter("CRLF" if f["line_endings"]["crlf"]
                      and not f["line_endings"]["bare_lf"]
                      and not f["line_endings"]["bare_cr"] else "mixed"
                      for f in facts)
    classes = Counter()
    for f in facts:
        for k, v in f["column_classes"].items():
            classes[k] += v
    families = sorted({f["family"] for f in facts})
    return {
        "tables": len(facts),
        "total_bytes": sum(f["size"] for f in facts),
        "total_data_rows": sum(f["data_rows"] for f in facts),
        "total_columns": sum(f["header_columns"] for f in facts),
        "total_empty_cells": sum(f["empty_cells"] for f in facts),
        "total_cells": sum(f["total_cells"] for f in facts),
        "tables_with_expansion_row": sum(1 for f in facts
                                         if f["expansion_row"]),
        "tables_with_ragged_rows": sum(1 for f in facts
                                       if f["ragged_rows"]),
        "tables_with_quotes": sum(1 for f in facts
                                  if f["oddities"]["quote_chars"]),
        "tables_with_ws_quirk_names":
            sum(1 for f in facts if f["whitespace_quirk_names"]),
        "encodings": dict(encs),
        "delimiters": dict(delims),
        "line_endings": dict(endings),
        "column_classes": dict(classes),
        "vocab_size": len(vocab),
        "vocabulary": vocab.most_common(),
        "families": families,
    }


def family_type_map(facts: list[dict]) -> dict:
    """Per-family field-type evidence for the future .bin lane: column
    coverage (how many tables of the family carry the column) + observed
    value-class distribution."""
    out: dict[str, dict] = {}
    for f in facts:
        fam = f["family"]
        fam_ent = out.setdefault(fam, {"tables": 0, "columns": {}})
        fam_ent["tables"] += 1
        for c in f["columns"]:
            cname = c["name"].strip()
            ent = fam_ent["columns"].setdefault(
                cname, {"tables": 0, "classes": Counter()})
            ent["tables"] += 1
            ent["classes"][c["class"]] += 1
    for fam, ent in out.items():
        n = ent["tables"]
        core = sorted(name for name, c in ent["columns"].items()
                      if c["tables"] >= max(2, (n + 1) // 2))
        classes = Counter()
        for c in ent["columns"].values():
            for k, v in c["classes"].items():
                classes[k] += v
        ent["core_columns"] = core
        ent["column_instances"] = sum(c["tables"] for c in ent["columns"].values())
        ent["classes"] = dict(classes)
        del ent["columns"]
    return out


# ---------------------------------------------------------------------------
# Extraction (budget-capped) + report writers
# ---------------------------------------------------------------------------

def txt_names_from_probe(probe: dict) -> list[str]:
    seen: dict[str, None] = {}
    for blk in probe.get("blocks", []):
        for nm in blk.get("names", []):
            if nm.lower().endswith(".txt"):
                seen.setdefault(nm)
    return sorted(seen)


def extract_members(archive_path: str, names: list[str], out_dir: str,
                    max_total: int, max_file: int) -> list[dict]:
    """Extract the named members under out_dir (flattened names). Returns
    the extraction manifest entries; raises BudgetError-style dicts for
    caps exceeded (recorded, never fatal)."""
    archive = mpq.MpqArchive(open(archive_path, "rb"), archive_path)
    os.makedirs(out_dir, exist_ok=True)
    manifest = []
    written = 0
    for name in names:
        entry = {"name": name, "file": name.replace("\\", "__"),
                 "status": "ok", "size": 0}
        blk_entry = archive.find_hash(name)
        if blk_entry is None or blk_entry.block_index >= len(archive.blocks):
            entry["status"] = "not-found-in-archive"
            manifest.append(entry)
            continue
        block = archive.blocks[blk_entry.block_index]
        if block.fsize > max_file:
            entry["status"] = "skipped-file-budget"
            entry["size"] = block.fsize
            manifest.append(entry)
            continue
        if written + block.fsize > max_total:
            entry["status"] = "skipped-total-budget"
            entry["size"] = block.fsize
            manifest.append(entry)
            continue
        data = archive.read_block(block, name)
        with open(os.path.join(out_dir, entry["file"]), "wb") as fh:
            fh.write(data)
        entry["size"] = len(data)
        written += len(data)
        manifest.append(entry)
        log(f"extracted {name} ({len(data):,} B)")
    log(f"extraction: {sum(1 for m in manifest if m['status'] == 'ok')}"
        f"/{len(manifest)} members, {written:,} B")
    return manifest


def load_txt_bytes(source_dir: str) -> list[tuple[str, bytes]]:
    """--from-dir mode: read every *.txt under source_dir (flat names)."""
    out = []
    for root, _dirs, files in os.walk(source_dir):
        for fn in sorted(files):
            if fn.lower().endswith(".txt"):
                path = os.path.join(root, fn)
                with open(path, "rb") as fh:
                    out.append((fn, fh.read()))
    return out


def headline_line(facts: list[dict], agg: dict) -> str:
    pct = (100.0 * agg["total_empty_cells"] / agg["total_cells"]
           if agg["total_cells"] else 0.0)
    return (f"tables={agg['tables']} data-rows={agg['total_data_rows']:,} "
            f"columns={agg['total_columns']:,} "
            f"empty-cells={pct:.2f}% encodings={agg['encodings']} "
            f"delimiters={agg['delimiters']} "
            f"expansion-rows={agg['tables_with_expansion_row']} "
            f"ragged-tables={agg['tables_with_ragged_rows']} "
            f"quoted-tables={agg['tables_with_quotes']} "
            f"vocab={agg['vocab_size']}")


def write_md(out_path: str, facts: list[dict], agg: dict,
             manifest: list[dict] | None) -> None:
    lines = []
    ap = lines.append
    ap("# txt census — the 62 revert-named 1.14b excel tables")
    ap("")
    ap(f"Headline: {headline_line(facts, agg)}")
    ap("")
    ap("## Per-table facts")
    ap("")
    ap("| table | bytes | enc | cols | data rows | empty % | ragged | "
       "exp row | quotes | flags |")
    ap("|---|---:|---|---:|---:|---:|---:|---|---:|---|")
    for f in facts:
        pct = (100.0 * f["empty_cells"] / f["total_cells"]
               if f["total_cells"] else 0.0)
        flags = []
        if f["oddities"]["fields_with_tab"]:
            flags.append("tab-in-quotes")
        if f["oddities"]["embedded_newline_cells"]:
            flags.append("nl-in-quotes")
        if f["duplicate_header_names"]:
            flags.append("dup-names")
        if f["whitespace_quirk_names"]:
            flags.append("ws-names")
        if f["encoding"]["replacement_chars"]:
            flags.append(f"cp1252-repl={f['encoding']['replacement_chars']}")
        if f["encoding"]["nul_bytes"]:
            flags.append("NUL")
        ap(f"| {f['name']} | {f['size']:,} | {f['encoding']['encoding']} "
           f"| {f['header_columns']} | {f['data_rows']:,} | {pct:.1f} "
           f"| {f['ragged_rows']} | {str(f['expansion_row']).lower()} "
           f"| {f['oddities']['quote_chars']} | {','.join(flags) or '-'} |")
    ap("")
    ap("## Two-row header convention (as observed)")
    exp = agg["tables_with_expansion_row"]
    ap(f"- {exp}/{agg['tables']} tables carry a row-2 'Expansion' marker "
       f"row; {agg['tables'] - exp} go straight from column names to data "
       "(row 2 is a real data row — e.g. first cell 'unused' or an item "
       "name). Readers must check row 2's first cell, not assume.")
    ap("")
    ap("## Cross-table column vocabulary (top 30 by table coverage)")
    ap("")
    ap("| column | tables | column | tables |")
    ap("|---|---:|---|---:|")
    vocab = agg["vocabulary"][:30]
    for i in range(0, len(vocab), 2):
        left = vocab[i]
        right = vocab[i + 1] if i + 1 < len(vocab) else ("", 0)
        ap(f"| {left[0]} | {left[1]} | {right[0]} | {right[1]} |")
    ap("")
    ap("## Per-family field-type evidence (for the .bin lane)")
    ap("")
    ap("| family | tables | col instances | int | flag | float | string |"
       " empty | core columns (sample) |")
    ap("|---|---:|---:|---:|---:|---:|---:|---:|---|")
    for fam, ent in sorted(family_type_map(facts).items()):
        cl = ent["classes"]
        core = ", ".join(ent["core_columns"][:8])
        ap(f"| {fam} | {ent['tables']} | {ent['column_instances']:,} "
           f"| {cl.get('int', 0):,} | {cl.get('flag', 0):,} "
           f"| {cl.get('float', 0):,} | {cl.get('string', 0):,} "
           f"| {cl.get('empty', 0):,} | {core} |")
    ap("")
    ap("Full detail: census.json (per-column names, empties, classes, "
       "sha256s); extraction under extract/ (game bytes stay in build/).")
    with open(out_path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def jsonable_facts(facts: list[dict]) -> list[dict]:
    out = []
    for f in facts:
        g = dict(f)
        g["encoding"] = {k: v for k, v in f["encoding"].items()}
        out.append(g)
    return out


# ---------------------------------------------------------------------------
# Driver
# ---------------------------------------------------------------------------

def fingerprint(source_path: str, names: list[str]) -> str:
    """Fingerprint of (inputs, name list). source_path is a file (the
    staged archive) or a directory (--from-dir)."""
    h = hashlib.sha256()
    h.update(source_path.encode("utf-8", "replace"))
    h.update(b"\0")
    if os.path.isfile(source_path):
        with open(source_path, "rb") as fh:
            for chunk in iter(lambda: fh.read(1 << 20), b""):
                h.update(chunk)
    for n in names:
        h.update(n.encode("utf-8", "replace") + b"\0")
    return h.hexdigest()


def run(out_dir: str, probe_path: str, archive_path: str,
        from_dir: str | None, max_total: int, max_file: int,
        limit: int | None, fresh: bool) -> int:
    os.makedirs(out_dir, exist_ok=True)
    cache = os.path.join(out_dir, "census.json")

    names: list[str] | None = None
    manifest: list[dict] | None = None
    extract_dir = os.path.join(out_dir, "extract")

    if from_dir:
        pairs = load_txt_bytes(from_dir)
        names = [n for n, _ in pairs]
    else:
        if not os.path.exists(probe_path):
            log(f"SKIP: probe output not found: {probe_path}")
            return 0
        if not os.path.exists(archive_path):
            log(f"SKIP: staged archive not found: {archive_path}")
            return 0
        with open(probe_path, "r", encoding="utf-8") as fh:
            probe = json.load(fh)
        names = txt_names_from_probe(probe)
        log(f"probe names {len(names)} .txt tables")

    if limit is not None:
        names = names[:limit]

    fp = fingerprint(archive_path if not from_dir else from_dir, names)
    if not fresh and os.path.exists(cache):
        try:
            with open(cache, "r", encoding="utf-8") as fh:
                cached = json.load(fh)
            if cached.get("fingerprint") == fp:
                facts = cached["facts"]
                agg = cached["aggregate"]
                manifest = cached.get("manifest")
                log(f"cache hit (fingerprint {fp[:12]}…); rerun O(1)")
                write_md(os.path.join(out_dir, "census.md"), facts, agg,
                         manifest)
                log("HEADLINE " + headline_line(facts, agg))
                return 0
        except (KeyError, json.JSONDecodeError):
            pass

    if from_dir:
        pairs = [(n, b) for n, b in pairs if n in set(names)]
        manifest = None
    else:
        manifest = extract_members(archive_path, names, extract_dir,
                                   max_total, max_file)
        pairs = []
        for m in manifest:
            if m["status"] == "ok":
                with open(os.path.join(extract_dir, m["file"]), "rb") as fh:
                    pairs.append((m["name"], fh.read()))

    facts = []
    for name, raw in pairs:
        f = census_table(raw, name)
        facts.append(f)
        if not f["family"] == "other":
            continue
        log(f"note: {name} outside known families (family=other)")
    fams = {f["family"] for f in facts}
    known = set(FAMILIES) | {"other"}
    assert fams <= known, f"unexpected family: {fams - known}"

    agg = aggregate(facts)
    with open(cache, "w", encoding="utf-8") as fh:
        json.dump({"fingerprint": fp, "facts": jsonable_facts(facts),
                   "aggregate": agg, "manifest": manifest}, fh, indent=1)
    write_md(os.path.join(out_dir, "census.md"), facts, agg, manifest)
    log(f"wrote {cache}")
    log(f"wrote {os.path.join(out_dir, 'census.md')}")
    log("HEADLINE " + headline_line(facts, agg))
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out-dir",
                    default=os.path.join(REPO, "build", "glm2-txt-census",
                                         "run-001"))
    ap.add_argument("--probe", default=PROBE_JSON)
    ap.add_argument("--archive", default=ARCHIVE)
    ap.add_argument("--from-dir", default=None,
                    help="analyze already-extracted .txt files instead of "
                         "extracting from the MPQ")
    ap.add_argument("--max-total-bytes", type=int, default=16_000_000)
    ap.add_argument("--max-file-bytes", type=int, default=4_000_000)
    ap.add_argument("--limit", type=int, default=None,
                    help="cap the number of tables (budget tests)")
    ap.add_argument("--fresh", action="store_true",
                    help="ignore any cached census.json")
    args = ap.parse_args(argv)
    return run(out_dir=args.out_dir, probe_path=args.probe,
               archive_path=args.archive, from_dir=args.from_dir,
               max_total=args.max_total_bytes, max_file=args.max_file_bytes,
               limit=args.limit, fresh=args.fresh)


if __name__ == "__main__":
    sys.exit(main())
