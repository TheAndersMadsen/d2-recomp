#!/usr/bin/env python3
r"""intake.py — assemble and audit a candidate Diablo II LoD install tree.

Usage: python3 tools/intake.py <pack_dir> <dest_dir>

Sources (all read-only):
  <pack>/Diablo.II.v1.14b/Installer Tome.mpq                      (base game)
  <pack>/Diablo.II.Lord.Of.Destruction.v1.14b/Installer Tome.mpq  (LoD)
  <pack>/Diablo.II.v1.14d.Patch/D2Patch_114d.exe                  (1.14d patch)
  <pack>/Diablo.II.Lord.Of.Destruction.v1.14d.Patch/LODPatch_114d.exe

Produced layout (candidate directory under ignored priv/ or build/):
  *.mpq                 the 10 data MPQs, extracted from the installer tomes
  patch_d2.mpq          REBUILT: 1.14b patch_d2.mpq carried over, overlaid
                        with every patch.lst target we resolved (BNUpdate
                        deletes and rebuilds patch_d2.mpq; so do we)
  Game.exe              1.14d monolith (full payload from the LoD patch;
                        the classic patch's Game.exe is applied first and
                        overridden — LoD patch wins on conflict)
  binkw32.dll, SmackW32.dll, ijl11.dll, SystemSurvey.exe,
  BlizzardError.exe     1.14d versions from patch.lst loose-file lines
  Diablo II.exe, D2.LNG                    1.14b launchers (not patched)
  BNUpdate.exe, Patch.txt                  extracted per patch prepatch.lst
  Files/Win32/Uninstall/...                uninstaller support (tome)
  MANIFEST.txt          path<TAB>size<TAB>sha256 of every produced file
  INTAKE_REPORT.json    per-file and per-target provenance and uncertainties

patch.lst grammar (drives everything; no name guessing):
  data\...;FLAT;0x0   MPQ target -> rebuilt patch_d2.mpq
  file.exe;FLAT       loose target -> install dir
  lines apply in file order, classic patch first then LoD, later wins;
  '*' is the terminator. Three lines in the shipped classic patch.lst are
  corrupted in the source archive (byte-overlaps, see report); they are
  skipped and logged.

Patch payload wrapper: every program file in the patch MPQs carries a
24-byte BNUpdate header (see mpq.PatchHeader): `18 00 | u16 ver:flags |
u32 src_crc32 | u32 src_size | u32 result_size | u64 filetime`.
flags bit8 (0x0100) set = full file (payload is the whole file);
clear = delta from the file identified by src_crc32/src_size. This
tool's chain walk still SKIPS deltas (kept for G1-extraction
semantics); the delta-applying pass lives in tools/fleet/g2_delta.py
on top of mpq.bsdelta_apply (see docs/fleet/PROVENANCE_114D_G2.md).
Retained base content is explicitly unverified;
equal result sizes do not establish equal bytes. Exit 2 means the candidate
has uncertain targets, missing payloads, corrupt control lines, or carryover
errors. A later full payload establishes its target's final bytes, but does
not hide missing inputs in the report. No claim of full BNUpdate equivalence
is made.
"""

from __future__ import annotations

import argparse
import binascii
import json
import os
from pathlib import Path, PureWindowsPath
import sys
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__))))
import mpq  # noqa: E402
from mpq import MpqArchive, PatchHeader  # noqa: E402

TOME_BASE = os.path.join("Diablo.II.v1.14b", "Installer Tome.mpq")
TOME_LOD = os.path.join("Diablo.II.Lord.Of.Destruction.v1.14b",
                        "Installer Tome.mpq")
PATCH_D2 = os.path.join("Diablo.II.v1.14d.Patch", "D2Patch_114d.exe")
PATCH_LOD = os.path.join("Diablo.II.Lord.Of.Destruction.v1.14d.Patch",
                         "LODPatch_114d.exe")

BASE_MPQS = ["d2char.mpq", "d2data.mpq", "d2music.mpq", "d2sfx.mpq",
             "d2speech.mpq", "d2video.mpq"]
LOD_MPQS = ["d2exp.mpq", "d2xmusic.mpq", "d2xtalk.mpq", "d2xvideo.mpq"]
UNINSTALL_FILES = ["Uninstall.exe", "msvcr71.dll", "unicows.dll"]
# Old module DLLs are not created. Existing destination files are not pruned:
# the report describes this tool's outputs, not every file in the directory.
CONTROL_FILES = {"patch.cmd", "patch.lst", "delete.lst", "hdfiles.lst",
                 "prepatch.lst", "revert.lst"}
