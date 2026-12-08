#!/usr/bin/env python3
"""provenance_114d.py — 1.14d patched-data provenance census (READ-ONLY).

Censuses a Diablo II patch MPQ (default the locally rebuilt candidate
priv/game/1.14d/patch_d2.mpq) through the clean-room tools/mpq.py reader:

  * every existing member: name (or "block N" when the listfile does not
    resolve it), flags, stored/final sizes, SHA-256 of the decoded content;
  * a content class per member against a baseline patch archive (default
    the retained 1.14b installer patch layer, sha256 81470b76...):
      114B-IDENTICAL   decoded bytes also exist in the baseline archive
      REBUILD-ONLY     no baseline member matches (class name is honest:
                       the tool cannot prove retail 1.14d bytes, only
                       that the bytes are not 1.14b-patch content)
      UNREADABLE       the member did not decode
  * a coarse consumer category (excel-txt / tbl / dc6 / cof / dcc /
    animdata / marker / listfile / unnamed / other) so the audit doc can
    map members to their consumers.

This is a census, not an authenticity proof: the suspect archive is a
locally rebuilt candidate (docs/fleet/PROVENANCE_114D.md). Exit 0 always
(census, not a gate); findings live in the emitted report.

Usage:
  python3 tools/fleet/provenance_114d.py --patch PRIV_PATCH_MPQ \
      [--baseline BASELINE_MPQ] [--tsv OUT.tsv] [--json OUT.json]
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import mpq  # noqa: E402  (tools/mpq.py, clean-room reader)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_member(arch: "mpq.MpqArchive", block: "mpq.Block", name: str | None):
    """Decoded member bytes or None (reason string) on failure."""
    try:
        return arch.read_block(block, None if name is None else name), None
    except (mpq.MpqError, NotImplementedError) as exc:
        return None, str(exc)


def category(name: str) -> str:
    """Coarse consumer category for the audit mapping."""
    low = name.lower()
    if low.endswith("(listfile)"):
        return "listfile"
    if low.startswith("block "):
        return "unnamed"
    if "/excel/" in low.replace("\\", "/") and low.endswith(".txt"):
        return "excel-txt"
    if low.endswith(".tbl"):
        return "tbl"
    if low.endswith(".dc6"):
        return "dc6"
    if low.endswith(".cof"):
        return "cof"
    if low.endswith(".dcc"):
        return "dcc"
    if low.endswith("animdata.d2"):
        return "animdata"
    if low.endswith("iamexpansion"):
        return "marker"
    return "other"


def baseline_hashes(path: str) -> tuple[set[str], int, int]:
    """Content-hash set of the baseline archive plus (members, unreadable)."""
    arch = mpq.MpqArchive(open(path, "rb"), path)
    hashes: set[str] = set()
    members = unreadable = 0
    for _name, block in arch.files():
        members += 1
        name = arch.names.get(block.index)
        data, _err = read_member(arch, block, name)
        if data is None:
            unreadable += 1
            continue
        hashes.add(sha256(data))
    return hashes, members, unreadable


def census(patch_path: str, baseline_path: str | None) -> dict:
    arch = mpq.MpqArchive(open(patch_path, "rb"), patch_path)
    base, base_members, base_unreadable = (set(), 0, 0)
    if baseline_path:
        base, base_members, base_unreadable = baseline_hashes(baseline_path)

    rows = []
    for name, block in arch.files():
        resolved = None if name.startswith("block ") else name
        data, err = read_member(arch, block, resolved)
        if data is None:
            cls, digest = "UNREADABLE", ""
        else:
            digest = sha256(data)
            if baseline_path and digest in base:
                cls = "114B-IDENTICAL"
            elif baseline_path:
                cls = "REBUILD-ONLY"
            else:
                cls = "UNBASELINED"
        rows.append({
            "block": block.index,
            "name": name,
            "flags": mpq.flags_to_str(block.flags),
            "csize": block.csize,
            "fsize": block.fsize,
            "sha256": digest,
            "class": cls,
            "category": category(name),
            "error": err or "",
        })
    rows.sort(key=lambda r: r["block"])
    with open(patch_path, "rb") as fh:
        archive_sha = sha256(fh.read())
    return {
        "archive": patch_path,
        "archive_sha256": archive_sha,
        "baseline": baseline_path,
        "baseline_members": base_members,
        "baseline_unreadable": base_unreadable,
        "rows": rows,
    }


def summarize(report: dict) -> str:
    rows = report["rows"]
    named = [r for r in rows if not r["name"].startswith("block ")]
    unnamed = [r for r in rows if r["name"].startswith("block ")]
    n_read = [r for r in rows if r["class"] != "UNREADABLE"]
    by_class: dict[str, int] = {}
    for r in n_read:
        by_class[r["class"]] = by_class.get(r["class"], 0) + 1
    by_cat: dict[str, int] = {}
    for r in n_read:
        by_cat[r["category"]] = by_cat.get(r["category"], 0) + 1
    lines = [
        f"archive        : {report['archive']}",
        f"members        : {len(rows)} (named {len(named)}, unnamed {len(unnamed)})",
        f"baseline       : {report['baseline']}"
        f" ({report['baseline_members']} members, "
        f"{report['baseline_unreadable']} unreadable)",
        f"class counts   : " + ", ".join(
            f"{k}={v}" for k, v in sorted(by_class.items())),
        f"categories     : " + ", ".join(
            f"{k}={v}" for k, v in sorted(by_cat.items())),
    ]
    return "\n".join(lines)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--patch", default="priv/game/1.14d/patch_d2.mpq",
                    help="patch MPQ to census (default: the 1.14d candidate)")
    ap.add_argument("--baseline",
                    default="build/impl-walkfix/run1/sandbox/entry/"
                            "Diablo II/patch_d2.mpq",
                    help="baseline patch MPQ for the 114B-IDENTICAL class "
                         "(default: the retained 1.14b installer patch "
                         "layer; pass '' to skip)")
    ap.add_argument("--tsv", default=None, help="write the member table TSV")
    ap.add_argument("--json", default=None, help="write the full report JSON")
    args = ap.parse_args(argv)

    baseline = args.baseline or None
    if baseline and not os.path.exists(baseline):
        ap.error(f"baseline archive not found: {baseline}")

    report = census(args.patch, baseline)
    print(summarize(report))

    if args.tsv:
        cols = ["block", "name", "flags", "csize", "fsize", "sha256",
                "class", "category", "error"]
        with open(args.tsv, "w", encoding="utf-8", newline="") as fh:
            fh.write("\t".join(cols) + "\n")
            for r in report["rows"]:
                fh.write("\t".join(str(r[c]) for c in cols) + "\n")
        print(f"tsv            : {args.tsv} ({len(report['rows'])} rows)")
    if args.json:
        with open(args.json, "w", encoding="utf-8") as fh:
            json.dump(report, fh, indent=1)
        print(f"json           : {args.json}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
