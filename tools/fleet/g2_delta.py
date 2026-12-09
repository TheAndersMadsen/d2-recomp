#!/usr/bin/env python3
"""g2_delta.py — PROVENANCE_114D gap G2(a): apply the 1.14d delta chains.

Runs the delta pass that tools/intake.py skipped, now that the BNUpdate
delta program decoder exists (tools/mpq.py bsdelta_apply, recovered from
the patcher's own apply code — see docs/fleet/PROVENANCE_114D_G2.md).

Supports two mutually exclusive base-universe modes:
  1. Tome / G1-fresh mode (--fresh FRESH_DIR):
     READ-ONLY inputs:
       --pack   the external 1.14d pack (patcher EXEs hash-pinned; the LoD
                1.14b Installer Tome supplies the old patch_d2.mpq)
       --fresh  the clean G1 re-extraction tree priv/game/1.14d/reextract-*/
                (its 10 data MPQs are the 1.00-era delta-source universe; its
                rebuilt patch_d2.mpq is the before-picture)
     WRITES (only under --out, a NEW directory, never the fresh tree):
       decoded/<target path>   re-derived delta-terminal members whose bytes
                               differ from the before-picture (the healed set)
       G2_DELTA_REPORT.json    per-target provenance, every chain step, decode
                               oracles, and the before/after census

  2. Retail CD base mode (--cd-dir CD_DIR [--build-patch OUT_MPQ]):
     READ-ONLY inputs:
       --pack    directory containing the 1.14d patcher EXEs (hash-pinned)
       --cd-dir  directory holding the 10 retail CD data MPQs (either CD disc
                 subdirs install/D2DATA.MPQ, play/D2CHAR.MPQ,
                 cinematics/D2VIDEO.MPQ, lod/D2EXP.MPQ, ... or flat lowercase
                 d2data.mpq, ...)
     WRITES (only under --out, and --build-patch if specified):
       PATCH_D2_FROM_CD_REPORT.json  per-target resolution, dual-chain
                                     convergence audit, G1/G2 pin comparison,
                                     Excel mechanical validation, archive info
       patch_d2.mpq                  (when --build-patch is passed) assembled
                                     1.14d patch layer via mpq.build_mpq,
                                     case-insensitively deduplicated with
                                     (listfile) and readback-verified

Chain rules mirror BNUpdate's CRC dispatch: lines apply in patch.lst
order (classic first, LoD second); a FULL payload sets the content; a
DELTA applies only when its (src_crc32, src_size) matches the current
content or a base-universe copy (in tome mode: old patch_d2, then the data
MPQs in D2 search order; in CD mode: the 10 retail CD data MPQs in D2 search
order); a delta with no matching source is INAPPLICABLE — the native patcher
skips it, so it does not taint the result.

Usage:
  python3 tools/fleet/g2_delta.py --pack PACK_DIR --fresh FRESH_DIR \\
      --out priv/game/1.14d/delta-2026-10-15
  python3 tools/fleet/g2_delta.py --pack PACK_DIR --cd-dir /data/d2-recomp-priv/cd \\
      --out build/w93-114d/patch/out --build-patch build/w93-114d/patch/out/patch_d2.mpq
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import os
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "fleet"))

import intake  # noqa: E402  (patch.lst parsing, source order)
import mpq     # noqa: E402  (clean-room reader + bsdelta_apply + build_mpq)
from g1_verify import PIN_CLASSIC, PIN_LOD, validate_excel  # noqa: E402

DATA_MPQS = ["d2char.mpq", "d2data.mpq", "d2music.mpq", "d2sfx.mpq",
             "d2speech.mpq", "d2video.mpq", "d2exp.mpq", "d2xmusic.mpq",
             "d2xtalk.mpq", "d2xvideo.mpq"]
# D2 search order for data files (patch layer first) — the order BNUpdate's
# base universe resolves in, and the order intake.SourceIndex used.
SOURCE_MPQ_ORDER = ["d2exp.mpq", "d2data.mpq", "d2char.mpq", "d2sfx.mpq",
                    "d2speech.mpq", "d2music.mpq", "d2video.mpq",
                    "d2xmusic.mpq", "d2xtalk.mpq", "d2xvideo.mpq"]
# Retail CD subdirectory layout under /data/d2-recomp-priv/cd/.
CD_SUBDIR_MAP = {
    "d2data.mpq": os.path.join("install", "D2DATA.MPQ"),
    "d2sfx.mpq": os.path.join("install", "D2SFX.MPQ"),
    "d2speech.mpq": os.path.join("install", "D2SPEECH.MPQ"),
    "d2char.mpq": os.path.join("play", "D2CHAR.MPQ"),
    "d2music.mpq": os.path.join("play", "D2MUSIC.MPQ"),
    "d2video.mpq": os.path.join("cinematics", "D2VIDEO.MPQ"),
    "d2exp.mpq": os.path.join("lod", "D2EXP.MPQ"),
    "d2xmusic.mpq": os.path.join("lod", "D2XMUSIC.MPQ"),
    "d2xtalk.mpq": os.path.join("lod", "D2XTALK.MPQ"),
    "d2xvideo.mpq": os.path.join("lod", "D2XVIDEO.MPQ"),
}
DEFAULT_G1_TSV = os.path.join(
    REPO_ROOT, "docs", "fleet", "PROVENANCE_114D_G1_members.tsv")


def log(msg):
    print(msg, flush=True)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def resolve_cd_mpqs(cd_dir: str) -> dict[str, str]:
    """Locate all 10 retail CD data MPQs under cd_dir (disc-subdir or flat)."""
    found: dict[str, str] = {}
    missing = []
    for name in DATA_MPQS:
        candidates = [
            os.path.join(cd_dir, CD_SUBDIR_MAP[name]),
            os.path.join(cd_dir, name),
            os.path.join(cd_dir, name.upper()),
        ]
        hit = next((p for p in candidates if os.path.isfile(p)), None)
        if hit is None:
            missing.append(f"{name} (tried {CD_SUBDIR_MAP[name]} / {name})")
        else:
            found[name] = hit
    if missing:
        raise SystemExit(f"cd-dir {cd_dir} missing MPQ(s): {', '.join(missing)}")
    return found


def load_cd_universe(cd_dir: str):
    """Return (universe_fn, cd_paths) backed by the 10 retail CD data MPQs."""
    cd_paths = resolve_cd_mpqs(cd_dir)
    data_archs = {}
    for name in DATA_MPQS:
        with open(cd_paths[name], "rb") as fh:
            data_archs[name] = mpq.MpqArchive(fh, name)

    def universe(path):
        out = []
        for name in SOURCE_MPQ_ORDER:
            try:
                out.append((name, data_archs[name].read(path)))
            except mpq.MpqError:
                continue
        return out

    return universe, cd_paths


def load_universe(fresh, pack):
    """(universe_copies, before_members) for one target path.

    universe_copies: [(label, bytes)] in D2 search order — the old 1.14b
    patch_d2.mpq first, then the fresh tree's data MPQs (the 1.00-era
    tome copies the G1 run verified). before_members: the fresh rebuilt
    patch_d2.mpq's named members (the before-picture bytes).
    """
    tome = mpq.MpqArchive(
        open(os.path.join(pack, intake.TOME_LOD), "rb"), "lod-tome")
    he = tome.find_hash("Common\\patch_d2.mpq")
    if he is None or he.block_index >= 0xFFFFFF00:
        raise SystemExit("LoD tome: Common\\patch_d2.mpq not found")
    blob = tome.read_block(tome.blocks[he.block_index], "Common\\patch_d2.mpq")
    del tome
    old_pd2 = mpq.MpqArchive(blob, "patch_d2@1.14b")

    data_archs = {}
    for name in DATA_MPQS:
        path = os.path.join(fresh, name)
        if not os.path.isfile(path):
            raise SystemExit(f"fresh tree missing {name}")
        data_archs[name] = mpq.MpqArchive(open(path, "rb"), name)

    def universe(path):
        out = []
        try:
            out.append(("patch_d2@1.14b", old_pd2.read(path)))
        except mpq.MpqError:
            pass
        for name in SOURCE_MPQ_ORDER:
            try:
                out.append((name, data_archs[name].read(path)))
            except mpq.MpqError:
                continue
        return out

    fresh_pd2 = mpq.MpqArchive(
        open(os.path.join(fresh, "patch_d2.mpq"), "rb"), "fresh-patch_d2")
    before = {}
    for name, block in fresh_pd2.files():
        if name.startswith(("block ", "(")):
            continue
        try:
            # MPQ name lookup is case-insensitive; key the before-picture
            # the same way (patch.lst casing differs from revert.lst)
            before[name.lower()] = fresh_pd2.read_block(block, name)
        except (mpq.MpqError, NotImplementedError) as exc:
            before[name.lower()] = None
            log(f"   before-picture read failed for {name}: {exc}")
    return universe, before


def _audit_dual_chain_and_sources(patch_data, universe):
    """Audit all delta payloads against universe and classic-vs-LoD convergence."""
    ci_ordered: dict[str, list[tuple[str, str, str]]] = {}
    for tag in ("classic", "LoD"):
        for lineno, target, flat in patch_data[tag][0]:
            ci_ordered.setdefault(target.lower(), []).append(
                (f"{tag}:L{lineno}", flat, target))

    # 1. Direct source-match census across all delta payloads
    source_mpq_counts: dict[str, int] = {}
    delta_payload_total = 0
    delta_payload_matched = 0
    unmatched_deltas = []
    for tag in ("classic", "LoD"):
        lines, _bad, headers = patch_data[tag]
        flat_target = {flat: (lineno, target) for lineno, target, flat in lines}
        for flat, hdr in sorted(headers.items()):
            if hdr.is_full:
                continue
            delta_payload_total += 1
            lineno, target = flat_target.get(flat, (0, flat))
            hit = None
            for label, data in universe(target):
                if (len(data) == hdr.src_size
                        and (zlib.crc32(data) & 0xFFFFFFFF) == hdr.src_crc32):
                    hit = label
                    break
            if hit is not None:
                delta_payload_matched += 1
                source_mpq_counts[hit] = source_mpq_counts.get(hit, 0) + 1
            else:
                unmatched_deltas.append({
                    "where": f"{tag}:L{lineno}",
                    "flat": flat,
                    "target": target,
                    "src_crc32": f"{hdr.src_crc32:08x}",
                    "src_size": hdr.src_size,
                    "result_size": hdr.result_size,
                })

    # 2. Classic-vs-LoD independent convergence for targets present in both
    overlap_mpq_identical = 0
    overlap_loose_identical = 0
    overlap_mpq_divergent = []
    overlap_loose_divergent = []
    dual_decode_failures = []
    for key, steps in sorted(ci_ordered.items()):
        tags = {w.split(":")[0] for w, _f, _t in steps}
        if tags != {"classic", "LoD"}:
            continue
        res = {}
        for tag in ("classic", "LoD"):
            cur = None
            orig = None
            for where, flat, tname in steps:
                if not where.startswith(tag + ":"):
                    continue
                hdr = patch_data[tag][2].get(flat)
                if hdr is None:
                    continue
                if hdr.is_full:
                    if len(hdr.payload) == hdr.result_size:
                        cur = hdr.payload
                        orig = f"{where}:{flat}:full"
                else:
                    cands = ([("current", cur)] if cur is not None else []) + universe(tname)
                    match = next(
                        ((l, d) for l, d in cands
                         if d is not None
                         and len(d) == hdr.src_size
                         and (zlib.crc32(d) & 0xFFFFFFFF) == hdr.src_crc32),
                        None)
                    if match is not None:
                        try:
                            cur = mpq.bsdelta_apply(match[1], hdr.payload,
                                                    hdr.result_size)
                            orig = f"{where}:{flat}:delta({match[0]})"
                        except mpq.MpqError as exc:
                            dual_decode_failures.append(f"{where} {tname}: {exc}")
            if cur is not None:
                res[tag] = (cur, orig)
        if "classic" in res and "LoD" in res:
            c_bytes, c_orig = res["classic"]
            l_bytes, l_orig = res["LoD"]
            if c_bytes == l_bytes:
                if "\\" in steps[0][2]:
                    overlap_mpq_identical += 1
                else:
                    overlap_loose_identical += 1
            else:
                rec = {"target": steps[0][2], "classic": c_orig,
                       "classic_sha256": sha256(c_bytes),
                       "LoD": l_orig, "LoD_sha256": sha256(l_bytes)}
                if "\\" in steps[0][2]:
                    overlap_mpq_divergent.append(rec)
                else:
                    overlap_loose_divergent.append(rec)

    return {
        "delta_payloads_total": delta_payload_total,
        "delta_payloads_matched_in_cd": delta_payload_matched,
        "source_mpq_counts": source_mpq_counts,
        "unmatched_deltas": unmatched_deltas,
        "overlap_mpq_identical": overlap_mpq_identical,
        "overlap_loose_identical": overlap_loose_identical,
        "overlap_mpq_divergent": overlap_mpq_divergent,
        "overlap_loose_divergent": overlap_loose_divergent,
        "dual_decode_failures": dual_decode_failures,
    }


def _dedupe_mpq_members(ordered, finals):
    """Case-insensitively deduplicate MPQ targets into canonical (name -> bytes).

    Preserves the first-seen casing (matching PROVENANCE_114D_G1_members.tsv).
    If a case-variant pair ever disagreed, later (LoD) bytes win and the
    discrepancy is reported.
    """
    canonical_name: dict[str, str] = {}
    members: dict[str, bytes] = {}
    case_variants: list[dict] = []
    case_mismatches: list[dict] = []
    for target in ordered:
        if "\\" not in target or target not in finals:
            continue
        key = target.lower()
        data = finals[target]
        if key not in canonical_name:
            canonical_name[key] = target
            members[target] = data
        else:
            prev_name = canonical_name[key]
            same = (members[prev_name] == data)
            rec = {"canonical": prev_name, "variant": target,
                   "byte_identical": same, "size": len(data),
                   "sha256": sha256(data)}
            case_variants.append(rec)
            if not same:
                case_mismatches.append(rec)
                members[prev_name] = data
    return members, case_variants, case_mismatches


def _compare_g1_tsv(members: dict[str, bytes], g1_tsv_path: str,
                    targets: dict, lod_only: bool = False) -> dict | None:
    if not g1_tsv_path or not os.path.isfile(g1_tsv_path):
        return None
    g1_rows: dict[str, dict] = {}
    with open(g1_tsv_path, encoding="utf-8") as fh:
        for row in csv.DictReader(fh, delimiter="\t"):
            if row.get("fresh_sha256"):
                g1_rows[row["name"].lower()] = row
    matched = 0
    matched_114b = 0
    diffs = []
    only_cd = []
    chars_dcc_overrides = 0
    member_by_lower = {k.lower(): (k, v) for k, v in members.items()}
    for low, (name, data) in sorted(member_by_lower.items()):
        norm = low.replace("/", "\\")
        if norm.startswith("data\\global\\chars\\") and norm.endswith(".dcc"):
            chars_dcc_overrides += 1
        if low not in g1_rows:
            only_cd.append(name)
            continue
        g1 = g1_rows[low]
        got = sha256(data)
        if got == g1["fresh_sha256"]:
            matched += 1
            if g1.get("fresh_in_114b") == "True":
                matched_114b += 1
        else:
            tinfo = targets.get(name) or {}
            diffs.append({
                "name": name,
                "status": tinfo.get("status"),
                "origin": tinfo.get("origin"),
                "cd_size": len(data),
                "cd_sha256": got,
                "g1_fresh_size": int(g1["fresh_fsize"]),
                "g1_fresh_sha256": g1["fresh_sha256"],
                "g1_in_114b": g1.get("fresh_in_114b") == "True",
            })
    only_g1 = [row["name"] for low, row in sorted(g1_rows.items())
               if low not in member_by_lower]
    g1_114b_members = sum(1 for row in g1_rows.values()
                          if row.get("fresh_in_114b") == "True")
    return {
        "lod_only": lod_only,
        "g1_tsv": g1_tsv_path,
        "g1_fresh_members": len(g1_rows),
        "g1_114b_members": g1_114b_members,
        "cd_members": len(members),
        "match_g1_fresh": matched,
        "matched_114b_in_g1": matched_114b,
        "diff_g1_fresh": len(diffs),
        "chars_dcc_overrides": chars_dcc_overrides,
        "only_in_cd": only_cd,
        "only_in_g1": only_g1,
        "diffs": diffs,
    }


def _validate_excel_members(members: dict[str, bytes], targets: dict) -> dict:
    verdicts: dict[str, int] = {}
    rows = []
    for name, data in sorted(members.items(), key=lambda kv: kv[0].lower()):
        low = name.lower().replace("\\", "/")
        if "/excel/" not in low or not low.endswith(".txt"):
            continue
        shape = validate_excel(data)
        tinfo = targets.get(name, {})
        verified_source = tinfo.get("status") in ("full_payload", "applied")
        if shape["decode"] or shape["nuls"]:
            verdict = "CORRUPT"
        elif shape["ragged"]:
            verdict = "RETAIL-SHAPE" if verified_source else "SUSPECT"
        else:
            verdict = "OK"
        verdicts[verdict] = verdicts.get(verdict, 0) + 1
        rows.append({
            "name": name, "verdict": verdict,
            "status": tinfo.get("status"), "origin": tinfo.get("origin"),
            "lines": shape["lines"], "header_cols": shape["header_cols"],
            "ragged_count": len(shape["ragged"]),
            "ragged_detail": "; ".join(
                f"L{i}:{c}" for i, c in shape["ragged"][:6]),
            "size": len(data), "sha256": sha256(data),
        })
    return {"total": len(rows), "verdicts": verdicts,
            "non_ok": [r for r in rows if r["verdict"] != "OK"]}


def _build_and_verify_patch_mpq(members: dict[str, bytes], out_path: str,
                                readonly: bool) -> dict:
    """Assemble patch_d2.mpq via mpq.build_mpq and verify every member readback."""
    ordered_items = sorted(members.items())
    for name, data in ordered_items:
        low = name.lower().replace("/", "\\")
        if low.startswith("data\\global\\chars\\") and low.endswith(".dcc"):
            if len(data) >= 3 and data[0] == 0x74 and data[2] < 8:
                raise SystemExit(
                    f"assembled patch_d2.mpq refused 1-dir Classic sprite stub: "
                    f"{name} (ndir={data[2]})")
    blob = mpq.build_mpq(ordered_items)
    arch = mpq.MpqArchive(blob, os.path.basename(out_path))
    listfile_he = arch.find_hash("(listfile)")
    if listfile_he is None or listfile_he.block_index >= len(arch.blocks):
        raise SystemExit("assembled patch_d2.mpq missing (listfile)")
    listfile_idx = listfile_he.block_index
    readback_ok = 0
    unnamed = 0
    mismatches = []
    for name, block in arch.files():
        if block.index == listfile_idx:
            continue
        if name.startswith("block "):
            unnamed += 1
            continue
        data = arch.read_block(block, name)
        expected = members.get(name)
        if expected is None or data != expected:
            mismatches.append(name)
        else:
            readback_ok += 1
    if readback_ok != len(members) or unnamed != 0 or mismatches:
        raise SystemExit(
            f"assembled patch_d2.mpq readback FAILED: ok={readback_ok}/"
            f"{len(members)} unnamed={unnamed} mismatches={len(mismatches)}")
    # Also verify lookup by hash for every member + (listfile) lines
    for name, expected in ordered_items:
        if arch.read(name) != expected:
            raise SystemExit(f"assembled patch_d2.mpq hash read FAILED: {name}")
    listfile_lines = [
        line for line in arch.read("(listfile)").decode("latin-1").splitlines()
        if line
    ]
    if len(listfile_lines) != len(members):
        raise SystemExit(
            f"assembled patch_d2.mpq (listfile) line count "
            f"{len(listfile_lines)} != {len(members)}")

    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    tmp_path = f"{out_path}.tmp.{os.getpid()}"
    with open(tmp_path, "wb") as fh:
        fh.write(blob)
    if readonly:
        os.chmod(tmp_path, 0o444)
    os.replace(tmp_path, out_path)
    return {
        "path": out_path,
        "size": len(blob),
        "sha256": sha256(blob),
        "named_members": len(members),
        "total_blocks": len(arch.blocks),
        "unnamed_data_blocks": unnamed,
        "readback_verified": readback_ok,
        "has_listfile": True,
        "listfile_entries": len(listfile_lines),
    }


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--pack", required=True)
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--fresh", help="G1 fresh re-extraction tree (tome mode)")
    src.add_argument("--cd-dir", help="retail CD data MPQ directory (CD mode)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--build-patch", default=None,
                    help="CD mode: assemble patch_d2.mpq at this path")
    ap.add_argument("--pin-classic", default=PIN_CLASSIC,
                    help="expected sha256 of D2Patch_114d.exe")
    ap.add_argument("--pin-lod", default=PIN_LOD,
                    help="expected sha256 of LODPatch_114d.exe")
    ap.add_argument("--g1-tsv", default=None,
                    help="CD mode: G1 members TSV to compare against "
                         "(default: docs/fleet/PROVENANCE_114D_G1_members.tsv; "
                         "pass '' to skip)")
    ap.add_argument("--report-name", default=None,
                    help="report JSON filename inside --out")
    ap.add_argument("--readonly", action="store_true",
                    help="chmod 0444 on written output files")
    args = ap.parse_args(argv)
    pack, fresh, cd_dir, out = args.pack, args.fresh, args.cd_dir, args.out
    cd_mode = cd_dir is not None
    if args.build_patch and not cd_mode:
        ap.error("--build-patch requires --cd-dir")
    os.makedirs(out, exist_ok=True)

    # P1: patcher hash pins (audit P1)
    patcher_info = {}
    for rel, pin in ((intake.PATCH_LOD, args.pin_lod),
                     (intake.PATCH_D2, args.pin_classic)):
        full_p = os.path.join(pack, rel)
        got = sha256_file(full_p)
        status = "MATCH" if got == pin else f"MISMATCH ({got})"
        log(f"P1 {os.path.basename(rel)}: {status}")
        patcher_info[os.path.basename(rel)] = {
            "path": full_p, "size": os.path.getsize(full_p),
            "sha256": got, "pinned": pin, "match": got == pin,
        }
        if got != pin:
            return 1

    # P2: patch.lst chains + wrapped payloads
    patch_data = {}
    for patch_rel in (intake.PATCH_D2, intake.PATCH_LOD):
        tag = "classic" if patch_rel == intake.PATCH_D2 else "LoD"
        lines, bad, headers, _prepatch = intake.read_patch_archive(
            os.path.join(pack, patch_rel), tag)
        patch_data[tag] = (lines, bad, headers)
        n_delta = sum(1 for h in headers.values() if not h.is_full)
        log(f"P2 {tag}: {len(lines)} lines, {len(headers)} payloads "
            f"({n_delta} delta), {len(bad)} corrupt lines")
        if bad:
            return 1    # G1 cleaned these; a reappearance aborts the pass

    # CD-base builds LoD-only (LODPatch_114d.exe); D2Patch_114d.exe ships
    # 1-dir Classic avatar stubs in chars/*.dcc that crash LoD clients.
    tags_for_ordered = ("LoD",) if cd_mode else ("classic", "LoD")
    ordered = {}
    for tag in tags_for_ordered:
        for lineno, target, flat in patch_data[tag][0]:
            ordered.setdefault(target, []).append((f"{tag}:L{lineno}", flat))
    log(f"P2: {len(ordered)} patch.lst targets"
        + (" (LoD-only CD build)" if cd_mode else ""))

    if cd_mode:
        universe, cd_paths = load_cd_universe(cd_dir)
        before = {}
    else:
        universe, before = load_universe(fresh, pack)
        cd_paths = None

    # P4: CRC-dispatched chain walk with delta application
    targets = {}
    finals = {}
    stats = {"full": 0, "delta_applied": 0, "delta_inapplicable": 0,
             "delta_failed": 0, "carryover": 0, "unresolved": 0}
    notes = []
    for target, steps in ordered.items():
        current = None
        origin = None
        history = []
        for where, flat in steps:
            tag = where.split(":")[0]
            hdr = patch_data[tag][2].get(flat)
            if hdr is None:
                stats["delta_inapplicable"] += 1
                history.append({"where": where, "payload": flat,
                                "status": "missing_payload"})
                continue
            if hdr.is_full:
                if len(hdr.payload) != hdr.result_size:
                    stats["delta_failed"] += 1
                    history.append({"where": where, "payload": flat,
                                    "status": "invalid_full_size"})
                    continue
                current = hdr.payload
                origin = f"{where}:{flat}"
                stats["full"] += 1
                history.append({"where": where, "payload": flat,
                                "status": "full_payload"})
                continue
            step = {"where": where, "payload": flat,
                    "src_crc32": f"{hdr.src_crc32:08x}",
                    "src_size": hdr.src_size,
                    "result_size": hdr.result_size}
            # CRC dispatch: current content first, then the base universe
            cands = ([("current", current)] if current is not None else [])
            if current is None:
                cands = universe(target)
            match = next(((l, d) for l, d in cands
                          if d is not None
                          and zlib.crc32(d) & 0xFFFFFFFF == hdr.src_crc32
                          and len(d) == hdr.src_size), None)
            if match is None:
                stats["delta_inapplicable"] += 1
                step["status"] = "inapplicable"
                history.append(step)
                continue
            label, src_bytes = match
            step["source"] = label
            dec_notes = []
            try:
                result = mpq.bsdelta_apply(src_bytes, hdr.payload,
                                           hdr.result_size, dec_notes)
            except mpq.MpqError as exc:
                stats["delta_failed"] += 1
                step["status"] = "decode_failed"
                step["error"] = str(exc)
                history.append(step)
                notes.append(f"{where} {target}: decode failed: {exc}")
                continue
            stats["delta_applied"] += 1
            step["status"] = "applied"
            step["result_crc32"] = f"{zlib.crc32(result) & 0xFFFFFFFF:08x}"
            if dec_notes:
                step["notes"] = dec_notes
                notes.append(f"{where} {target}: {dec_notes}")
            current = result
            origin = f"{where}:{flat}"
            history.append(step)
        if current is None:
            base = universe(target)
            if base:
                current = base[0][1]
                origin = ("cd carryover (search order)" if cd_mode
                          else "1.14b carryover (search order)")
                stats["carryover"] += 1
            else:
                stats["unresolved"] += 1
                targets[target] = {"status": "unresolved", "steps": history}
                notes.append(f"UNRESOLVED target (no full payload, no "
                             f"delta source, no base copy): {target}")
                continue
        final_status = "carryover"
        for h in reversed(history):
            if h.get("status") in ("full_payload", "applied"):
                final_status = h["status"]
                break
        entry = {"status": final_status, "origin": origin,
                 "size": len(current), "sha256": sha256(current),
                 "steps": history}
        if not cd_mode and final_status == "applied":
            fresh_bytes = before.get(target.lower())
            if fresh_bytes is None:
                entry["before"] = "absent-from-fresh-archive"
            else:
                same = fresh_bytes == current
                entry["before_sha256"] = sha256(fresh_bytes)
                entry["before_matches_result"] = same
                if not same:
                    entry["before_is_114b_bytes"] = any(
                        d == fresh_bytes for _l, d in universe(target))
        targets[target] = entry
        finals[target] = current

    # P5: census + artifacts
    delta_terminal = {t: e for t, e in targets.items()
                      if e.get("status") == "applied"}

    if not cd_mode:
        healed = {t: e for t, e in delta_terminal.items()
                  if e.get("before_matches_result") is False}
        proven_same = {t: e for t, e in delta_terminal.items()
                       if e.get("before_matches_result") is True}
        before_114b_healed = sum(1 for e in healed.values()
                                 if e.get("before_is_114b_bytes"))
        log("P5 delta-pass results:")
        log(f"   full payloads won      : {stats['full']}")
        log(f"   delta steps applied    : {stats['delta_applied']}")
        log(f"   delta inapplicable     : {stats['delta_inapplicable']} "
            f"(source version not in any shipped archive)")
        log(f"   delta decode failures  : {stats['delta_failed']}")
        log(f"   1.14b carryover targets: {stats['carryover']}")
        log(f"   unresolved targets     : {stats['unresolved']}")
        log(f"   delta-terminal targets : {len(delta_terminal)} "
            f"({len(proven_same)} already carried the exact delta result, "
            f"{len(healed)} healed)")
        log(f"   healed members that were 1.14b bytes: {before_114b_healed}")

        for target in sorted(healed):
            rel = target.replace("\\", "/")
            path = os.path.join(out, "decoded", rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as fh:
                fh.write(finals[target])

        report = {"schema": 1,
                  "tool": "tools/fleet/g2_delta.py",
                  "decoder": "tools/mpq.py bsdelta_apply (BNUpdate.exe-derived)",
                  "fresh_tree": fresh,
                  "stats": stats,
                  "summary": {
                      "targets": len(ordered),
                      "delta_terminal": len(delta_terminal),
                      "proven_already_correct": len(proven_same),
                      "healed": len(healed),
                      "healed_from_114b_bytes": before_114b_healed,
                  },
                  "notes": notes,
                  "targets": targets}
        report_path = os.path.join(
            out, args.report_name or "G2_DELTA_REPORT.json")
        with open(report_path, "w", encoding="utf-8") as fh:
            json.dump(report, fh, indent=2, sort_keys=True)
            fh.write("\n")
        log(f"P5 wrote {report_path}")
        return 2 if (stats["delta_failed"] or stats["unresolved"]) else 0

    # CD-base mode P5: dual-chain audit, dedupe, G1 comparison, Excel check,
    # optional patch_d2.mpq assembly
    dual_audit = _audit_dual_chain_and_sources(patch_data, universe)
    mpq_members, case_variants, case_mismatches = _dedupe_mpq_members(
        ordered, finals)
    loose_targets = sorted(t for t in finals if "\\" not in t)
    g1_tsv_path = DEFAULT_G1_TSV if args.g1_tsv is None else args.g1_tsv
    g1_cmp = _compare_g1_tsv(mpq_members, g1_tsv_path, targets, lod_only=True)
    excel_check = _validate_excel_members(mpq_members, targets)
    chars_dcc_overrides = sum(
        1 for k in mpq_members
        if k.lower().replace("/", "\\").startswith("data\\global\\chars\\")
        and k.lower().endswith(".dcc")
    )

    log("P5 CD-base delta-pass results (LoD-only):")
    log(f"   patch.lst targets      : {len(ordered)} "
        f"(unique MPQ: {len(mpq_members)}, case-variant pairs: "
        f"{len(case_variants)}, loose: {len(loose_targets)}, "
        f"chars/*.dcc overrides: {chars_dcc_overrides})")
    log(f"   full payloads won      : {stats['full']}")
    log(f"   delta steps applied    : {stats['delta_applied']}")
    log(f"   delta inapplicable     : {stats['delta_inapplicable']}")
    log(f"   delta decode failures  : {stats['delta_failed']}")
    log(f"   CD carryover targets   : {stats['carryover']}")
    log(f"   unresolved targets     : {stats['unresolved']}")
    log(f"   delta-terminal targets : {len(delta_terminal)}")
    log(f"   dual-chain convergence : {dual_audit['overlap_mpq_identical']} "
        f"identical MPQ overlaps, {len(dual_audit['overlap_mpq_divergent'])} "
        f"divergent, {dual_audit['delta_payloads_matched_in_cd']}/"
        f"{dual_audit['delta_payloads_total']} delta sources matched in CD "
        f"({dual_audit['source_mpq_counts']})")
    if g1_cmp is not None:
        log(f"   G1 fresh comparison    : {g1_cmp['match_g1_fresh']}/"
            f"{g1_cmp['cd_members']} LoD MATCH "
            f"(fresh_in_114b==True: {g1_cmp['matched_114b_in_g1']}/"
            f"{g1_cmp['g1_114b_members']}, g1_total={g1_cmp['g1_fresh_members']}), "
            f"{g1_cmp['diff_g1_fresh']} DIFF, "
            f"{g1_cmp['chars_dcc_overrides']} chars/*.dcc overrides "
            f"(only_cd={len(g1_cmp['only_in_cd'])}, "
            f"only_g1={len(g1_cmp['only_in_g1'])})")
    log(f"   Excel txt validation   : {excel_check['total']} files -> "
        f"{excel_check['verdicts']}")

    patch_info = None
    if args.build_patch:
        patch_info = _build_and_verify_patch_mpq(
            mpq_members, args.build_patch, args.readonly)
        log(f"   built patch_d2.mpq     : {patch_info['path']} "
            f"({patch_info['size']:,} B, sha256 {patch_info['sha256']}, "
            f"{patch_info['named_members']} named / "
            f"{patch_info['total_blocks']} blocks, "
            f"0 unnamed, readback {patch_info['readback_verified']}/"
            f"{patch_info['named_members']} OK)")

    cd_sources = {
        name: {
            "path": path,
            "size": os.path.getsize(path),
            "sha256": sha256_file(path),
        }
        for name, path in sorted(cd_paths.items())
    }
    report = {
        "schema": 1,
        "mode": "cd-base",
        "tool": "tools/fleet/g2_delta.py",
        "decoder": "tools/mpq.py bsdelta_apply (BNUpdate.exe-derived)",
        "cd_dir": cd_dir,
        "patchers": patcher_info,
        "cd_sources": cd_sources,
        "stats": stats,
        "summary": {
            "targets": len(ordered),
            "unique_mpq_members": len(mpq_members),
            "case_variant_pairs": len(case_variants),
            "case_variant_mismatches": len(case_mismatches),
            "loose_targets": len(loose_targets),
            "full_terminal": sum(1 for e in targets.values()
                                 if e.get("status") == "full_payload"),
            "delta_terminal": len(delta_terminal),
            "carryover": stats["carryover"],
            "unresolved": stats["unresolved"],
        },
        "dual_chain_audit": dual_audit,
        "case_variants": case_variants,
        "g1_comparison": g1_cmp,
        "excel_validation": excel_check,
        "assembled_patch_d2": patch_info,
        "notes": notes,
        "targets": targets,
    }
    report_name = args.report_name or "PATCH_D2_FROM_CD_REPORT.json"
    report_path = os.path.join(out, report_name)
    tmp_report = f"{report_path}.tmp.{os.getpid()}"
    with open(tmp_report, "w", encoding="utf-8") as fh:
        json.dump(report, fh, indent=2, sort_keys=True)
        fh.write("\n")
    if args.readonly:
        os.chmod(tmp_report, 0o444)
    os.replace(tmp_report, report_path)
    log(f"P5 wrote {report_path}")

    if (patch_info is not None
            and os.path.dirname(os.path.abspath(patch_info["path"]))
            == os.path.abspath(out)):
        sums_path = os.path.join(out, "SHA256SUMS")
        entries = [
            (patch_info["sha256"], os.path.basename(patch_info["path"])),
            (sha256_file(report_path), os.path.basename(report_path)),
        ]
        entries.sort(key=lambda kv: kv[1])
        tmp_sums = f"{sums_path}.tmp.{os.getpid()}"
        with open(tmp_sums, "w", encoding="utf-8") as fh:
            for digest, fname in entries:
                fh.write(f"{digest}  {fname}\n")
        if args.readonly:
            os.chmod(tmp_sums, 0o444)
        os.replace(tmp_sums, sums_path)
        log(f"P5 wrote {sums_path}")

    bad_excel = (excel_check["verdicts"].get("CORRUPT", 0)
                 + excel_check["verdicts"].get("SUSPECT", 0))
    failed = (stats["delta_failed"] or stats["unresolved"]
              or bool(case_mismatches) or bool(dual_audit["dual_decode_failures"])
              or bool(dual_audit["overlap_mpq_divergent"]) or bool(bad_excel))
    return 2 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