# MPQ search order D2 uses for data files (patch first); used to resolve
# the 1.14b content of a target when no FULL payload covers it.
SOURCE_MPQ_ORDER = ["d2exp.mpq", "d2data.mpq", "d2char.mpq", "d2sfx.mpq",
                    "d2speech.mpq", "d2music.mpq", "d2video.mpq",
                    "d2xmusic.mpq", "d2xtalk.mpq", "d2xvideo.mpq"]
REPO_ROOT = Path(__file__).resolve().parents[1]


def destination(path: str) -> Path:
    """Game-derived outputs stay in the repository's ignored directories."""
    result = Path(path).resolve()
    if not any(result != parent and result.is_relative_to(parent)
               for parent in (REPO_ROOT / "priv", REPO_ROOT / "build")):
        raise ValueError("destination must be below ignored priv/ or build/")
    return result


def relative_name(name: str) -> str:
    path = PureWindowsPath(name)
    if (not name or "\x00" in name or path.anchor or any(p in (".", "..", "") for p in
                                      name.replace("\\", "/").split("/"))
            or ":" in name):
        raise ValueError(f"invalid relative patch path: {name!r}")
    return str(path)


def log(msg: str) -> None:
    print(msg, flush=True)


def sha256(data: bytes) -> str:
    import hashlib
    return hashlib.sha256(data).hexdigest()


def open_archive(path: str) -> MpqArchive:
    with open(path, "rb") as source:
        return MpqArchive(source, path)


def parse_patch_lst(text: bytes, tag: str):
    """Parse patch.lst -> (lines, bad).

    lines: [(lineno, target, flat)] in file order.
    bad:   [(lineno, text, reason)] — corrupt in the source archive.
    """
    lines, bad = [], []
    for i, raw in enumerate(text.decode("latin-1").split("\r\n"), 1):
        line = raw.strip()
        if not line or set(line) <= {"\x00"}:
            continue
        if line == "*":
            break
        parts = raw.split(";")
        if (len(parts) == 3 and parts[0] and parts[1]
                and parts[2].strip().startswith("0x")):
            lines.append((i, parts[0], parts[1]))
        elif len(parts) == 2 and parts[0] and parts[1]:
            lines.append((i, parts[0], parts[1]))
        else:
            bad.append((i, line, f"expected 'target;flat;0xflags', got "
                                 f"{len(parts)} fields"))
    valid = []
    for lineno, target, flat in lines:
        try:
            target = relative_name(target)
            flat = relative_name(flat)
        except ValueError as exc:
            bad.append((lineno, f"{target};{flat}", str(exc)))
        else:
            valid.append((lineno, target, flat))
    return valid, bad


def parse_prepatch_lst(text: bytes):
    """prepatch.lst: 'extract NAME' / 'execute ...' -> [NAME, ...]."""
    out = []
    for raw in text.decode("latin-1").splitlines():
        parts = raw.split()
        if len(parts) >= 2 and parts[0].lower() == "extract":
            out.append(parts[1])
    return out


def read_patch_archive(path: str, tag: str):
    """Load one patcher EXE's patch.lst + every wrapped payload.

    Returns (lines, bad, headers, prepatch_names) where headers maps
    flat name -> PatchHeader (unwrapped members like BNUpdate.exe and
    Patch.txt get a synthetic is_full header).
    """
    arch = open_archive(path)
    lines, bad = parse_patch_lst(arch.read("patch.lst"), tag)
    prepatch = parse_prepatch_lst(arch.read("prepatch.lst"))
    headers: dict[str, PatchHeader] = {}
    for name, block in arch.files():
        if name.startswith(("block ", "(")) or name in CONTROL_FILES:
            continue
        raw = arch.read_block(block, name)
        try:
            headers[name] = mpq.parse_patch_header(raw)
        except mpq.MpqError:
            if name.lower() not in {"bnupdate.exe", "patch.txt"}:
                raise
            headers[name] = PatchHeader(0, True, 0, 0, len(raw), 0, raw)
    return lines, bad, headers, prepatch


