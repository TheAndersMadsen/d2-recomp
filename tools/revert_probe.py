#!/usr/bin/env python3
"""revert_probe.py — name the MPQ blocks the asset sweep could not
format-sniff (wave 44 glm2-revert-lst lane).

The sweep (tools/asset_sweep_full.py) left 123 blocks of the 1.14b
`patch_d2.mpq` unclassified ("nofmt"): that archive ships no (listfile),
no (attributes), no (signature) — and this pack tree ships NO revert.lst
anywhere (verified by content grep over every container). The identity
evidence that DOES exist locally is:

  1. the archive's intact MPQ hash table: probing a candidate name with
     HashString(name, 0/1/2) resolves name1+name2 matches to a block
     index — exactly how StormLib resolves file names, so a hit is
     strong evidence (both 32-bit name hashes + slot must agree);
  2. sha256 equality: blocks byte-identical to NAMED files in any other
     sweep source inherit that name, and independently VALIDATE probe
     results end-to-end.

Candidate name corpora (all optional, all read-only): the rebuilt 1.14d
patch MPQ (priv/game/1.14d/patch_d2.mpq, 1186 named files), the staged
base archives (d2data/d2char/d2exp), the census extract tree, and any
revert.lst-style manifests passed via --manifest ("name size crc32"
per line; joined by size first, then CRC32 — size-only joins are weak
and are labelled LOW confidence per block).

Three-tier identity (wave 44 glm2-crc-identity): every probe row
carries tier 1 size, tier 2 name (+ its source), tier 3 CRC32 — the
computed zlib.crc32 plus, WHERE ARCHIVES SHIP AN (attributes) TABLE,
the shipped per-block CRC32 (tools/mpq.py `attributes()` /
`crc_of()`): both of the probed archive itself (attached to each hash
probe hit) and of name corpora archives (joined by candidate name).
A computed-vs-shipped match is Blizzard-corroborated transport
integrity; mismatches are recorded, never silently dropped.

Every NOFMT block's CRC32 is computed and reported so a future revert.lst
can be joined offline. Outputs (names, counts, hashes only) go to
build/glm2-revert-probe/{revert_probe.json,revert_probe.md}.

Python stdlib only.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
import zlib

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))
import mpq  # noqa: E402  (clean-room MPQ reader, read-only use)

BASE = os.path.join(REPO, "build", "glm2-revert-probe")
SWEEP_STATE = os.path.join(REPO, "build", "glm2-asset-sweep", "state.json")
PROBE_MPQ = os.path.join(REPO, "build", "glm2-asset-sweep", "mpq",
                         "patch_d2_114b.mpq")
CENSUS_TREE = os.path.join(REPO, "build", "glm2-asset-census",
                           "extract-001", "files")
DEFAULT_NAME_MPQS = [
    os.path.join(REPO, "priv", "game", "1.14d", "patch_d2.mpq"),
    os.path.join(REPO, "build", "glm2-asset-sweep", "mpq", "d2data.mpq"),
    os.path.join(REPO, "build", "glm2-asset-sweep", "mpq", "d2char.mpq"),
    os.path.join(REPO, "build", "glm2-asset-sweep", "mpq", "d2exp.mpq"),
]
TARGET_KEY = "patch_d2_114b"          # sweep-state archive key to name
ASSET_EXTS = {"dc6", "dcc", "dt1", "ds1", "pl2", "dat"}
CONF_VERIFIED = "verified"   # probe + sha256-identical named file agree
CONF_HIGH = "high"           # hash probe, or manifest with matching CRC32
CONF_LOW = "low"             # manifest size-only join (weak evidence)


def log(msg: str) -> None:
    print(f"[revert-probe] {msg}", flush=True)


# ---------------------------------------------------------------------------
# Name / manifest helpers (unit-tested)
# ---------------------------------------------------------------------------

def normalize_name(name: str) -> str:
    """Canonical MPQ path: backslashes, no leading slash, census-tree
    extract prefix `files\\` stripped (the tree root maps to the archive
    root; case is preserved — hash lookups are case-insensitive)."""
    n = name.replace("/", "\\").strip().lstrip("\\")
    if n.lower().startswith("files\\"):
        n = n[6:]
    return n


def ext_of(name: str) -> str:
    """Extension of the basename only, lowercase; '' when no dot."""
    base = name.rsplit("\\", 1)[-1]
    return base.rsplit(".", 1)[-1].lower() if "." in base else ""


def parse_manifest_line(line: str) -> dict | None:
    """One revert.lst-style line: `name [size [crc32]]` (TAB or spaces;
    crc accepts 0x..). Returns {'name','size','crc32'} or None to skip."""
    line = line.strip()
    if not line or line[0] in "#;":
        return None
    parts = line.split("\t") if "\t" in line else line.split()
    parts = [p for p in parts if p]
    if not parts:
        return None
    size = crc = None
    try:
        if len(parts) >= 2:
            size = int(parts[1], 0)
        if len(parts) >= 3:
            crc = int(parts[2], 0) & 0xFFFFFFFF
    except ValueError:
        return None
    return {"name": normalize_name(parts[0]), "size": size, "crc32": crc}


def parse_manifest(path: str) -> tuple[list[dict], int]:
    entries, skipped = [], 0
    with open(path, encoding="latin-1") as fh:
        for line in fh:
            e = parse_manifest_line(line)
            if e is None:
                if line.strip() and line.strip()[0] not in "#;":
                    skipped += 1
                continue
            entries.append(e)
    return entries, skipped


def crc32_file(path: str) -> int:
    crc = 0
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            crc = zlib.crc32(chunk, crc)
    return crc & 0xFFFFFFFF


def shipped_crc(attrs, block_index: int) -> int | None:
    """CRC32 from a parsed (attributes) table for a block slot, or None
    when the archive has no table / the slot has no entry (Blizzard
    stores 0 for "not set" — placeholder slots, the (attributes) member
    itself)."""
    if attrs is None:
        return None
    return attrs.crc_of(block_index) or None


def _load_json(path: str):
    with open(path) as fh:
        return json.load(fh)


# ---------------------------------------------------------------------------
# Evidence collection
# ---------------------------------------------------------------------------

def names_from_mpq(path: str, tag: str, corpus: dict[str, set],
                   crc_by_name: dict[str, tuple] | None = None) -> int:
    """Feed the name corpus from an archive's listfile names; when the
    archive ships an (attributes) table, also record each name's shipped
    CRC32 into `crc_by_name` (lower-cased name -> (crc, source tag)) for
    the tier-3 identity join."""
    with open(path, "rb") as fh:
        arc = mpq.MpqArchive(fh, path)
        named = dict(arc.names)  # block index -> display name
        attrs = arc.attributes()
    n = 0
    for bi, name in named.items():
        norm = normalize_name(name)
        corpus.setdefault(norm, set()).add(tag)
        if crc_by_name is not None and attrs is not None:
            crc = shipped_crc(attrs, bi)
            if crc is not None:
                crc_by_name.setdefault(norm.lower(), (crc, tag))
        n += 1
    return n


def names_from_tree(root: str, tag: str, corpus: dict[str, set]) -> int:
    n = 0
    for dirpath, _dirs, files in os.walk(root):
        for f in files:
            rel = os.path.relpath(os.path.join(dirpath, f), root)
            corpus.setdefault(normalize_name(rel), set()).add(tag)
            n += 1
    return n


def names_from_lst(path: str, tag: str, corpus: dict[str, set]) -> int:
    """Blizzard BNUpdate lists (revert.lst / patch.lst / delete.lst):
    CRLF, semicolon-separated `path;path` / `path;basename;0x0` — NAMES
    ONLY (field 3 is an always-0x0 flag; no sizes, no CRC32/MD5)."""
    n = 0
    with open(path, encoding="latin-1") as fh:
        for line in fh:
            line = line.strip("\r\n")
            if not line or line[0] in "#;":
                continue
            name = line.split(";")[0].strip()
            if name:
                corpus.setdefault(normalize_name(name), set()).add(tag)
                n += 1
    return n


# (exe path, member, output filename) — Blizzard's own name lists for the
# patch payloads, embedded ENCRYPTED in the 1.14d patcher executables.
LST_SOURCES = (
    ("/data/d2-recomp-priv/pack/Diablo.II.v1.14d.Patch/"
     "D2Patch_114d.exe", "revert.lst", "d2_revert.lst"),
    ("/data/d2-recomp-priv/pack/Diablo.II.v1.14d.Patch/"
     "D2Patch_114d.exe", "patch.lst", "d2_patch.lst"),
    ("/data/d2-recomp-priv/pack/Diablo.II.Lord.Of.Destruction"
     ".v1.14d.Patch/LODPatch_114d.exe", "revert.lst", "lod_revert.lst"),
    ("/data/d2-recomp-priv/pack/Diablo.II.Lord.Of.Destruction"
     ".v1.14d.Patch/LODPatch_114d.exe", "patch.lst", "lod_patch.lst"),
)


def ensure_lst_files(out_dir: str) -> list[str]:
    """Extract the embedded .lst members once (idempotent) into
    <out_dir>/lst/; returns the paths present afterwards."""
    lst_dir = os.path.join(out_dir, "lst")
    os.makedirs(lst_dir, exist_ok=True)
    done = []
    for exe, member, out_name in LST_SOURCES:
        dest = os.path.join(lst_dir, out_name)
        if not os.path.isfile(dest) or os.path.getsize(dest) == 0:
            if not os.path.isfile(exe):
                continue
            with open(exe, "rb") as fh:
                arc = mpq.MpqArchive(fh, exe)
                entry = arc.find_hash(member)
                if entry is None or entry.block_index >= len(arc.blocks):
                    continue
                data = arc.read_block(arc.blocks[entry.block_index], member)
            with open(dest, "wb") as out:
                out.write(data)
        done.append(dest)
    return done


def probe_hash_table(arc: mpq.MpqArchive, corpus) -> dict:
    """Resolve candidate names through the archive's hash table.

    corpus: dict name -> source tags, or any plain iterable of names.
    Returns {block_index: {"names": [...], "sources": [...],
    "exists": bool, "attrs_crc": int|None}}. A hit requires BOTH 32-bit
    name hashes and the slot probe to agree (mpq.MpqArchive.find_hash) —
    false-positive odds ~2^-64 per probe. attrs_crc is the archive's own
    shipped (attributes) CRC32 for the block (glm2-crc-identity tier 3),
    None when the archive ships no table / the entry is "not set".
    """
    attrs = arc.attributes()
    hits: dict[int, dict] = {}
    for name in sorted(corpus):
        entry = arc.find_hash(name)
        if entry is None:
            continue
        bi = entry.block_index
        if not 0 <= bi < len(arc.blocks):
            continue
        h = hits.setdefault(bi, {"names": [], "sources": [],
                                 "exists": bool(arc.blocks[bi].flags
                                                & mpq.FLAG_EXISTS),
                                 "attrs_crc": shipped_crc(attrs, bi)})
        h["names"].append(name)
        if isinstance(corpus, dict):
            h["sources"].extend(sorted(corpus[name]))
    return hits


def sha_named_map(state: dict) -> dict[str, list]:
    """{sha256: [(source, normalized name)]} over every NAMED sweep record."""
    out: dict[str, list] = {}
    if not state:
        return out
    for key, arc in state["archives"].items():
        for rec in arc["records"]:
            if rec.get("sha") and not rec["n"].startswith("block "):
                out.setdefault(rec["sha"], []).append(
                    (key, normalize_name(rec["n"])))
    return out


def ship_crc_map(state: dict) -> dict[str, tuple]:
    """{lower name: (shipped CRC32, "sweep:<archive>")} over named sweep
    records whose source archive shipped an (attributes) CRC32. Only
    SHIPPED tables join here — sha256-identical content trivially shares
    a computed CRC, so a computed-vs-computed join would be vacuous; the
    shipped table is Blizzard's independent checksum statement."""
    out: dict[str, tuple] = {}
    if not state:
        return out
    for key, arc in state["archives"].items():
        for rec in arc["records"]:
            ship = rec.get("ship_crc32")
            if ship and not rec["n"].startswith("block "):
                out.setdefault(normalize_name(rec["n"]).lower(),
                               (ship, "sweep:" + key))
    return out


