#!/usr/bin/env python3
"""g2_pair_validation.py — PROVENANCE_114D G2(a): the decisive decode
validation against retail ground-truth pairs.

A ground-truth pair is one 1.14d delta payload with BOTH sides known from
retail bytes:

  source -- CRC+size-matched member of the 1.14b installer base MPQs or
            the 1.14b patch_d2.mpq (the bytes BNUpdate's own CRC gate
            dispatches on), and
  result -- the 1.14b patch_d2.mpq member of the delta's target when its
            size equals the wrapper's result_size (the 1.14d chain ends
            on the 1.14b content for every target whose 1.14d output
            legitimately equals the 1.14b file).

For every pair the committed tools/mpq.py bsdelta_apply must reproduce
the retail result bytes exactly; any divergence is reported with its
first differing offset. Read-only over --pack; writes only
G2_PAIR_VALIDATION.json under --out. Exit 0 iff every pair matches.

Usage:
  python3 tools/fleet/g2_pair_validation.py --pack PACK_DIR \
      --out priv/game/1.14d/delta-2026-10-15
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, os.path.join(HERE, "..", "fleet"))

import intake  # noqa: E402  (patch.lst parsing, archive paths)
import mpq     # noqa: E402  (clean-room reader + bsdelta_apply)
from g1_verify import PIN_CLASSIC, PIN_LOD  # noqa: E402  (audit hash pins)

SOURCE_MPQ_ORDER = ["d2exp.mpq", "d2data.mpq", "d2char.mpq", "d2sfx.mpq",
                    "d2speech.mpq", "d2music.mpq", "d2video.mpq",
                    "d2xmusic.mpq", "d2xtalk.mpq", "d2xvideo.mpq"]


def log(msg):
    print(msg, flush=True)


def sha256_file(path):
    with open(path, "rb") as fh:
        return hashlib.sha256(fh.read()).hexdigest()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--pack", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args(argv)
    pack, out = args.pack, args.out
    os.makedirs(out, exist_ok=True)

    # P1: patcher hash pins (same gate as g2_delta)
    for rel, pin in ((intake.PATCH_LOD, PIN_LOD),
                     (intake.PATCH_D2, PIN_CLASSIC)):
        got = sha256_file(os.path.join(pack, rel))
        status = "MATCH" if got == pin else f"MISMATCH ({got})"
        log(f"P1 {os.path.basename(rel)}: {status}")
        if got != pin:
            return 1

    # P2: patch.lst chains + wrapped payloads, per patcher
    mapping = {}          # tag -> flat -> target
    headers = {}          # tag -> flat -> PatchHeader
    targets = set()
    for patch_rel, tag in ((intake.PATCH_D2, "classic"),
                           (intake.PATCH_LOD, "LoD")):
        lines, bad, hdrs, _prepatch = intake.read_patch_archive(
            os.path.join(pack, patch_rel), tag)
        if bad:
            log(f"P2 {tag}: {len(bad)} corrupt patch.lst lines — aborting")
            return 1
        mapping[tag] = {flat: target for lineno, target, flat in lines}
        headers[tag] = hdrs
        targets.update(mapping[tag].values())
        n_delta = sum(1 for h in hdrs.values() if not h.is_full)
        log(f"P2 {tag}: {len(lines)} lines, {len(hdrs)} payloads "
            f"({n_delta} delta)")
    candidates = set(targets)
    cl = mpq.MpqArchive(open(os.path.join(pack, intake.PATCH_D2), "rb"),
                        "classic")
    for line in cl.read("revert.lst").decode("latin-1").split("\r\n"):
        if ";" in line:
            p = line.split(";")[0].strip()
            if p:
                candidates.add(p)

    # P3: the 1.14b known-byte universes (old patch_d2 + the ten base MPQs)
    tome = mpq.MpqArchive(
        open(os.path.join(pack, intake.TOME_LOD), "rb"), "lod-tome")
    he = tome.find_hash("Common\\patch_d2.mpq")
    if he is None or he.block_index >= 0xFFFFFF00:
        raise SystemExit("LoD tome: Common\\patch_d2.mpq not found")
    old_pd2 = mpq.MpqArchive(
        tome.read_block(tome.blocks[he.block_index], "Common\\patch_d2.mpq"),
        "patch_d2@1.14b")

    base_archs = {}
    for tome_rel, names in ((intake.TOME_BASE, intake.BASE_MPQS),
                            (intake.TOME_LOD, intake.LOD_MPQS)):
        t = mpq.MpqArchive(open(os.path.join(pack, tome_rel), "rb"), "tome")
        for name in names:
            base_archs[name] = mpq.MpqArchive(
                t.read("Common\\" + name), name)
        del t

    def pd2_read(name):
        he = old_pd2.find_hash(name)
        if he is None or he.block_index >= 0xFFFFFF00:
            return None
        block = old_pd2.blocks[he.block_index]
        if not (block.flags & mpq.FLAG_EXISTS) or block.fsize == 0:
            return None
        try:
            return old_pd2.read_block(block, name)
        except mpq.MpqError:
            return None

    # P4: build the pairs and run the committed decoder on each
    rows = []
    src_from_pd2 = 0
    src_from_base = 0
    n_deltas = 0
    for tag in ("classic", "LoD"):
        for flat, hdr in headers[tag].items():
            if hdr.is_full:
                continue
            n_deltas += 1
            target = mapping[tag].get(flat)
            src = src_label = None
            if target in candidates:
                d = pd2_read(target)
                if d is not None and len(d) == hdr.src_size and \
                        zlib.crc32(d) & 0xFFFFFFFF == hdr.src_crc32:
                    src, src_label = d, "patch_d2@1.14b"
                    src_from_pd2 += 1
            if src is None:
                for name in SOURCE_MPQ_ORDER:
                    try:
                        d = base_archs[name].read(target)
                    except mpq.MpqError:
                        continue
                    if len(d) == hdr.src_size and \
                            zlib.crc32(d) & 0xFFFFFFFF == hdr.src_crc32:
                        src, src_label = d, name
                        src_from_base += 1
                        break
            res = pd2_read(target) if target in candidates else None
            if src is None or res is None or len(res) != hdr.result_size:
                continue                      # not a ground-truth pair
            row = {"tag": tag, "flat": flat, "target": target,
                   "src_crc32": f"{hdr.src_crc32:08x}",
                   "src_size": hdr.src_size,
                   "result_size": hdr.result_size,
                   "src_label": src_label,
                   "parity": f"{hdr.src_size % 2}/{hdr.result_size % 2}"}
            try:
                got = mpq.bsdelta_apply(src, hdr.payload, hdr.result_size)
            except mpq.MpqError as exc:
                row["match"] = False
                row["error"] = str(exc)
            else:
                if got == res:
                    row["match"] = True
                else:
                    n = min(len(got), len(res))
                    diff = next((i for i in range(n) if got[i] != res[i]), n)
                    row["match"] = False
                    row["first_diff"] = diff
                    row["produced_size"] = len(got)
            rows.append(row)

    matched = sum(1 for r in rows if r["match"])
    log(f"P4: {n_deltas} delta payloads walked, "
        f"{len(rows)} ground-truth pairs "
        f"(sources: patch_d2@1.14b {src_from_pd2}, base MPQs {src_from_base})")
    log(f"    committed bsdelta_apply byte-exact: {matched}/{len(rows)}")
    for r in rows:
        if not r["match"]:
            log(f"    MISMATCH {r['tag']}:{r['flat']} ({r['target']}) "
                f"parity={r['parity']} {r.get('error', r.get('first_diff'))}")

    report = {
        "schema": 1,
        "decoder": "tools/mpq.py bsdelta_apply (BNUpdate.exe-derived)",
        "what": "committed decoder vs retail ground-truth pairs: each "
                "pair's source and expected result are 1.14b retail "
                "bytes; the payload is the shipped 1.14d delta",
        "stats": {"delta_payloads": n_deltas, "pairs": len(rows),
                  "match": matched, "mismatch": len(rows) - matched},
        "pairs": rows,
    }
    path = os.path.join(out, "G2_PAIR_VALIDATION.json")
    with open(path, "w") as fh:
        json.dump(report, fh, indent=1)
    log(f"wrote {path}")
    return 0 if rows and matched == len(rows) else 1


if __name__ == "__main__":
    sys.exit(main())