class SourceIndex:
    """Resolves the 1.14b content of a file path.

    Loose files are read from dest (the 1.14b base files are written there
    before the chain walk, and the patch finals only after it). MPQ data
    files come from the 1.14b patch_d2.mpq first, then the data MPQs in
    D2's search order.
    """

    def __init__(self, dest_dir: str, old_patch_d2: bytes | None,
                 data_mpq_paths: dict[str, str]):
        self.dest_dir = dest_dir
        self.old_patch_d2_blob = old_patch_d2
        self._old_pd2 = None
        self.data_paths = data_mpq_paths   # e.g. d2data.mpq -> dest path
        self._data_archs: dict[str, MpqArchive] = {}
        self._memo: dict[str, bytes | None] = {}

    def _old_pd2_arch(self):
        if self._old_pd2 is None and self.old_patch_d2_blob:
            self._old_pd2 = MpqArchive(self.old_patch_d2_blob, "patch_d2@1.14b")
        return self._old_pd2

    def _data_arch(self, mpq_name):
        if mpq_name not in self._data_archs:
            path = self.data_paths.get(mpq_name)
            if path is None:
                return None
            self._data_archs[mpq_name] = open_archive(path)
        return self._data_archs[mpq_name]

    def get_all(self, path: str):
        """Every 1.14b universe copy of path: [(label, data)]."""
        out = []
        pd2 = self._old_pd2_arch()
        if pd2 is not None:
            try:
                out.append(("patch_d2@1.14b", pd2.read(path)))
            except mpq.MpqError:
                pass
        for mpq_name in SOURCE_MPQ_ORDER:
            arch = self._data_arch(mpq_name)
            if arch is None:
                continue
            try:
                out.append((mpq_name, arch.read(path)))
            except mpq.MpqError:
                continue
        return out

    def get(self, path: str):
        if path in self._memo:
            return self._memo[path]
        data = None
        if "\\" in path:
            all_copies = self.get_all(path)
            data = all_copies[0][1] if all_copies else None
        else:
            base_path = os.path.join(self.dest_dir, path)
            if os.path.isfile(base_path):
                with open(base_path, "rb") as fh:
                    data = fh.read()
        self._memo[path] = data
        return data