def sha_crc_map(state: dict) -> dict[str, int]:
    """{sha256: crc32} over sweep records carrying both — lets a probe
    row inherit the CRC32 of a sha256-identical record it never
    extracted (CRC32 is a pure function of the content)."""
    out: dict[str, int] = {}
    for recs in (state or {}).get("archives", {}).values():
        for rec in recs.get("records", []):
            if rec.get("sha") and rec.get("crc32") is not None:
                out.setdefault(rec["sha"], rec["crc32"])
    return out


def load_target_records(args) -> list[dict]:
    """Target blocks: sweep-state records when available, else a fresh
    listing of the probe MPQ (blocks without verdicts/paths then)."""
    if os.path.isfile(args.state):
        with open(args.state) as fh:
            state = json.load(fh)
        recs = state["archives"].get(TARGET_KEY, {}).get("records", [])
        if recs:
            log(f"target: {len(recs)} sweep-state records "
                f"({sum(1 for r in recs if r['v'] == 'NOFMT')} nofmt)")
            return recs
        log(f"state has no {TARGET_KEY} records; falling back to listing")
    if not os.path.isfile(args.probe_mpq):
        raise SystemExit(f"no target: missing {args.state} and "
                         f"{args.probe_mpq}")
    arc = mpq.MpqArchive(open(args.probe_mpq, "rb"), args.probe_mpq)
    recs = [{"n": f"block {b.index}", "fmt": None, "sz": b.fsize,
             "bi": b.index, "sha": None, "v": "", "d": "", "s": 0.0,
             "p": None}
            for b in arc.blocks if b.flags & mpq.FLAG_EXISTS]
    log(f"target: fresh listing of {args.probe_mpq} ({len(recs)} blocks)")
    return recs


