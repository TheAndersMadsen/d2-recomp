#!/usr/bin/env python3
"""g1_verify.py — PROVENANCE_114D gap G1 unblock: verify a fresh 1.14d
re-extraction (tools/intake.py, current fixed reader) against the retained
candidate tree, and machine-validate every excel txt member.

Run after:  python3 tools/intake.py <pack> <dest>      (fresh destination)

Pipeline (all stages re-runnable, source patchers opened read-only):
  P1  SHA-256 both external patcher EXEs against the audit-pinned hashes
      (LODPatch_114d.exe 5ee5b6f0..., D2Patch_114d.exe eea16f31...).
  P2  (attributes) CRC32-verify every member of both patcher MPQs via
      mpq.verify_archive — the patchers' own integrity table. Expected:
      every content member OK; (signature) BAD is a known blanked-signature
      artifact; (attributes) itself is the ABSENT self-reference.
  R1  Re-derive every patch.lst target whose chain ended on a full payload:
      re-extract the winning flat from that patcher, unwrap the 24-byte
      BNUpdate header, and require sha256 == INTAKE_REPORT target hash ==
      the fresh archive's member bytes. Classify every target's final bytes
      (FULL / CARRIED_FULL / CARRIED_BASE / UNEXPLAINED).
  C1  Census fresh vs retained patch MPQs (plus the 1.14b baseline): per-name
      member delta table (SAME / CHANGED / ONLY-RETAINED / ONLY-FRESH),
      unnamed-block hash multisets, content-level hash accounting.
  E1  Machine-validate every named excel txt member of BOTH archives:
      NUL bytes, bare LF, trailing CRLF, cp1252 decode, header column count,
      ragged rows (the wave-21 armor-block-11 method, generalized). Ragged
      bytes that hash-match a patcher full payload or a 1.14b patch member
      are retail data shape, not corruption; ragged bytes with no verified
      source are CORRUPT.

Outputs: JSON report + members TSV + excel TSV; exit 0 only if P1/P2/R1 are
clean AND the fresh archive has no CORRUPT/SUSPECT excel member. The
retained archive's validation is informational (before-picture).

Usage:
  python3 tools/fleet/g1_verify.py --pack PACK_DIR --dest FRESH_DIR \
      [--retained priv/game/1.14d/patch_d2.mpq] [--baseline BASELINE_MPQ] \
      [--out DIR] [--tsv-members OUT.tsv] [--tsv-excel OUT.tsv] [--json OUT]
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import mpq  # noqa: E402  (tools/mpq.py, clean-room reader)

PACK_LOD = os.path.join("Diablo.II.Lord.Of.Destruction.v1.14d.Patch",
                        "LODPatch_114d.exe")
PACK_CLASSIC = os.path.join("Diablo.II.v1.14d.Patch", "D2Patch_114d.exe")
PIN_LOD = "5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d"
PIN_CLASSIC = "eea16f314fc7b806eb797c39774fa7b36a080bda11f85a1bafae68c03e9e07d1"
CONTROL_FILES = {"patch.cmd", "patch.lst", "delete.lst", "hdfiles.lst",
                 "prepatch.lst", "revert.lst"}
# MPQ search order D2 uses for data files (intake.SourceIndex): the 1.14b
# patch layer first, then the data MPQs. The replay below uses the same
# order over the same inputs to verify every search-order carryover target.
SOURCE_MPQ_ORDER = ["d2exp.mpq", "d2data.mpq", "d2char.mpq", "d2sfx.mpq",
                    "d2speech.mpq", "d2music.mpq", "d2video.mpq",
                    "d2xmusic.mpq", "d2xtalk.mpq", "d2xvideo.mpq"]


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def category(name: str) -> str:
    low = name.lower()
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
    return "other"


def census(path: str) -> dict:
    """Named-member table + unnamed hash multiset for one patch MPQ."""
    arch = mpq.MpqArchive(open(path, "rb"), path)
    named: dict[str, dict] = {}
    unnamed: dict[str, str] = {}          # sha -> display name
    unreadable: list[str] = []
    for name, block in arch.files():
        resolved = None if name.startswith("block ") else name
        try:
            data = arch.read_block(block, resolved)
        except (mpq.MpqError, NotImplementedError) as exc:
            unreadable.append(f"{name}: {exc}")
            continue
        digest = sha256(data)
        if resolved is None:
            unnamed[digest] = name
        else:
            named[resolved] = {"sha256": digest, "fsize": len(data),
                               "flags": mpq.flags_to_str(block.flags),
                               "category": category(resolved)}
    with open(path, "rb") as fh:
        archive_sha = sha256(fh.read())
    return {"path": path, "archive_sha256": archive_sha, "named": named,
            "unnamed": unnamed, "unreadable": unreadable}


def load_patcher(path: str) -> tuple:
    """(archive, {flat: PatchHeader}, verify_rows, verify_summary)."""
    arch = mpq.MpqArchive(open(path, "rb"), path)
    payloads: dict[str, mpq.PatchHeader] = {}
    for name, block in arch.files():
        if name.startswith(("block ", "(")) or name in CONTROL_FILES:
            continue
        raw = arch.read_block(block, name)
        try:
            payloads[name] = mpq.parse_patch_header(raw)
        except mpq.MpqError:
            pass
    rows, summary = mpq.verify_archive(arch)
    return arch, payloads, rows, summary


def validate_excel(data: bytes) -> dict:
    """Mechanical row/cell shape check (wave-21 method, generalized)."""
    out = {"nuls": data.count(0), "bare_lf": data.count(b"\n")
           - data.count(b"\r\n"), "trailing_crlf": data.endswith(b"\r\n"),
           "lines": None, "header_cols": None, "ragged": [], "decode": None}
    if out["nuls"]:
        out["decode"] = "NUL bytes present"
        return out
    try:
        text = data.decode("cp1252")
    except UnicodeDecodeError as exc:
        out["decode"] = f"cp1252 decode failed: {exc}"
        return out
    lines = text.split("\r\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]
    out["lines"] = len(lines)
    if not lines:
        out["decode"] = "empty"
        return out
    out["header_cols"] = len(lines[0].split("\t"))
    for i, line in enumerate(lines[1:], 2):
        if not line:
            continue
        cells = len(line.split("\t"))
        if cells != out["header_cols"]:
            out["ragged"].append((i, cells))
    return out


class SourceReplay:
    """Replays intake's search-order resolution for one path.

    Sources, in order: the 1.14b patch layer (--baseline), then the fresh
    destination's data MPQs (the 1.14b installers' files, V3) in
    SOURCE_MPQ_ORDER. Archives are opened lazily and cached; the first
    source holding the name decides. verify(name, want_sha) returns
    (matched_label_or_None, first_label_with_name_or_None).
    """

    def __init__(self, baseline: str | None, dest: str):
        self.paths: list[tuple[str, str]] = []
        if baseline:
            self.paths.append(("patch_d2@1.14b", baseline))
        for mpq_name in SOURCE_MPQ_ORDER:
            self.paths.append((mpq_name, os.path.join(dest, mpq_name)))
        self._archs: dict[str, mpq.MpqArchive | None] = {}

    def _arch(self, label: str):
        if label not in self._archs:
            path = dict(self.paths)[label]
            self._archs[label] = mpq.MpqArchive(open(path, "rb"), label) \
                if os.path.isfile(path) else None
        return self._archs[label]

    def resolve(self, name: str, want_sha: str) -> tuple[str | None,
                                                         str | None]:
        for label, _path in self.paths:
            arch = self._arch(label)
            if arch is None:
                continue
            he = arch.find_hash(name)
            if he is None or he.block_index >= len(arch.blocks):
                continue
            try:
                data = arch.read_block(arch.blocks[he.block_index], name)
            except (mpq.MpqError, NotImplementedError):
                continue
            return (label if sha256(data) == want_sha else None), label
        return None, None


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--pack", required=True, help="installer/patcher pack dir")
    ap.add_argument("--dest", required=True, help="fresh intake destination")
    ap.add_argument("--retained", default="priv/game/1.14d/patch_d2.mpq",
                    help="retained candidate patch MPQ (before-picture)")
    ap.add_argument("--baseline",
                    default="build/impl-walkfix/run1/sandbox/entry/"
                            "Diablo II/patch_d2.mpq",
                    help="1.14b patch layer MPQ ('' to skip)")
    ap.add_argument("--out", default=None,
                    help="dir for g1_report.json + TSVs (default: <dest>/verify)")
    args = ap.parse_args(argv)

    ok = True
    report: dict = {"schema": 1}

    # -- P1: patcher identity -------------------------------------------
    pack = args.pack
    patchers = {"LoD": os.path.join(pack, PACK_LOD),
                "classic": os.path.join(pack, PACK_CLASSIC)}
    pins = {"LoD": PIN_LOD, "classic": PIN_CLASSIC}
    report["patchers"] = {}
    for tag, path in patchers.items():
        with open(path, "rb") as fh:
            digest = sha256(fh.read())
        match = digest == pins[tag]
        ok &= match
        report["patchers"][tag] = {"path": path, "sha256": digest,
                                   "pinned": pins[tag], "match": match}
        print(f"P1 {tag}: {digest[:16]}... pinned={pins[tag][:16]}... "
              f"{'MATCH' if match else 'MISMATCH'}")

    # -- P2: (attributes) CRC verification of both patcher MPQs ---------
    report["patcher_verify"] = {}
    loaded = {}
    for tag, path in patchers.items():
        arch, payloads, rows, summary = load_patcher(path)
        loaded[tag] = (arch, payloads)
        sig_rows = [r for r in rows if r["name"] == "(signature)"]
        unexpected_bad = [r for r in rows if r["status"] == "BAD"
                          and r["name"] != "(signature)"]
        stage_ok = (not unexpected_bad and not [
            r for r in rows if r["status"] == "UNREADABLE"])
        ok &= stage_ok
        report["patcher_verify"][tag] = {
            "summary": summary,
            "signature_bad_expected": len(sig_rows) == summary["bad"],
            "unexpected_bad": [r["name"] for r in unexpected_bad],
            "ok": stage_ok,
        }
        print(f"P2 {tag}: files={summary['files']} crc OK={summary['ok']} "
              f"BAD={summary['bad']} (signature only: "
              f"{len(sig_rows) == summary['bad']}) ABSENT={summary['absent']} "
              f"UNREADABLE={summary['unreadable']} -> "
              f"{'OK' if stage_ok else 'FAIL'}")

    # -- source hash sets for E1/R1 provenance --------------------------
    full_hashes: dict[str, list[str]] = {}   # payload sha -> [tag:flat]
    for tag, (_arch, payloads) in loaded.items():
        for flat, hdr in payloads.items():
            if hdr.is_full:
                full_hashes.setdefault(sha256(hdr.payload), []).append(
                    f"{tag}:{flat}")
    base_hashes: dict[str, list[str]] = {}
    baseline = args.baseline or None
    if baseline:
        barch = mpq.MpqArchive(open(baseline, "rb"), baseline)
        for name, block in barch.files():
            resolved = None if name.startswith("block ") else name
            try:
                data = barch.read_block(block, resolved)
            except (mpq.MpqError, NotImplementedError):
                continue
            base_hashes.setdefault(sha256(data), []).append(
                resolved or "block")

    # -- R1: re-derive every full-payload target + classify finals ------
    dest = args.dest
    report_path = os.path.join(dest, "INTAKE_REPORT.json")
    with open(report_path, encoding="utf-8") as fh:
        intake = json.load(fh)
    fresh_arch = mpq.MpqArchive(
        open(os.path.join(dest, "patch_d2.mpq"), "rb"), "fresh")
    r1_rows, unexplained = [], []
    counts = {"FULL": 0, "CARRIED_FULL": 0, "CARRIED_BASE": 0,
              "UNEXPLAINED": 0, "rederive_mismatch": 0}
    replay = SourceReplay(baseline, dest)
    for target, rec in sorted(intake["targets"].items()):
        entry = {"target": target, "status": rec["status"],
                 "report_sha256": rec["sha256"], "size": rec["size"]}
        if "\\" in target:
            he = fresh_arch.find_hash(target)
            fresh_sha = None
            if he is not None and he.block_index < len(fresh_arch.blocks):
                data = fresh_arch.read_block(
                    fresh_arch.blocks[he.block_index], target)
                fresh_sha = sha256(data)
        else:   # loose target: a file in the destination, not an MPQ member
            path = os.path.join(dest, target)
            fresh_sha = sha256(open(path, "rb").read()) \
                if os.path.isfile(path) else None
        entry["fresh_member_sha256"] = fresh_sha
        entry["fresh_member_match"] = fresh_sha == rec["sha256"]
        tag = None
        if rec["origin"] and ":" in rec["origin"]:
            tag = rec["origin"].split(":")[0]
        fulls = [s for s in rec["steps"] if s.get("status") == "full_payload"]
        last_full_sha = None
        if fulls and tag in loaded:
            flat = fulls[-1]["payload"]
            hdr = loaded[tag][1].get(flat)
            if hdr is not None and hdr.is_full:
                last_full_sha = sha256(hdr.payload)
        entry["last_full_payload_sha256"] = last_full_sha
        if rec["status"] == "full_payload":
            # independent re-derivation: unwrap the winning flat again now
            note = None
            if tag not in loaded:
                note = "winning patcher not loadable"
            else:
                flat = rec["origin"].split(":", 2)[2]
                hdr = loaded[tag][1].get(flat)
                if hdr is None or not hdr.is_full:
                    note = "winning flat not a full payload"
                else:
                    re_sha = sha256(hdr.payload)
                    entry["rederived_sha256"] = re_sha
                    if re_sha != rec["sha256"]:
                        counts["rederive_mismatch"] += 1
                        note = "re-derived payload hash mismatch"
            entry["class"] = "FULL" if not note and entry[
                "fresh_member_match"] else "UNEXPLAINED"
            if note:
                entry["note"] = note
        elif last_full_sha is not None and last_full_sha == rec["sha256"]:
            entry["class"] = "CARRIED_FULL"
            entry["note"] = "final bytes == last full payload " \
                            "(later delta step skipped, decoder open)"
        elif rec["sha256"] in base_hashes:
            entry["class"] = "CARRIED_BASE"
            entry["note"] = "final bytes == 1.14b patch-layer member"
        elif "\\" in target:
            matched, first = replay.resolve(target, rec["sha256"])
            entry["source_replay"] = matched or first or "absent"
            if matched is not None:
                entry["class"] = "CARRIED_BASE"
                entry["note"] = "final bytes == search-order source " \
                                f"{matched} (intake replay)"
            else:
                entry["class"] = "UNEXPLAINED"
                entry["note"] = "final bytes match neither patcher payload " \
                                f"nor any search-order source (first: {first})"
        else:
            entry["class"] = "UNEXPLAINED"
            entry["note"] = "loose target file missing from destination"
        counts[entry["class"]] += 1
        if entry["class"] == "UNEXPLAINED":
            unexplained.append(entry)
        r1_rows.append(entry)
    ok &= not unexplained and not counts["rederive_mismatch"]
    print(f"R1 targets={len(r1_rows)}: " +
          " ".join(f"{k}={v}" for k, v in counts.items()) +
          (" -> OK" if ok else " -> FAIL"))
    report["r1"] = {"counts": counts, "unexplained": unexplained,
                    "rows": r1_rows}

    # -- C1: fresh vs retained member comparison ------------------------
    ret = census(args.retained)
    fresh = census(os.path.join(dest, "patch_d2.mpq"))
    ret_names, fresh_names = set(ret["named"]), set(fresh["named"])
    c1_rows = []
    for name in sorted(ret_names | fresh_names, key=str.lower):
        r, f = ret["named"].get(name), fresh["named"].get(name)
        delta = ("SAME" if r and f and r["sha256"] == f["sha256"]
                 else "CHANGED" if r and f else
                 "ONLY-RETAINED" if r else "ONLY-FRESH")
        c1_rows.append({
            "name": name, "delta": delta,
            "category": (r or f)["category"],
            "ret_sha256": r["sha256"] if r else "",
            "fresh_sha256": f["sha256"] if f else "",
            "ret_fsize": r["fsize"] if r else "",
            "fresh_fsize": f["fsize"] if f else "",
            "fresh_in_114b": bool(f and f["sha256"] in base_hashes),
        })
    delta_counts: dict[str, int] = {}
    for row in c1_rows:
        delta_counts[row["delta"]] = delta_counts.get(row["delta"], 0) + 1
    common = ret_names & fresh_names
    same = delta_counts.get("SAME", 0)
    ch = [r for r in c1_rows if r["delta"] == "CHANGED"]
    by_cat: dict[str, int] = {}
    for r in ch:
        by_cat[r["category"]] = by_cat.get(r["category"], 0) + 1
    ret_only_hash = sum(1 for s in ret["unnamed"] if s not in fresh["unnamed"])
    fresh_only_hash = sum(1 for s in fresh["unnamed"] if s not in ret["unnamed"])
    print(f"C1 named: retained={len(ret_names)} fresh={len(fresh_names)} "
          f"SAME={same} CHANGED={len(ch)} ONLY-RETAINED="
          f"{delta_counts.get('ONLY-RETAINED', 0)} ONLY-FRESH="
          f"{delta_counts.get('ONLY-FRESH', 0)}")
    print(f"C1 changed by category: " +
          ", ".join(f"{k}={v}" for k, v in sorted(by_cat.items())))
    print(f"C1 unnamed: retained={len(ret['unnamed'])} "
          f"fresh={len(fresh['unnamed'])} hashes-common="
          f"{len(ret['unnamed'].keys() & fresh['unnamed'].keys())} "
          f"retained-only={ret_only_hash} fresh-only={fresh_only_hash}")
    report["c1"] = {"retained": {k: v for k, v in ret.items()
                                 if k != "named"},
                    "fresh": {k: v for k, v in fresh.items()
                              if k != "named"},
                    "delta_counts": delta_counts,
                    "changed_by_category": by_cat,
                    "unnamed_common": len(ret["unnamed"].keys()
                                          & fresh["unnamed"].keys()),
                    "rows": c1_rows}

    # -- E1: excel txt validation (both archives) -----------------------
    e1_rows = []
    verdict_counts: dict[str, dict[str, int]] = {}
    for label, cen in (("fresh", fresh), ("retained", ret)):
        arch = mpq.MpqArchive(
            open(cen["path"], "rb"), cen["path"])
        vcounts: dict[str, int] = {}
        for name in sorted(n for n in cen["named"]
                           if cen["named"][n]["category"] == "excel-txt"):
            he = arch.find_hash(name)
            data = arch.read_block(arch.blocks[he.block_index], name)
            shape = validate_excel(data)
            digest = sha256(data)
            if digest in full_hashes:
                src = "patcher-full"
            elif digest in base_hashes:
                src = "1.14b-layer"
            else:
                matched, _first = replay.resolve(name, digest)
                src = f"search-order:{matched}" if matched \
                    else "unverified-source"
            if shape["decode"] or shape["nuls"]:
                verdict = "CORRUPT"
            elif shape["ragged"]:
                verdict = "RETAIL-SHAPE" if src != "unverified-source" \
                    else "SUSPECT"
            else:
                verdict = "OK"
            vcounts[verdict] = vcounts.get(verdict, 0) + 1
            e1_rows.append({
                "archive": label, "name": name, "sha256": digest,
                "fsize": len(data), "source": src, "verdict": verdict,
                "lines": shape["lines"], "header_cols": shape["header_cols"],
                "ragged_count": len(shape["ragged"]),
                "ragged_detail": "; ".join(f"L{i}:{c}" for i, c in
                                           shape["ragged"][:6]),
                "nuls": shape["nuls"], "bare_lf": shape["bare_lf"],
                "trailing_crlf": shape["trailing_crlf"],
                "decode_error": shape["decode"] or "",
            })
        verdict_counts[label] = vcounts
        bad = vcounts.get("CORRUPT", 0) + vcounts.get("SUSPECT", 0)
        print(f"E1 {label}: {sum(vcounts.values())} excel-txt -> " +
              ", ".join(f"{k}={v}" for k, v in sorted(vcounts.items())) +
              ("" if label == "retained" else
               ("" if not bad else "  <-- FRESH FAIL")))
        if label == "fresh":
            ok &= bad == 0
    report["e1"] = {"verdicts": verdict_counts, "rows": e1_rows}

    # -- outputs ---------------------------------------------------------
    out_dir = args.out or os.path.join(dest, "verify")
    os.makedirs(out_dir, exist_ok=True)
    report["verdict"] = "PASS" if ok else "FAIL"
    json_path = os.path.join(out_dir, "g1_report.json")
    with open(json_path, "w", encoding="utf-8") as fh:
        json.dump(report, fh, indent=1)
    print(f"json: {json_path}")

    def write_tsv(path: str, cols: list[str], rows: list[dict]) -> None:
        with open(path, "w", encoding="utf-8", newline="") as fh:
            fh.write("\t".join(cols) + "\n")
            for row in rows:
                fh.write("\t".join(str(row[c]) for c in cols) + "\n")

    tsv_members = os.path.join(out_dir, "g1_members.tsv")
    write_tsv(tsv_members,
              ["name", "delta", "category", "ret_fsize", "fresh_fsize",
               "ret_sha256", "fresh_sha256", "fresh_in_114b"],
              c1_rows)
    print(f"tsv : {tsv_members} ({len(c1_rows)} rows)")
    tsv_excel = os.path.join(out_dir, "g1_excel_validation.tsv")
    write_tsv(tsv_excel,
              ["archive", "name", "verdict", "source", "lines",
               "header_cols", "ragged_count", "ragged_detail", "nuls",
               "bare_lf", "trailing_crlf", "fsize", "sha256", "decode_error"],
              e1_rows)
    print(f"tsv : {tsv_excel} ({len(e1_rows)} rows)")
    print(f"G1 VERIFY: {report['verdict']}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