def walk_chains(ordered, patch_data, source_of, source_copies, *, report=None):
    """Apply patch.lst chain lines, in file order, per target.

    ordered:       {target: [(where, flat)]} — classic lines first, LoD
                   lines second, so a LoD full payload wins on conflict.
    patch_data:    {tag: (lines, bad, headers, prepatch)}.
    source_of:     path -> 1.14b content (search-order first) or None.
    source_copies: path -> [(label, content)] in every 1.14b universe.

    Candidate assembly rules (not a BNUpdate delta implementation):
      * a FULL payload sets the content outright;
      * a DELTA only applies when its source (src_crc32/src_size) matches
        the current content; here matching sources are recorded, but every
        delta is skipped and retained content is marked unverified;
      * a target with no full payload at all keeps its 1.14b content;
      * a target with neither full payload nor 1.14b source is unresolved.

    Returns (mpq_finals, loose_finals, stats, delta_log). If supplied,
    report is populated with per-target final provenance and all chain steps.
    """
    mpq_finals: dict[str, bytes] = {}
    loose_finals: dict[str, bytes] = {}
    stats = {"full": 0, "delta_kept": 0, "delta_identified": 0,
             "fallback_base": 0, "missing_payload": 0, "unresolved": 0,
             "unverified": 0}
    delta_log: list[str] = []
    for target, steps in ordered.items():
        current = None
        state, origin = "unresolved", None
        history = []
        issues = []
        for where, flat in steps:
            tag = where.split(":")[0]
            hdr = patch_data[tag][2].get(flat)
            step = {"where": where, "payload": flat}
            history.append(step)
            if hdr is None:
                stats["missing_payload"] += 1
                step["status"] = "missing_payload"
                issues.append(f"{where}: missing payload {flat}")
                if current is not None:
                    state = "retained_unverified"
                delta_log.append(f"{where}: flat {flat!r} not in patch "
                                 f"archive (corrupt patch.lst line)")
                continue
            if hdr.is_full:
                if len(hdr.payload) != hdr.result_size:
                    stats["missing_payload"] += 1
                    step["status"] = "invalid_full_size"
                    issues.append(f"{where}: full payload size mismatch")
                    if current is not None:
                        state = "retained_unverified"
                    continue
                current = hdr.payload
                stats["full"] += 1
                state, origin = "full_payload", where + ":" + flat
                step["status"] = "full_payload"
            else:
                base = current if current is not None else source_of(target)
                copies = ([("current", base)] if base is not None else []) \
                    if current is not None else source_copies(target)
                match = next((label for label, data in copies
                              if data is not None
                              and zlib.crc32(data) & 0xFFFFFFFF
                              == hdr.src_crc32
                              and len(data) == hdr.src_size), None)
                step.update(status="delta_unimplemented", source_match=match,
                            source_crc32=f"{hdr.src_crc32:08x}",
                            source_size=hdr.src_size, result_size=hdr.result_size)
                state = "retained_unverified"
                if match is not None:
                    stats["delta_identified"] += 1
                    delta_log.append(
                        f"{where}: delta source IDENTIFIED in {match} "
                        f"(crc={hdr.src_crc32:08x} {hdr.src_size:,} B) but "
                        f"delta decoder not implemented; keeping current "
                        f"content without verifying the delta result")
                else:
                    stats["delta_kept"] += 1
                    have = "none" if base is None else \
                        f"{len(base):,} B crc={zlib.crc32(base) & 0xFFFFFFFF:08x}"
                    delta_log.append(
                        f"{where}: delta src crc={hdr.src_crc32:08x} "
                        f"{hdr.src_size:,} B not found in any 1.14b "
                        f"archive ({have} served by search order); "
                        f"result_size={hdr.result_size:,}; skipped unverified")
        if current is None:
            base = source_of(target)
            if base is None:
                stats["unresolved"] += 1
                state = "unresolved"
                delta_log.append(f"UNRESOLVED target (no full payload, no "
                                 f"1.14b source): {target}")
            else:
                current = base
                stats["fallback_base"] += 1
                state, origin = "base_retained_unverified", "1.14b search order"
        if state != "full_payload":
            stats["unverified"] += 1
        if report is not None:
            report[target] = {"status": state, "origin": origin,
                              "size": len(current) if current is not None else None,
                              "sha256": sha256(current) if current is not None else None,
                              "steps": history, "issues": issues}
        if current is None:
            continue
        if "\\" in target:
            mpq_finals[target] = current
        else:
            loose_finals[target] = current
    return mpq_finals, loose_finals, stats, delta_log


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("pack_dir")
    ap.add_argument("dest_dir")
    args = ap.parse_args(argv)

    pack, dest = args.pack_dir, str(destination(args.dest_dir))
    os.makedirs(dest, exist_ok=True)
    manifest: list[tuple[str, int, str]] = []
    outputs: dict[str, dict] = {}
    problems = []

    def output_path(rel: str) -> Path:
        rel = relative_name(rel)
        path = Path(dest).joinpath(*PureWindowsPath(rel).parts).resolve()
        if not path.is_relative_to(Path(dest)):
            raise ValueError(f"output symlink escapes destination: {rel!r}")
        path.parent.mkdir(parents=True, exist_ok=True)
        return path

    def write(rel: str, data: bytes, origin: str,
              status: str = "source_copy") -> None:
        path = output_path(rel)
        with open(path, "wb") as fh:
            fh.write(data)
        entry = (rel, len(data), sha256(data))
        manifest[:] = [e for e in manifest if e[0] != rel]
        manifest.append(entry)
        outputs[rel] = {"size": entry[1], "sha256": entry[2],
                        "origin": origin, "status": status}
        log(f"  wrote {rel}  ({len(data):,} bytes)")

    # -- 1. data MPQs from the installer tomes -------------------------
    data_paths: dict[str, str] = {}
    for tome_rel, tome_tag, mpq_names in ((TOME_BASE, "base", BASE_MPQS),
                                          (TOME_LOD, "LoD", LOD_MPQS)):
        tome_path = os.path.join(pack, tome_rel)
        log(f"== {tome_rel}: extracting {len(mpq_names)} data MPQs")
        tome = open_archive(tome_path)
        for mpq_name in mpq_names:
            he = tome.find_hash("Common\\" + mpq_name)
            if he is None or he.block_index >= 0xFFFFFF00:
                raise SystemExit(f"{tome_rel}: Common\\{mpq_name} not found")
            block = tome.blocks[he.block_index]
            data = tome.read_block(block, "Common\\" + mpq_name)
            if data[:4] != b"MPQ\x1a" and data[0x200:0x204] != b"MPQ\x1a":
                raise SystemExit(f"{mpq_name}: not an MPQ")
            write(mpq_name, data, tome_rel + ":Common\\" + mpq_name)
            data_paths[mpq_name] = os.path.join(dest, mpq_name)
            del data
        if tome_tag == "LoD":
            he = tome.find_hash("Common\\patch_d2.mpq")
            if he is None or he.block_index >= 0xFFFFFF00:
                raise SystemExit("LoD tome: Common\\patch_d2.mpq not found")
            old_patch_d2 = tome.read_block(tome.blocks[he.block_index],
                                           "Common\\patch_d2.mpq")
            log(f"  read old patch_d2.mpq (1.14b, {len(old_patch_d2):,} B) "
                f"for carryover")
        del tome

    # -- 2. loose 1.14b base files from the LoD tome --------------------
    tome = open_archive(os.path.join(pack, TOME_LOD))
    log("== LoD tome: 1.14b loose base files")
    for arc_name, rel in [("PC\\Diablo II.exe", "Diablo II.exe"),
                          ("PC\\D2.LNG", "D2.LNG"),
                          ("PC\\Game.exe", "Game.exe"),
                          ("PC\\binkw32.dll", "binkw32.dll"),
                          ("PC\\SmackW32.dll", "SmackW32.dll"),
                          ("PC\\ijl11.dll", "ijl11.dll")] + [
            (f"Files\\Win32\\Uninstall\\{n}", os.path.join("Files", "Win32",
                                                           "Uninstall", n))
            for n in UNINSTALL_FILES]:
        he = tome.find_hash(arc_name)
        if he is None or he.block_index >= 0xFFFFFF00:
            raise SystemExit(f"LoD tome: {arc_name} not found")
        data = tome.read_block(tome.blocks[he.block_index], arc_name)
        write(rel, data, TOME_LOD + ":" + arc_name)
        del data
    del tome

    # -- 3. patch.lst-driven 1.14d patching -----------------------------
    log("== 1.14d patch payloads (classic first, LoD second — LoD wins)")
    patch_data = {}
    for patch_rel in (PATCH_D2, PATCH_LOD):
        tag = "classic" if patch_rel == PATCH_D2 else "LoD"
        lines, bad, headers, prepatch = read_patch_archive(
            os.path.join(pack, patch_rel), tag)
        patch_data[tag] = (lines, bad, headers, prepatch)
        problems.extend({"kind": "corrupt_control_line", "where": f"{tag}:L{n}",
                         "line": line, "reason": reason} for n, line, reason in bad)
        log(f"  {tag}: {len(lines)} patch.lst lines, {len(headers)} "
            f"payloads ({sum(1 for h in headers.values() if h.is_full)} "
            f"full / {sum(1 for h in headers.values() if not h.is_full)} "
            f"delta), {len(bad)} corrupt lines")

    src_index = SourceIndex(dest, old_patch_d2, data_paths)

    ordered: dict[str, list[tuple[str, str]]] = {}
    for tag in ("classic", "LoD"):
        for lineno, target, flat in patch_data[tag][0]:
            ordered.setdefault(target, []).append((f"{tag}:L{lineno}", flat))

    targets = {}
    mpq_finals, loose_finals, stats, delta_log = walk_chains(
        ordered, patch_data, src_index.get, src_index.get_all, report=targets)

    log("== patch.lst resolution:")
    log(f"   targets            : {len(ordered)}")
    log(f"   full payloads won  : {stats['full']}")
    log(f"   delta steps skipped: {stats['delta_kept']} (source not found; "
        f"retained content unverified)")
    log(f"   delta src matched  : {stats['delta_identified']} (decoder "
        f"unimplemented)")
    log(f"   kept 1.14b content : {stats['fallback_base']} targets have no "
        f"terminal full payload")
    log(f"   uncertain targets  : {stats['unverified']}; missing payloads: "
        f"{stats['missing_payload']}; unresolved: {stats['unresolved']}")
    log(f"   -> patch_d2.mpq entries from patch.lst: {len(mpq_finals)}")
    log(f"   -> loose files from patch.lst: {sorted(loose_finals)}")
    if delta_log:
        log("   delta/unresolved detail (first 40):")
        for line in delta_log[:40]:
            log(f"     {line}")

    for rel in sorted(loose_finals):
        write(rel, loose_finals[rel], targets[rel]["origin"], targets[rel]["status"])
    del loose_finals

    # prepatch.lst extracts (BNUpdate.exe, Patch.txt) — LoD wins
    for tag in ("classic", "LoD"):
        for name in patch_data[tag][3]:
            rel = None
            if name.lower() == "bnupdate.exe":
                rel = "BNUpdate.exe"
            elif name.lower() == "patch.txt":
                rel = "Patch.txt"
            if rel is None:
                continue
            hdr = next((h for k, h in patch_data[tag][2].items()
                        if k.lower() == name.lower()), None)
            if hdr is not None:
                write(rel, hdr.payload, tag + ":prepatch.lst:" + name)
            else:
                problems.append({"kind": "missing_prepatch_payload", "where": tag,
                                 "payload": name})

    # -- 4. rebuild patch_d2.mpq ----------------------------------------
    log("== rebuilding patch_d2.mpq (1.14b carryover + resolved targets)")
    old = MpqArchive(old_patch_d2, "patch_d2@1.14b")
    candidates: list[str] = []
    seen = set()
    for tag in ("classic", "LoD"):
        for _lineno, target, _flat in patch_data[tag][0]:
            if target not in seen:
                seen.add(target)
                candidates.append(target)
    with open(os.path.join(pack, PATCH_D2), "rb") as fh:
        rev = MpqArchive(fh, "classic").read("revert.lst")
    for raw in rev.decode("latin-1").split("\r\n"):
        if ";" in raw:
            p = raw.split(";")[0].strip()
            if p and p not in seen:
                seen.add(p)
                candidates.append(p)
    del rev

    members: dict[str, bytes] = {}
    claimed: dict[int, str] = {}
    conflicts = 0
    for cand in candidates:
        he = old.find_hash(cand)
        if he is None or he.block_index >= 0xFFFFFF00:
            continue
        prev = claimed.get(he.block_index)
        if prev is None:
            claimed[he.block_index] = cand
        elif prev != cand:
            conflicts += 1
    for idx, name in sorted(claimed.items()):
        block = old.blocks[idx]
        if not (block.flags & mpq.FLAG_EXISTS) or block.fsize == 0:
            continue    # free / delete-marker slot, nothing to carry over
        try:
            members[name] = old.read_block(block, name)
        except mpq.MpqError as exc:
            log(f"   carryover read failed for {name}: {exc}")
            problems.append({"kind": "carryover_read_failed", "target": name,
                             "reason": str(exc)})
    free = old.block_table_size - len(claimed)
    log(f"   carryover: {len(members)} named 1.14b members "
        f"({free} free/unused blocks skipped, {conflicts} name collisions)")
    overlay = sum(1 for t in mpq_finals if t in members)
    members.update(mpq_finals)
    log(f"   overlay: {len(mpq_finals)} patch.lst finals "
        f"({overlay} replace 1.14b carryover, "
        f"{len(mpq_finals) - overlay} were absent from the named carryover)")
    blob = mpq.build_mpq(sorted(members.items()))
    write("patch_d2.mpq", blob, "1.14b carryover plus audited patch targets",
          "candidate_unverified" if stats["unverified"] or problems
          or stats["missing_payload"] else "assembled_payloads")
    del members, blob, mpq_finals, old_patch_d2

    # -- 5. MANIFEST.txt -------------------------------------------------
    manifest.sort()
    incomplete = bool(stats["unverified"] or stats["missing_payload"] or problems)
    report = {"schema": 1, "status": "incomplete" if incomplete else "assembled",
              "delta_decoder": "unimplemented", "files": outputs,
              "targets": targets, "stats": stats, "problems": problems,
              "note": "Source provenance and output hashes; not proof of complete "
                      "BNUpdate equivalence or game boot."}
    output_path("INTAKE_REPORT.json").write_text(
        json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    with open(output_path("MANIFEST.txt"), "w", encoding="utf-8") as fh:
        fh.write("# Candidate Diablo II LoD tree — produced by tools/intake.py\n")
        fh.write(f"# status: {report['status']}; see INTAKE_REPORT.json for "
                 "per-target provenance and uncertainties\n")
        fh.write("# path, size, sha256\n")
        for rel, size, digest in manifest:
            fh.write(f"{rel}\t{size}\t{digest}\n")
    log(f"== MANIFEST.txt: {len(manifest)} files")
    log(f"== INTAKE_REPORT.json: {report['status']}")
    return 2 if incomplete else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, mpq.MpqError, NotImplementedError) as exc:
        print(f"intake: {exc}", file=sys.stderr)
        sys.exit(1)