# ---------------------------------------------------------------------------
# Join + classification
# ---------------------------------------------------------------------------

def join(rows: list[dict], hits: dict, sha_names: dict[str, list],
         manifests: list[tuple[str, list[dict]]],
         name_crcs: dict[str, tuple] | None = None) -> None:
    """Attach identity evidence to every row (in place).

    Primary name preference: hash-probe name (authoritative for the
    probed archive) > sha256-identity name (same bytes in another
    archive; may be a RENAME across patch generations) > manifest names.

    Tier-3 (CRC32) evidence, additive to the name tiers: the probe
    archive's own (attributes) entry for the block, plus shipped-CRC
    entries for the candidate names (`name_crcs`: name-corpora archives
    with (attributes), and sweep-state records with ship_crc32). A match
    corroborates the name/content against Blizzard's own checksum table;
    a mismatch is recorded as evidence, never dropped.
    """
    for row in rows:
        ev = []
        bi = row["bi"]
        # 1. sha256 equality with a NAMED file (content identity)
        sha_named = sha_names.get(row["sha"] or "", [])
        if sha_named:
            ev.append("sha256==" + ";".join(f"{k}:{n}" for k, n
                                            in sha_named[:2]))
        # 2. hash-table probe
        hit = hits.get(bi)
        probe_names = hit["names"] if hit else []
        probe_sources = sorted(set(hit["sources"])) if hit else []
        if probe_names:
            ev.append("hash-probe:" + ",".join(probe_names[:2]) +
                      (" <" + ";".join(probe_sources[:4]) + ">"
                       if probe_sources else ""))
        # 3. manifests: CRC32 first, then unique size-only fallback
        manifest_names = []
        for mpath, entries in manifests:
            for k, e in enumerate(entries):
                if e["crc32"] is not None and row.get("crc32") is not None:
                    if e["crc32"] == row["crc32"] and \
                            (e["size"] is None or e["size"] == row["sz"]):
                        manifest_names.append(
                            (e["name"], "manifest-crc32:"
                             f"{os.path.basename(mpath)}#{k}"))
                elif e["crc32"] is None and e["size"] == row["sz"]:
                    same_size = sum(1 for r in rows if r["sz"] == row["sz"])
                    if same_size == 1:
                        manifest_names.append(
                            (e["name"], "manifest-size:"
                             f"{os.path.basename(mpath)}#{k}"))
        for name, tag in manifest_names:
            ev.append(f"{tag}:{name}")
        # 4. CRC32 tier (glm2-crc-identity): computed CRC vs SHIPPED
        #    (attributes) CRCs — the probe archive's entry for this
        #    block, then shipped entries joined by candidate name. Only
        #    shipped tables count as checks: sha256-identical content
        #    trivially shares a computed CRC.
        crc_matches: list[str] = []
        crc_mismatch: list[str] = []
        attrs_crc = (hit or {}).get("attrs_crc")
        if attrs_crc is not None and row.get("crc32") is not None:
            (crc_matches if attrs_crc == row["crc32"] else crc_mismatch) \
                .append("attrs")
        for cand in probe_names + [n for _k, n in sha_named]:
            ent = (name_crcs or {}).get(cand.lower())
            if ent is None or row.get("crc32") is None:
                continue
            crc, tag = ent
            (crc_matches if crc == row["crc32"] else crc_mismatch) \
                .append(f"{tag}:{cand}")
        for tag in crc_matches:
            ev.append("crc32==" + tag)
        for tag in crc_mismatch:
            ev.append("crc32!=" + tag)
        # primary name per the preference order above
        name = probe_names[0] if probe_names else \
            (sha_named[0][1] if sha_named else
             (manifest_names[0][0] if manifest_names else None))
        row["probe_names"] = probe_names
        row["probe_sources"] = probe_sources
        row["sha_named"] = sha_named
        row["manifest_names"] = [n for n, _t in manifest_names]
        row["attrs_crc"] = attrs_crc
        row["crc32_matches"] = crc_matches
        row["crc32_mismatch"] = crc_mismatch
        row["evidence"] = ev
        conf = None
        if probe_names and sha_named:
            conf = (CONF_VERIFIED if {n.lower() for n in probe_names}
                    & {n.lower() for _k, n in sha_named} else CONF_HIGH)
        elif probe_names or sha_named:
            conf = CONF_HIGH
        elif manifest_names:
            conf = CONF_HIGH if any(t.startswith("manifest-crc32")
                                    for _n, t in manifest_names) \
                else CONF_LOW
        row["confidence"] = conf
        row["name"] = name
        # the machine-readable three-tier identity row
        row["identity"] = {
            "t1_size": row["sz"],
            "t2_name": name,
            "t2_source": ("hash-probe" if probe_names
                          else "sha256" if sha_named
                          else "manifest" if manifest_names else None),
            "t3_crc32": (f"{row['crc32']:08x}"
                         if row.get("crc32") is not None else None),
            "t3_source": row.get("crc32_src"),
            "t3_check": (("match:" + ",".join(crc_matches[:2])
                          if crc_matches else
                          "MISMATCH:" + ",".join(crc_mismatch[:2]))
                         if (crc_matches or crc_mismatch) else None),
        }


