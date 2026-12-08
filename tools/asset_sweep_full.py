#!/usr/bin/env python3
"""asset_sweep_full.py — budget-bound decode sweep over the BIG Diablo II
data MPQs (wave 44 glm2-asset-sweep-full lane).

Extends tools/asset_census.py (the 1.14d patch-payload census, 971 files)
to the full listed data archives, under hard budgets:

  - extracted bytes  <= --extract-budget-bytes (default 6 GiB), counting
    staged inner MPQs + newly written candidate files
  - sweep wall time  <= --wall-budget-seconds (default 1500 s = 25 min),
    enforced across ALL phases (stage/list/extract/decode)
  - per-file decode   <= --per-file-timeout   (default 10 s), via the
    census driver's nice + timeout subprocess wrapper

Sources (fixed order = sha256 dedupe ownership; the first archive in this
order that contains a byte-identical file owns the unique decode, later
instances count as `dup`):

  d2data          classic tome `Common\\d2data.mpq`   (staged, listed)
  d2char          classic tome `Common\\d2char.mpq`   (staged, listed)
  d2exp           LoD tome     `Common\\d2exp.mpq`    (staged, listed)
  patch_d2_114b   LoD tome     `Common\\patch_d2.mpq` (3.9 MB, NO listfile:
                  209 unnamed blocks; format sniffed by decoder acceptance,
                  blocks no decoder accepts are counted `nofmt`, non-asset)
  patch_d2_114d   the already-extracted 1.14d patch payload re-census
                  (build/glm2-asset-census/extract-001, from the census
                  lane; 0 new extraction bytes)
  priv_files      priv/game/1.14d/Files re-census (read-only; expected
                  asset-free — 3 uninstaller files)

Candidate selection: `\\.(dc6|dcc|dt1|ds1|pl2)$` plus basename
`pal\\.dat` — the six formats the shipped decoders accept. Audio/video/
speech archives (d2music/d2sfx/d2speech/d2xvideo/d2xmusic/d2xtalk) are out
of scope by brief; `palshift.dat` (2048 B COF shift tables) stays excluded
as in the census.

Label note (wave 44 glm2-dt1-labels): ~33 of run-001's 295 dt1 OK
verdicts are unnamed patch_d2_114b blocks the structural sniffer
accepted as dt1 with ZERO tiles (detail `v=<garbage> tiles=0`) —
sniff-acceptances, not decoded tilesets. Downstream consumers filter by
parsing the detail (e.g. dt1_pixel_tier_test.py sweep_ok_dt1s requires
v=7.6 with tiles >= 1).

Decoding reuses the census pipeline unchanged: the harness compiled from
tests/glm_wave2/asset_census_harness.c over the shipped decoder sources
(same cc command), gated on --self-test, one bounded subprocess per file.
Only hashes, counts, dimensions and decoder error strings are recorded —
no game bytes anywhere in tracked files.

Resumability: all per-file records live in the state JSON (default
build/glm2-asset-sweep/state.json; --state for isolated experiments).
A rerun reuses staged MPQs, extracted files and completed decodes, and
retries only records with no verdict yet. Run subset sweeps either as an
in-order prefix or with a separate --state, so dedupe ownership always
follows the fixed archive order. Reports: sweep.json + sweep.md.

Three-tier identity (wave 44 glm2-crc-identity): every record carries
tier 1 size (`sz`), tier 2 name (`n`; unnamed blocks get their name from
the revert probe), tier 3 CRC32 (`crc32`, zlib.crc32 of the content,
computed in the SAME read pass as the sha256). Where the swept archive
itself ships an `(attributes)` table (d2exp here), the shipped per-block
CRC32 is recorded (`ship_crc32`) and cross-checked (`crc_ok`). sha256
stays the primary evidence hash: CRC32 is a transport-integrity check,
not cryptographic. State fields are additive; the version stays 1 so
older states resume (records missing `crc32` are backfilled on rerun
without re-deciding verdicts or hash ownership).

Python stdlib only.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import sys
import time
import zlib

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))
import mpq  # noqa: E402  (clean-room MPQ reader, read-only use)
import asset_census as census  # noqa: E402  (harness compile/self-test/decode)

BASE = os.path.join(REPO, "build", "glm2-asset-sweep")
PACK = ("/data/d2-recomp-priv/pack")
TOME_CLASSIC = os.path.join(PACK, "Diablo.II.v1.14b", "Installer Tome.mpq")
TOME_LOD = os.path.join(PACK, "Diablo.II.Lord.Of.Destruction.v1.14b",
                        "Installer Tome.mpq")
EXTRACT_001 = os.path.join(REPO, "build", "glm2-asset-census", "extract-001")
PRIV_FILES = os.path.join(REPO, "priv", "game", "1.14d", "Files")

CAND_RX = re.compile(r"\.(?:dc6|dcc|dt1|ds1|pl2)$|(^|\\)pal\.dat$", re.I)
FORMATS = ("dc6", "dcc", "dt1", "ds1", "dat", "pl2")

# Fixed sweep order; also the sha256 dedupe-ownership order.
ARCHIVES = (
    {"key": "d2data", "kind": "mpq", "tome": TOME_CLASSIC,
     "member": "Common\\d2data.mpq"},
    {"key": "d2char", "kind": "mpq", "tome": TOME_CLASSIC,
     "member": "Common\\d2char.mpq"},
    {"key": "d2exp", "kind": "mpq", "tome": TOME_LOD,
     "member": "Common\\d2exp.mpq"},
    {"key": "patch_d2_114b", "kind": "blocks", "tome": TOME_LOD,
     "member": "Common\\patch_d2.mpq"},
    {"key": "patch_d2_114d", "kind": "tree", "root": EXTRACT_001,
     "origin": "priv/game/1.14d/patch_d2.mpq (rebuilt 1.14d) + d2data "
               "pal.dat, pre-extracted by glm2-asset-census (extract-001)"},
    {"key": "priv_files", "kind": "tree", "root": PRIV_FILES,
     "origin": "assembled 1.14d tree Files/ (expected asset-free)"},
)
ARCHIVE_INDEX = {a["key"]: i for i, a in enumerate(ARCHIVES)}

VERDICT_DONE = ("OK", "FAIL", "TIMEOUT")
GIB = 1024 ** 3


def log(msg: str) -> None:
    print(f"[asset-sweep-full] {msg}", flush=True)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_crc32_file(path: str) -> tuple[str, int]:
    """One read pass over a file: sha256 hex + CRC32 (tier 3 identity).

    The census tree is read this way instead of via census.sha256_file so
    the CRC32 comes from the SAME open/read path (no second pass).
    """
    sha = hashlib.sha256()
    crc = 0
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            sha.update(chunk)
            crc = zlib.crc32(chunk, crc)
    return sha.hexdigest(), crc & 0xFFFFFFFF


# ---------------------------------------------------------------------------
# Failure classification. Damage catalog = ONLY the patterns the census
# proved to be damaged/repacked source bytes on real data (DC6 missing
# scanline EOLs -> "rle overrun"; the corrupted frame table -> "truncated
# dc6"). Anything else is NOT assumed damaged; it lands in
# unclassified-error for review (this sweep found decoder-side gaps there).
# ---------------------------------------------------------------------------

DAMAGE_RX = re.compile(r"^err=(rle overrun|truncated dc6)\b", re.I)


def classify(verdict: str, detail: str) -> str:
    if verdict == "TIMEOUT":
        return "decoder-bug-suspect"
    if detail.startswith(("harness ", "malformed harness", "oom")):
        return "decoder-bug-suspect"
    if detail.startswith("extract:"):
        return "extraction-error"
    if DAMAGE_RX.match(detail):
        return "damaged-source-suspect"
    return "unclassified-error"


# ---------------------------------------------------------------------------
# State (resume support)
# ---------------------------------------------------------------------------

def new_state() -> dict:
    # version stays 1: record fields are additive (crc32 / ship_crc32 /
    # crc_ok); older states load and are backfilled in place.
    return {"version": 1,
            "archives": {k["key"]: {"phase": "", "records": []}
                         for k in ARCHIVES},
            "staged_bytes": 0, "extracted_new_bytes": 0}


def load_state(state_path: str) -> dict:
    if os.path.isfile(state_path):
        try:
            with open(state_path) as fh:
                st = json.load(fh)
            if st.get("version") == 1:
                n = sum(len(a["records"]) for a in st["archives"].values())
                log(f"resume: loaded state ({n} records)")
                for key in new_state()["archives"]:
                    st["archives"].setdefault(key, {"phase": "", "records": []})
                return st
        except (OSError, ValueError) as exc:
            log(f"state unreadable ({exc}); starting fresh")
    return new_state()


def save_state(state_path: str, st: dict) -> None:
    os.makedirs(os.path.dirname(state_path), exist_ok=True)
    tmp = state_path + ".tmp"
    with open(tmp, "w") as fh:
        json.dump(st, fh)
    os.replace(tmp, state_path)


class Budgets:
    """Wall-clock + extracted-bytes enforcement across all phases."""

    def __init__(self, wall_seconds: float, extract_bytes: int):
        self.started = time.monotonic()
        self.wall_seconds = wall_seconds
        self.extract_bytes = extract_bytes
        self.stopped_why: str | None = None

    def wall_hit(self) -> bool:
        if time.monotonic() - self.started >= self.wall_seconds:
            if not self.stopped_why:
                self.stopped_why = "wall budget"
            return True
        return False

    def bytes_ok(self, extra: int, account: int) -> bool:
        if account + extra <= self.extract_bytes:
            return True
        if not self.stopped_why:
            self.stopped_why = "extract budget"
        return False


def account_total(st: dict) -> int:
    return st["staged_bytes"] + st["extracted_new_bytes"]


# ---------------------------------------------------------------------------
# Per-archive phases
# ---------------------------------------------------------------------------

def stage_archive(spec: dict, st: dict, budgets: Budgets) -> str | None:
    """Extract the inner MPQ member from its installer tome (idempotent).

    A staged file is trusted only when its sha256 matches the digest
    recorded at extraction time; externally staged files get their digest
    recorded on first encounter (marked as such in the log).
    """
    astate = st["archives"][spec["key"]]
    dest = os.path.join(BASE, "mpq", spec["key"] + ".mpq")
    expect = astate.get("staged_sha256")
    if os.path.isfile(dest) and os.path.getsize(dest) > 0:
        digest = census.sha256_file(dest)
        if expect and digest == expect:
            log(f"{spec['key']}: staged MPQ verified "
                f"({os.path.getsize(dest):,} B)")
            return dest
        if not expect:
            astate["staged_sha256"] = digest
            log(f"{spec['key']}: staged MPQ present "
                f"({os.path.getsize(dest):,} B); digest recorded (was "
                f"staged outside this state)")
            return dest
        log(f"{spec['key']}: staged MPQ digest mismatch; restaging")
    if budgets.wall_hit():
        return None
    with open(spec["tome"], "rb") as fh:
        tome = mpq.MpqArchive(fh, spec["tome"])
    entry = tome.find_hash(spec["member"])
    if entry is None or entry.block_index >= len(tome.blocks):
        raise SystemExit(f"{spec['key']}: member {spec['member']!r} "
                         f"not found in tome")
    block = tome.blocks[entry.block_index]
    if not budgets.bytes_ok(block.fsize, account_total(st)):
        return None
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    data = tome.read_block(block, spec["member"])
    with open(dest, "wb") as out:
        out.write(data)
    st["staged_bytes"] += len(data)
    astate["staged_sha256"] = sha256_bytes(data)
    log(f"{spec['key']}: staged {spec['member']} from tome "
        f"({len(data):,} B)")
    return dest


def fmt_of(name: str) -> str | None:
    ext = os.path.splitext(name)[1].lower().lstrip(".")
    return ext if ext in FORMATS else None


def list_archive(spec: dict, st: dict, staged: str | None) -> None:
    """Enumerate candidates into astate['records'] (resumable)."""
    astate = st["archives"][spec["key"]]
    if astate["phase"] in ("listed", "extracted", "done") \
            and astate["records"]:
        log(f"{spec['key']}: list already done "
            f"({len(astate['records'])} candidates)")
        return
    records: list[dict] = []
    if spec["kind"] in ("mpq", "blocks"):
        assert staged, f"{spec['key']}: staging incomplete"
        with open(staged, "rb") as fh:
            arc = mpq.MpqArchive(fh, spec["key"])
        n_files = 0
        for name, block in arc.files():
            n_files += 1
            if spec["kind"] == "mpq":
                if not CAND_RX.search(name):
                    continue
                disp, fmt = name, fmt_of(name)
            else:
                disp, fmt = name, None  # unnamed blocks: sniffed later
            records.append({"n": disp, "fmt": fmt, "sz": block.fsize,
                            "bi": block.index, "sha": None, "v": "",
                            "d": "", "s": 0.0, "p": None})
        log(f"{spec['key']}: listed {len(records)} candidate(s) of "
            f"{n_files} file entries")
    else:  # tree
        root = spec["root"]
        found = census.find_candidates(root) if os.path.isdir(root) else []
        for path, fmt, size in found:
            records.append({"n": os.path.relpath(path, root), "fmt": fmt,
                            "sz": size, "bi": None, "sha": None, "v": "",
                            "d": "", "s": 0.0, "p": path})
        if not os.path.isdir(root):
            log(f"{spec['key']}: root absent -> 0 candidates")
        else:
            log(f"{spec['key']}: walked tree -> {len(records)} candidate(s)")
    astate["records"] = records
    astate["phase"] = "listed"


def extract_archive(spec: dict, st: dict, staged: str | None,
                    budgets: Budgets, owner: dict) -> None:
    """Hash every candidate; write unique content; mark hash-dups.

    Wave 44 glm2-crc-identity: the SAME read pass also yields each
    record's CRC32 (tier 3 identity), and archives that ship an
    `(attributes)` table add the shipped per-block CRC32 (`ship_crc32`)
    plus the match flag (`crc_ok`). Records already hashed by an older
    state are backfilled in place — verdicts, paths and hash ownership
    are NOT re-decided, only the missing crc32/ship fields are filled.
    """
    astate = st["archives"][spec["key"]]
    pending = [r for r in astate["records"]
               if r["sha"] is None or r.get("crc32") is None]
    if astate["phase"] in ("extracted", "done") and not pending:
        log(f"{spec['key']}: extract already done")
        return
    arc = None
    fh = None
    attrs = None
    if spec["kind"] in ("mpq", "blocks"):
        assert staged
        fh = open(staged, "rb")
        arc = mpq.MpqArchive(fh, spec["key"])
        attrs = arc.attributes()
        log(f"{spec['key']}: (attributes) "
            f"{attrs.describe() if attrs else 'absent'}")
    outdir = os.path.join(BASE, "files", spec["key"])
    my_idx = ARCHIVE_INDEX[spec["key"]]
    if pending:
        what = "crc32-backfilling" \
            if all(r["sha"] is not None for r in pending) \
            else "extracting/hashing"
        log(f"{spec['key']}: {what} {len(pending)} pending candidate(s)")
    for i, rec in enumerate(astate["records"]):
        need_sha = rec["sha"] is None
        need_crc = rec.get("crc32") is None
        need_ship = attrs is not None and rec["bi"] is not None \
            and "ship_crc32" not in rec
        if not (need_sha or need_crc or need_ship):
            continue
        backfill = not need_sha  # verdict/ownership settled by an earlier run
        if budgets.wall_hit() or (
                not backfill and spec["kind"] != "tree"
                and not budgets.bytes_ok(rec["sz"], account_total(st))):
            break
        if need_ship:
            crc_ship = attrs.crc_of(rec["bi"])
            # a zero entry is Blizzard's "not set" (placeholder slots)
            rec["ship_crc32"] = crc_ship or None
        try:
            if spec["kind"] == "tree":
                path = os.path.join(spec["root"], rec["n"])
                digest, crc = sha256_crc32_file(path)
                new_bytes = 0  # pre-extracted by the census lane
                rec["p"] = path
            else:
                name = None if rec["n"].startswith("block ") else rec["n"]
                data = arc.read_block(arc.blocks[rec["bi"]], name)
                digest = sha256_bytes(data)
                crc = zlib.crc32(data) & 0xFFFFFFFF
                new_bytes = 0 if (backfill or digest in owner) else len(data)
                if not backfill and digest not in owner:
                    rel = mpq._sanitize(rec["n"]) \
                        if spec["kind"] == "mpq" \
                        else f"block-{rec['bi']:06d}"
                    dest = os.path.join(outdir, rel)
                    os.makedirs(os.path.dirname(dest), exist_ok=True)
                    with open(dest, "wb") as out:
                        out.write(data)
                    rec["p"] = dest
        except (mpq.MpqError, NotImplementedError, OSError) as exc:
            if not backfill:
                rec["v"], rec["d"] = "EXTRACT-ERR", f"extract: {exc}"
            continue
        rec["sha"] = digest
        rec["crc32"] = crc
        if rec.get("ship_crc32") is not None:
            rec["crc_ok"] = (crc == rec["ship_crc32"])
        if (i + 1) % 500 == 0:
            save_state(STATE_PATH, st)
            log(f"{spec['key']}: {i + 1}/{len(astate['records'])} hashed, "
                f"{st['extracted_new_bytes'] / 1e6:.0f} MB new so far")
        if backfill:
            continue
        prev = owner.get(digest)
        if prev is not None and prev["idx"] <= my_idx:
            rec["v"] = "DUP"
        elif prev is not None:
            # Fixed-order ownership: the earlier-positioned current archive
            # supersedes a claim held by a later archive (subset run).
            old = prev["rec"]
            old["v"] = "DUP"
            old["d"] = f"dup (superseded by {spec['key']})"
            owner[digest] = {"idx": my_idx, "key": spec["key"], "rec": rec}
        else:
            owner[digest] = {"idx": my_idx, "key": spec["key"], "rec": rec}
            st["extracted_new_bytes"] += new_bytes
    if fh is not None:
        fh.close()
    # a backfilled archive keeps its finished phase; only a genuinely
    # incomplete one moves to "extracted" for decode
    if astate["phase"] != "done" and \
            all(r["sha"] is not None for r in astate["records"]):
        astate["phase"] = "extracted"


def decode_archive(spec: dict, st: dict, budgets: Budgets, harness: str,
                   per_file: float, owner: dict) -> None:
    """Decode unique files in fixed order; dups inherit the owner verdict."""
    astate = st["archives"][spec["key"]]
    if astate["phase"] == "done":
        return
    pending = [r for r in astate["records"]
               if r["v"] in ("", "SKIP-BUDGET") and r["p"]]
    if pending:
        log(f"{spec['key']}: decoding {len(pending)} unique file(s)")
    for i, rec in enumerate(astate["records"]):
        if rec["v"] in VERDICT_DONE or rec["v"] in ("EXTRACT-ERR", "DUP",
                                                    "NOFMT"):
            continue
        if budgets.wall_hit() or not rec["p"]:
            if rec["p"]:
                rec["v"] = "SKIP-BUDGET"
                rec["d"] = budgets.stopped_why or "budget"
            continue
        fmt = rec["fmt"]
        if fmt is None:  # unnamed block: sniff by decoder acceptance
            # Strict-structure formats sniff reliably; dat/pl2 are accepted
            # by the decoders for ANY payload of >= their minimum size
            # (d2r_pal_from_dat checks only len >= 768), so sniff them only
            # at the canonical on-disk sizes.
            size = rec["sz"]
            order = ["dc6", "dcc", "dt1", "ds1"]
            if size == 768:
                order.append("dat")
            if size == 443175:  # D2R_PL2_SIZE (runtime/include/d2r/d2pal.h)
                order.append("pl2")
            accepted = None   # (fmt, detail, secs) of the first OK
            tried = None      # (fmt, detail, secs) of the longest attempt
            for cand in order:
                verdict, detail, secs = census.decode_one(
                    harness, cand, rec["p"], per_file, use_nice=True)
                if verdict == "OK":
                    accepted = (cand, detail, secs)
                    break
                if tried is None or secs > tried[2]:
                    tried = (cand, detail, secs)
            if accepted:
                rec["fmt"], rec["v"] = accepted[0], "OK"
                rec["d"] = accepted[1][:200]
                rec["s"] = round(accepted[2], 3)
            else:
                rec["fmt"], rec["v"] = None, "NOFMT"
                rec["d"] = f"sniff: no format accepted (last tried " \
                           f"{tried[0]})"
                rec["s"] = round(tried[2], 3)
        else:
            verdict, detail, secs = census.decode_one(
                harness, fmt, rec["p"], per_file, use_nice=True)
            rec["v"] = verdict
            rec["d"] = detail[:200]
            rec["s"] = round(secs, 3)
        if (i + 1) % 500 == 0:
            log(f"{spec['key']}: decoded {i + 1}/{len(astate['records'])}")
    # Second pass: resolve dups now that all owner verdicts exist.
    for rec in astate["records"]:
        if rec["v"] != "DUP":
            continue
        own = owner.get(rec["sha"] or "")
        own_v = own["rec"]["v"] if own else ""
        if own_v in VERDICT_DONE or own_v == "NOFMT":
            rec["v"] = own_v + "-DUP"
            rec["fmt"] = own["rec"]["fmt"]
            rec["crc32"] = own["rec"].get("crc32")  # identical bytes
            rec["d"] = f"dup of {own['key']}:{own['rec']['n'][-70:]}"
        else:
            rec["v"] = "SKIP-BUDGET"
            rec["d"] = "owner not decoded (budget)"
    if budgets.wall_hit():
        return  # leave the phase open; a resume finishes it
    astate["phase"] = "done"


# ---------------------------------------------------------------------------
# Reports
# ---------------------------------------------------------------------------

def build_report(st: dict, run_dir: str, compiler: str, elapsed: float,
                 budgets: Budgets, interrupted: bool) -> str:
    fmt_agg: dict[str, dict] = {}
    arc_rows, hist, class_hist, examples = [], {}, {}, {}
    uniq = {"ok": 0, "fail": 0, "skip": 0, "nofmt": 0}
    dup_count = 0
    # three-tier identity aggregation (glm2-crc-identity), over ALL
    # records including dups and nofmt blocks
    ident = {"records": 0, "named": 0, "with_size": 0, "with_crc32": 0,
             "three_tier": 0, "ship_crc32": 0, "attrs_ok": 0, "attrs_bad": 0}
    for spec in ARCHIVES:
        recs = st["archives"][spec["key"]]["records"]
        row = {"key": spec["key"], "candidates": len(recs), "uniq": 0,
               "dup": 0, "ok": 0, "fail": 0, "nofmt": 0, "skip": 0,
               "crc32": 0, "ship": 0, "crcok": 0, "crcbad": 0}
        for rec in recs:
            ident["records"] += 1
            named = not rec["n"].startswith("block ")
            has_crc = rec.get("crc32") is not None
            if named:
                ident["named"] += 1
            if rec.get("sz") is not None:
                ident["with_size"] += 1
            if has_crc:
                ident["with_crc32"] += 1
                row["crc32"] += 1
            if named and has_crc and rec.get("sz") is not None:
                ident["three_tier"] += 1
            if rec.get("ship_crc32") is not None:
                ident["ship_crc32"] += 1
                row["ship"] += 1
                if rec.get("crc_ok") is True:
                    ident["attrs_ok"] += 1
                    row["crcok"] += 1
                elif rec.get("crc_ok") is False:
                    ident["attrs_bad"] += 1
                    row["crcbad"] += 1
            v = rec["v"]
            if v == "DUP" or v.endswith("-DUP"):
                row["dup"] += 1
                dup_count += 1
                continue
            if v in ("", "SKIP-BUDGET"):
                row["skip"] += 1
                uniq["skip"] += 1
                continue
            if v == "NOFMT" or v == "NOFMT-DUP":
                row["nofmt"] += 1
                uniq["nofmt"] += 1
                continue
            row["uniq"] += 1
            fmt = rec["fmt"] or "?"
            agg = fmt_agg.setdefault(fmt, {"files": 0, "ok": 0, "fail": 0,
                                           "timeout": 0})
            agg["files"] += 1
            if v == "OK":
                row["ok"] += 1
                uniq["ok"] += 1
                agg["ok"] += 1
            else:
                row["fail"] += 1
                uniq["fail"] += 1
                if v == "TIMEOUT":
                    agg["timeout"] += 1
                else:
                    agg["fail"] += 1
                key = (rec["d"] or v)[:120]
                hist[key] = hist.get(key, 0) + 1
                bucket = classify(v, rec["d"])
                class_hist[bucket] = class_hist.get(bucket, 0) + 1
                if len(examples.setdefault(bucket, [])) < 3:
                    examples[bucket].append(f"{spec['key']}:{rec['n'][-70:]}")
        arc_rows.append(row)
    n_swept = uniq["ok"] + uniq["fail"] + uniq["skip"] + uniq["nofmt"]
    headline = (f"swept {n_swept} files: {uniq['ok']} OK / {uniq['fail']} "
                f"FAIL / {uniq['skip']} skipped (budget); "
                f"{dup_count} duplicate instance(s) deduped by sha256; "
                f"{uniq['nofmt']} block(s) not an asset format (sniffed); "
                f"crc32 identity on {ident['with_crc32']}/"
                f"{ident['records']} records ({ident['three_tier']} "
                f"three-tier rows; {ident['attrs_ok']}/"
                f"{ident['ship_crc32']} attrs-verified)")

    os.makedirs(run_dir, exist_ok=True)
    with open(os.path.join(run_dir, "sweep.json"), "w") as fh:
        json.dump({
            "headline": headline,
            "compiler": compiler,
            "elapsed_seconds": round(elapsed, 1),
            "wall_budget_seconds": budgets.wall_seconds,
            "stopped_why": budgets.stopped_why,
            "interrupted": interrupted,
            "staged_bytes": st["staged_bytes"],
            "extracted_new_bytes": st["extracted_new_bytes"],
            "extract_budget_bytes": budgets.extract_bytes,
            "identity": ident,
            "formats": fmt_agg,
            "archives": arc_rows,
            "failures_top": dict(sorted(hist.items(),
                                        key=lambda kv: -kv[1])[:40]),
            "classification": class_hist,
            "examples": examples,
        }, fh, indent=1)

    md = os.path.join(run_dir, "sweep.md")
    with open(md, "w") as fh:
        fh.write("# asset_sweep_full raw run output\n\n")
        fh.write(f"- {headline}\n- compiler: {compiler}; elapsed: "
                 f"{elapsed:.1f}s of {budgets.wall_seconds:.0f}s wall; "
                 f"stopped: {budgets.stopped_why or 'n/a'}; "
                 f"interrupted: {interrupted}\n")
        fh.write(f"- extracted new: {st['extracted_new_bytes']:,} B "
                 f"(+ staged MPQs {st['staged_bytes']:,} B = "
                 f"{account_total(st):,} B) of budget "
                 f"{budgets.extract_bytes:,} B\n\n")
        fh.write("| archive | candidates | unique | dup | OK | FAIL | "
                 "nofmt | skipped | crc32 | ship | ok | bad |\n"
                 "|---|---|---|---|---|---|---|---|---|---|---|---|\n")
        for row in arc_rows:
            fh.write(f"| {row['key']} | {row['candidates']} | "
                     f"{row['uniq']} | {row['dup']} | {row['ok']} | "
                     f"{row['fail']} | {row['nofmt']} | {row['skip']} | "
                     f"{row['crc32']} | {row['ship']} | {row['crcok']} | "
                     f"{row['crcbad']} |\n")
        fh.write("\nThree-tier identity (glm2-crc-identity): tier 1 size "
                 f"{ident['with_size']}/{ident['records']}, tier 2 name "
                 f"{ident['named']}/{ident['records']} (unnamed blocks are "
                 "named by the revert probe), tier 3 crc32 "
                 f"{ident['with_crc32']}/{ident['records']}; three-tier "
                 f"rows {ident['three_tier']}. Shipped (attributes) CRC32 "
                 f"cross-check: {ident['attrs_ok']} OK / "
                 f"{ident['attrs_bad']} BAD of {ident['ship_crc32']} "
                 "shipped entries. sha256 stays the primary evidence "
                 "hash; CRC32 is a transport-integrity check, not "
                 "cryptographic.\n")
        fh.write("\n| format | files | OK | FAIL | TIMEOUT | rate |\n"
                 "|---|---|---|---|---|---|\n")
        for fmt, agg in fmt_agg.items():
            rate = 100.0 * agg["ok"] / agg["files"]
            fh.write(f"| {fmt} | {agg['files']} | {agg['ok']} | "
                     f"{agg['fail']} | {agg['timeout']} | {rate:.1f}% |\n")
        fh.write("\nLabel note: dt1 OK includes unnamed 1.14b patch "
                 "blocks the structural sniffer accepted with zero tiles "
                 "(detail `v=<garbage> tiles=0`) — sniff-acceptances, "
                 "not decoded tilesets; filter on the detail for "
                 "real-tileset counts.\n")
        fh.write("\n## Failure classification\n\n")
        for bucket, count in sorted(class_hist.items(), key=lambda kv: -kv[1]):
            fh.write(f"- {bucket}: {count} (e.g. "
                     f"{'; '.join(examples.get(bucket, []))})\n")
        fh.write("\n## Failure histogram (top)\n\n")
        for key, count in sorted(hist.items(), key=lambda kv: -kv[1])[:25]:
            fh.write(f"- {count} x `{key}`\n")
    log(f"wrote {os.path.relpath(md, REPO)}")
    return headline


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--compiler", default="gcc", choices=["gcc", "clang"])
    ap.add_argument("--out-dir", default=None,
                    help="report dir (default build/glm2-asset-sweep/run-*)")
    ap.add_argument("--state", default=os.path.join(BASE, "state.json"),
                    help="resume state path (use a separate path for "
                         "experimental subset sweeps)")
    ap.add_argument("--wall-budget-seconds", type=float, default=1500.0,
                    help="total sweep wall budget (default 1500 = 25 min)")
    ap.add_argument("--extract-budget-bytes", type=int, default=6 * GIB,
                    help="extracted-bytes budget (default 6 GiB)")
    ap.add_argument("--per-file-timeout", type=float, default=10.0,
                    help="per-file decode wall (default 10)")
    ap.add_argument("--archives", default=None,
                    help="comma list of archive keys to (re)sweep")
    args = ap.parse_args(argv)
    global STATE_PATH
    STATE_PATH = args.state

    wanted = (args.archives.split(",") if args.archives
              else [k["key"] for k in ARCHIVES])
    unknown = [k for k in wanted if k not in ARCHIVE_INDEX]
    if unknown:
        raise SystemExit(f"unknown archive key(s): {unknown}")
    if len(wanted) > 1 and wanted != [k["key"] for k in ARCHIVES]:
        raise SystemExit("subset sweeps must be an in-order prefix of the "
                         "archive list (or use a separate --state)")

    st = load_state(STATE_PATH)
    os.makedirs(BASE, exist_ok=True)
    run_dir = args.out_dir or os.path.join(
        BASE, time.strftime("run-%Y%m%d-%H%M%S"))

    # Census pipeline gate: compile the shared harness + self-test.
    os.makedirs(run_dir, exist_ok=True)
    harness = os.path.join(run_dir, "asset_census_harness")
    census.compile_harness(args.compiler, harness)
    census.run_self_test(harness)

    budgets = Budgets(args.wall_budget_seconds, args.extract_budget_bytes)
    owner: dict[str, dict] = {}
    # Rebuild hash ownership from surviving state (fixed archive order so
    # dedupe ownership always matches the documented sweep order).
    for key in ARCHIVE_INDEX:
        for rec in st["archives"][key]["records"]:
            if rec["sha"] and rec["sha"] not in owner \
                    and not rec["v"].endswith("-DUP") and rec["v"] != "DUP":
                owner[rec["sha"]] = {"idx": ARCHIVE_INDEX[key], "key": key,
                                     "rec": rec}

    interrupted = False
    started = time.monotonic()
    try:
        for spec in ARCHIVES:
            if spec["key"] not in wanted:
                continue
            if budgets.wall_hit():
                break
            staged = None
            if spec["kind"] in ("mpq", "blocks"):
                staged = stage_archive(spec, st, budgets)
                if staged is None:
                    log(f"{spec['key']}: staging skipped (budget); archive "
                        f"not swept this run")
                    continue
            save_state(STATE_PATH, st)
            list_archive(spec, st, staged)
            save_state(STATE_PATH, st)
            extract_archive(spec, st, staged, budgets, owner)
            save_state(STATE_PATH, st)
            decode_archive(spec, st, budgets, harness,
                           args.per_file_timeout, owner)
            save_state(STATE_PATH, st)
    except KeyboardInterrupt:
        interrupted = True
        log("interrupted; state saved (rerun to resume)")
    elapsed = time.monotonic() - started
    save_state(STATE_PATH, st)
    headline = build_report(st, run_dir, args.compiler, elapsed, budgets,
                            interrupted)
    log(f"budgets: wall {elapsed:.1f}/{args.wall_budget_seconds:.0f}s; "
        f"extracted new {st['extracted_new_bytes'] / 1e6:.0f} MB + staged "
        f"{st['staged_bytes'] / 1e6:.0f} MB = "
        f"{account_total(st) / 1e6:.0f} MB of "
        f"{args.extract_budget_bytes / GIB:.0f} GiB; stopped_why="
        f"{budgets.stopped_why or 'n/a'}")
    log(headline)
    return 0


if __name__ == "__main__":
    sys.exit(main())