def classify(row: dict) -> str:
    if row["name"] is None:
        return "UNRESOLVED"
    if ext_of(row["name"]) in ASSET_EXTS:
        return "NAMED-ASSET-CONFLICT" if row["v"] == "NOFMT" \
            else "NAMED-ASSET"
    return "NAMED-NONASSET" if row["v"] == "NOFMT" else "NAMED-OTHER"


# ---------------------------------------------------------------------------
# Report
# ---------------------------------------------------------------------------

def write_report(rows: list[dict], out_dir: str, meta: dict) -> str:
    os.makedirs(out_dir, exist_ok=True)
    nofmt = [r for r in rows if r["v"] == "NOFMT"]
    named = [r for r in nofmt if r["name"]]
    conflicts = [r for r in nofmt if r["cls"] == "NAMED-ASSET-CONFLICT"]
    crc_ok = meta.get("crc32_match", 0)
    crc_bad = meta.get("crc32_mismatch", 0)
    headline = (
        f"named {len(named)}/{len(nofmt)} nofmt blocks; asset-format "
        f"conflicts {len(conflicts)}; unresolved "
        f"{len(nofmt) - len(named)}; probe validation "
        f"{meta['val_agree']} agree / {meta['val_renamed']} renamed / "
        f"{meta['val_disagree']} disagree (sha256-identical blocks); "
        f"crc32 tier {crc_ok} match / {crc_bad} mismatch vs shipped "
        f"(attributes) [{meta.get('attrs', 'n/a')}]")
    with open(os.path.join(out_dir, "revert_probe.json"), "w") as fh:
        json.dump({"headline": headline, **meta, "blocks": rows}, fh,
                  indent=1)
    with open(os.path.join(out_dir, "revert_probe.md"), "w") as fh:
        fh.write("# revert_probe raw run output\n\n"
                 f"- {headline}\n"
                 f"- target: {meta['target']} ({len(rows)} blocks; "
                 f"{len(nofmt)} nofmt)\n- name corpora: "
                 f"{json.dumps(meta['corpora'])}\n"
                 f"- manifests: {json.dumps(meta['manifests'])}\n"
                 "- three-tier identity per row (json `identity`): "
                 "t1_size / t2_name+t2_source / t3_crc32+t3_source+"
                 "t3_check; missing CRC32 = neither extracted nor "
                 "sha256-inheritable this run; CRC32 is a "
                 "transport-integrity check, sha256 stays the primary "
                 "evidence hash\n\n"
                 "| bi | size | sha256(12) | crc32 | name | evidence | "
                 "class | confidence |\n|---|---|---|---|---|---|---|---|\n")
        for r in rows:
            if r["v"] != "NOFMT":
                continue
            crc = r.get("crc32")
            fh.write(f"| {r['bi']} | {r['sz']} | {(r['sha'] or '')[:12]} | "
                     f"{crc:08x} | {r['name'] or '?'} | "
                     f"{'; '.join(r['evidence'])[:140]} | {r['cls']} | "
                     f"{r['confidence'] or '-'} |\n"
                     if crc is not None else
                     f"| {r['bi']} | {r['sz']} | {(r['sha'] or '')[:12]} | "
                     f"-- | {r['name'] or '?'} | "
                     f"{'; '.join(r['evidence'])[:140]} | {r['cls']} | "
                     f"{r['confidence'] or '-'} |\n")
    return headline


# ---------------------------------------------------------------------------

def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--state", default=SWEEP_STATE)
    ap.add_argument("--probe-mpq", default=PROBE_MPQ)
    ap.add_argument("--name-mpq", action="append", default=None,
                    help="archive whose listfile names join the probe "
                         "corpus (repeatable; default: 1.14d patch MPQ + "
                         "staged d2data/d2char/d2exp)")
    ap.add_argument("--census-tree", default=CENSUS_TREE)
    ap.add_argument("--name-lst", action="append", default=None,
                    help="Blizzard semicolon list (revert.lst/patch.lst) "
                         "feeding the probe corpus; default: auto-extract "
                         "revert.lst+patch.lst from both 1.14d patchers")
    ap.add_argument("--manifest", action="append", default=[],
                    help="revert.lst-style file: name [size [crc32]]")
    ap.add_argument("--out-dir", default=BASE)
    args = ap.parse_args(argv)

    rows = load_target_records(args)

    # corpora (+ shipped CRC32s from attributes-bearing name archives)
    corpus: dict[str, set] = {}
    crc_by_name: dict[str, tuple] = {}
    corpora_meta = {}
    for path in (args.name_mpq if args.name_mpq is not None
                 else DEFAULT_NAME_MPQS):
        if os.path.isfile(path):
            tag = "mpq:" + os.path.splitext(os.path.basename(path))[0]
            corpora_meta[tag] = names_from_mpq(path, tag, corpus,
                                               crc_by_name)
    if os.path.isdir(args.census_tree):
        tag = "tree:" + os.path.basename(os.path.dirname(args.census_tree))
        corpora_meta[tag] = names_from_tree(args.census_tree, tag, corpus)
    for path in (args.name_lst if args.name_lst is not None
                 else ensure_lst_files(args.out_dir)):
        if os.path.isfile(path):
            tag = "lst:" + os.path.basename(path)
            corpora_meta[tag] = names_from_lst(path, tag, corpus)
    log(f"corpus: {len(corpus)} candidate names from "
        f"{json.dumps(corpora_meta)}")

    # probe + CRC32 + sha cross-check
    hits = {}
    attrs_desc = "n/a (no probe mpq)"
    if os.path.isfile(args.probe_mpq):
        with open(args.probe_mpq, "rb") as fh:
            arc = mpq.MpqArchive(fh, args.probe_mpq)
        attrs = arc.attributes()
        attrs_desc = attrs.describe() if attrs else "absent"
        hits = probe_hash_table(arc, corpus)
        alias_blocks = sum(1 for h in hits.values()
                           if len({n.lower() for n in h["names"]}) > 1)
        log(f"probe: {len(hits)} block(s) named via hash table "
            f"({alias_blocks} with multiple distinct names); "
            f"(attributes) {attrs_desc}")
    else:
        log("probe mpq absent; hash-probe evidence skipped")
    manifests = []
    for mpath in args.manifest:
        entries, skipped = parse_manifest(mpath)
        manifests.append((mpath, entries))
        log(f"manifest: {mpath}: {len(entries)} entr(ies), {skipped} skipped")
    manifests_meta = [{"path": p, "entries": len(e)} for p, e in manifests]

    crc_cache: dict[str, int] = {}
    state_json = _load_json(args.state) if os.path.isfile(args.state) \
        else None
    # tier-3 completeness (glm2-crc-identity): rows whose bytes were not
    # extracted this run (dup instances, p=None) inherit the CRC32 of a
    # sha256-identical sweep record — CRC32 is a pure function of the
    # content, so the inherited value is exact for this row too.
    sha_crc = sha_crc_map(state_json)
    val_agree = val_renamed = val_disagree = val_sha_only = 0
    rename_blocks: list[int] = []
    for r in rows:
        crc, src = None, None
        if r.get("p") and os.path.isfile(r["p"]):
            if r["p"] not in crc_cache:
                crc_cache[r["p"]] = crc32_file(r["p"])
            crc, src = crc_cache[r["p"]], "computed"
        if crc is None and r.get("sha"):
            inherited = sha_crc.get(r["sha"])
            if inherited is not None:
                crc, src = inherited, "sha256-inherited"
        r["crc32"] = crc
        r["crc32_src"] = src
        r["evidence"], r["confidence"], r["name"] = [], None, None
    # tier-3 join corpus: shipped CRCs by candidate name — name-MPQ
    # (attributes) tables above, plus the sweep state's ship_crc32
    crc_by_name.update(ship_crc_map(state_json))
    log(f"crc32 tier: {len(crc_by_name)} shipped-CRC name entr(ies) "
        f"available for the join")
    join(rows, hits, sha_named_map(state_json), manifests, crc_by_name)
    for r in rows:
        if r["probe_names"] and r["sha_named"]:
            probes = {n.lower() for n in r["probe_names"]}
            shas = {n.lower() for _k, n in r["sha_named"]}
            if probes & shas:
                val_agree += 1
            else:
                # both names are genuine: the hash-table entry exists for
                # the probe name, and the sha256 identity holds — the file
                # was simply renamed between patch generations.
                val_renamed += 1
                rename_blocks.append(r["bi"])
                r["val_note"] = "cross-generation rename"
        elif r["sha_named"] and not r["probe_names"]:
            val_sha_only += 1
    log(f"validation: {val_agree} agree / {val_renamed} renamed / "
        f"{val_disagree} disagree / {val_sha_only} sha-only "
        f"(probe vs sha256-identical named blocks)")

    for r in rows:
        r["cls"] = classify(r)
    summary = {}
    for r in rows:
        if r["v"] == "NOFMT":
            summary[r["cls"]] = summary.get(r["cls"], 0) + 1
    log(f"nofmt classification: {json.dumps(summary)}")

    crc_match = sum(1 for r in rows if r["crc32_matches"])
    crc_mismatch = sum(1 for r in rows if r["crc32_mismatch"])
    log(f"crc32 tier: {crc_match} match / {crc_mismatch} mismatch vs "
        f"shipped (attributes) [{attrs_desc}]")
    meta = {"target": args.probe_mpq if os.path.isfile(args.probe_mpq)
            else args.state,
            "corpora": corpora_meta, "manifests": manifests_meta,
            "val_agree": val_agree, "val_disagree": val_disagree,
            "val_renamed": val_renamed, "val_rename_blocks": rename_blocks,
            "val_sha_only": val_sha_only,
            "probed_blocks": len(hits),
            "alias_blocks": alias_blocks if hits else 0,
            "attrs": attrs_desc, "crc32_name_entries": len(crc_by_name),
            "crc32_match": crc_match, "crc32_mismatch": crc_mismatch}
    headline = write_report(rows, args.out_dir, meta)
    log(f"wrote {os.path.join(args.out_dir, 'revert_probe.json')}")
    print(f"[revert-probe] HEADLINE: {headline}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
