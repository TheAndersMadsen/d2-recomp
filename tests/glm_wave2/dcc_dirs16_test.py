#!/usr/bin/env python3
"""dcc_dirs16_test.py — dirs=16-stratified DCC dual-decoder verification.

Lane: wave 44 glm2-dcc-dirs16. The patch-payload DCCs are pixel-verified
(docs/fleet/DCC_SPOTCHECK.md: 16 samples / 398 frames; DCC_FULL_SWEEP.md:
679/679 exhaustive), but the BIG-tome DCCs from docs/fleet/
ASSET_SWEEP_FULL.md (21,487 census-OK) only carry decode-tier evidence.
This lane adds the pixel tier to the dirs=16 stratum — unit-sprite
animations with 16 rotations, the orientation count Game.exe renders for
walking/attacking actors (14,405 of the 21,487).

Three legs, reusing the spot-check machinery UNCHANGED via import
(generated C helper over runtime/src/dcc.c + d2pal.c + address_space.c;
tools/celview.py as the independent Python decoder):

  1. Authored fixture: a minimal dirs=16 DCC (16 direction blocks, one
     6x6 golden frame each) built byte-by-byte with the spot-check's bit
     writer; every number asserted below was derived by hand from the
     stream layout BEFORE any decoder ran.
  2. Selection machinery: deterministic fpd x size-band stratification
     over build/glm2-asset-sweep/state.json records, tested on
     synthetic candidates.
  3. Real stratum (SKIP when the sweep census is absent): >= 16 files
     spanning distinct frames_per_dir values and size bands; per file
     the spot-check's exact comparison — byte-identical full pixel
     blob, per-frame dims + FNV-1a, streams_exact == 1, sub-stream
     read == declared, trailing-bit endpad C == Python in [0, 8) —
     plus rerun + gcc/clang FNV determinism.

The standalone real-run driver is build/glm2-dcc-dirs16/run_dirs16.py
(same machinery, resumable, persisted report). Game-derived artifacts
stay under build/glm2-dcc-dirs16/ (gitignored); no game bytes in git.
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import time
import unittest
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "glm_wave2"))

import dcc_spotcheck_test as spot  # noqa: E402  (predecessor's machinery)

SWEEP = ROOT / "build" / "glm2-asset-sweep"
OUTBASE = ROOT / "build" / "glm2-dcc-dirs16"

# ------------------------------------------------------------------ #
# Census selection: the dirs=16 stratum of the ASSET_SWEEP_FULL state #
# ------------------------------------------------------------------ #

ARCH_ORDER = ("d2data", "d2char", "d2exp", "patch_d2_114b",
              "patch_d2_114d", "priv_files")
FPD_STRATA = (1, 3, 5, 8, 12, 16, 19, 24, 28)
SIZE_BANDS = ((0, 8192, "<8K"), (8192, 32768, "8-32K"),
              (32768, 131072, "32-128K"), (131072, None, ">=128K"))
MIN_FILES, TARGET_FILES = 16, 18
FPD_RE = re.compile(r"frames_per_dir=(\d+)")


def band_of(size: int) -> str:
    for lo, hi, name in SIZE_BANDS:
        if size >= lo and (hi is None or size < hi):
            return name
    return "?"


def parse_record(arch: str, rec: dict) -> dict | None:
    """Sweep record -> dirs=16 candidate, else None (not in stratum,
    not OK, unparseable detail, or file missing from the extract)."""
    if rec.get("fmt") != "dcc" or rec.get("v") != "OK":
        return None
    detail = rec.get("d") or ""
    if "dirs=16" not in detail:
        return None
    m = FPD_RE.search(detail)
    if not m:
        return None
    full = rec.get("p")
    if not full or not os.path.isfile(full):
        return None
    return dict(archive=arch, path=rec.get("n", "").replace("\\", "/"),
                full=full, fpd=int(m.group(1)), size=rec.get("sz", 0),
                sha=rec.get("sha", ""), detail=detail)


def dedupe(cands: list[dict]) -> list[dict]:
    """First archive in ARCH_ORDER owns a sha256 (mirrors the sweep)."""
    rank = {a: i for i, a in enumerate(ARCH_ORDER)}
    out, seen = [], set()
    for c in sorted(cands, key=lambda c: (rank.get(c["archive"], 99),
                                          c["path"])):
        if c["sha"] in seen:
            continue
        seen.add(c["sha"])
        out.append(c)
    return out


def load_candidates() -> list[dict]:
    """All dirs=16 census-OK DCCs resolvable on disk ([] when the sweep
    state is absent — the SKIP evidence gate)."""
    state = SWEEP / "state.json"
    if not state.is_file():
        return []
    try:
        data = json.loads(state.read_text())
    except (json.JSONDecodeError, OSError):
        return []
    cands = []
    for arch in ARCH_ORDER:
        for rec in data.get("archives", {}).get(arch, {}).get("records", []):
            c = parse_record(arch, rec)
            if c is not None:
                cands.append(c)
    cands.sort(key=lambda c: (c["path"], c["archive"]))
    return dedupe(cands)


def stratify(cands: list[dict]) -> list[dict]:
    """Deterministic stratified selection. Leg A: one file per distinct
    FPD_STRATUM. Leg B: one per SIZE_BAND. Leg C: archive round-robin
    top-up to TARGET_FILES. Never repeats a sha256; [] when < MIN_FILES."""
    picked: list[dict] = []
    shas: set[str] = set()

    def take(c: dict, leg: str) -> None:
        picked.append(dict(c, leg=leg, band=band_of(c["size"])))
        shas.add(c["sha"])

    by_fpd: dict[int, list[dict]] = {}
    for c in cands:
        by_fpd.setdefault(c["fpd"], []).append(c)
    for fpd in FPD_STRATA:
        c = next((x for x in by_fpd.get(fpd, []) if x["sha"] not in shas),
                 None)
        if c is not None:
            take(c, f"fpd={fpd}")
    for lo, hi, name in SIZE_BANDS:
        c = next((x for x in cands if x["size"] >= lo
                  and (hi is None or x["size"] < hi)
                  and x["sha"] not in shas), None)
        if c is not None:
            take(c, f"band={name}")
    for _ in range(len(ARCH_ORDER) + 1):
        if len(picked) >= TARGET_FILES:
            break
        added = False
        for arch in ARCH_ORDER:
            if len(picked) >= TARGET_FILES:
                break
            c = next((x for x in cands if x["archive"] == arch
                      and x["sha"] not in shas), None)
            if c is not None:
                take(c, "topup")
                added = True
        if not added:
            break
    return picked if len(picked) >= MIN_FILES else []


# ------------------------------------------------------------------ #
# Authored dirs=16 fixture: 16 golden direction blocks, hand-derived  #
# ------------------------------------------------------------------ #

NDIRS16 = 16
DIR16_BLOCK_BYTES = 56   # 443 payload bits padded to a byte boundary
DIR16_HEADER_BYTES = 15 + 4 * NDIRS16
DIR16_FILE_BYTES = DIR16_HEADER_BYTES + NDIRS16 * DIR16_BLOCK_BYTES
DIR16_ENDPAD = 5         # 448 - (62 + 21 + 20 + 256 + 84) bits
DIR16_PIXELS = spot.GOLDEN_PIXELS  # the spot-check's hand-derived 6x6


def build_dirs16_dcc(ndirs: int = NDIRS16) -> bytes:
    """Authored multi-direction DCC: the spot-check golden's direction
    block (6x6 box, displacement coding only, hand-derived pixels)
    replicated `ndirs` times behind a 15+4*ndirs-byte header."""
    w = spot.BW()
    w.put(0, 32)                       # out size coded
    w.put(0, 2)                        # flags: displacement coding only
    for idx in (0, 5, 5, 0, 3, 0, 0):  # crazy indices v0,w,h,x,y,opt,coded
        w.put(idx, 4)
    w.put(6, 8)                        # frame 0: w, h
    w.put(6, 8)
    w.signed(0, 0)                     # xoffset
    w.signed(5, 4)                     # yoffset = 5 (bottom row anchor)
    w.put(0, 1)                        # not bottom-up
    w.put(0, 20)                       # pixel-mask stream size
    for i in range(256):               # palette bitmap: raw 0..27, 60
        w.put(1 if i <= 27 or i == 60 else 0, 1)
    for v in (1, 1, 0, 2, 0, 15, 12, 0, 0):  # cell chains A B C D
        w.put(v, 4)
    for c in (0, 0, 0, 0, 0, 2, 2, 0, 0, 2, 2, 0, 0, 0, 0, 0):  # A ring
        w.put(c, 2)
    for c in (0, 0, 0, 1, 0, 1, 0, 0):       # B columns
        w.put(c, 1)
    for _ in range(8):                        # C solid raw-27
        w.put(0, 1)
    w.pad()
    block = bytes(w.buf)
    assert len(block) == DIR16_BLOCK_BYTES, len(block)
    total = 15 + 4 * ndirs + ndirs * len(block)
    buf = bytearray([0x74, 2, ndirs])
    buf += struct.pack("<iii", 1, 1, total)  # fpd, tag, total size coded
    for i in range(ndirs):
        buf += struct.pack("<I", 15 + 4 * ndirs + i * len(block))
    for _ in range(ndirs):
        buf += block
    return bytes(buf)


# ------------------------------------------------------------------ #
# Real-run comparison (shared with build/glm2-dcc-dirs16/run_dirs16)  #
# ------------------------------------------------------------------ #

def verify_sample(harness: spot.Harness, c: dict, tag: str = "a") -> tuple[
        list[str], dict]:
    """The spot-check's exact comparison for one dirs=16 file.
    Returns (errors, result_row). Outputs go under the harness's unique
    per-run dir so concurrent runs cannot race."""
    full = Path(c["full"])
    data = full.read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    errs: list[str] = []
    if c["sha"] and c["sha"] != sha:
        errs.append("census sha256 drift")
    rec = harness.decode(full, str(harness.run_dir / f"cur-{tag}"),
                         cc="gcc")

    nframes = len(rec["frames"])
    if nframes != len(rec["dirs"]) * rec["header"]["fpd"]:
        errs.append("C frames != dirs*fpd")
    m = re.search(r"v=(\d+) dirs=(\d+) frames_per_dir=(\d+)"
                  r" decoded=(\d+)/(\d+) streams_exact=(\d+)", c["detail"])
    if not m:
        errs.append("unparseable census detail")
    else:
        hdr = (rec["header"]["ver"], rec["header"]["dirs"],
               rec["header"]["fpd"])
        if hdr != (int(m.group(1)), int(m.group(2)), int(m.group(3))):
            errs.append(f"census detail mismatch {hdr} vs {m.groups()}")
        if (int(m.group(4)), int(m.group(5))) != (hdr[1], hdr[1]):
            errs.append(f"census decoded {m.group(4)}/{m.group(5)} != 16/16")
        if int(m.group(6)) != hdr[1]:
            errs.append(f"census streams_exact {m.group(6)} != 16")

    pdirs, pframes, blob = spot.python_decode(full)
    if nframes != len(pframes):
        errs.append(f"frame count C={nframes} py={len(pframes)}")
    if len(rec["dirs"]) != rec["header"]["dirs"]:
        errs.append("C direction count != header")
    for d, pd in zip(rec["dirs"], pdirs):
        if d["exact"] != 1:
            errs.append(f"dir {d['di']}: streams_exact != 1")
        for name in ("ec", "pm", "et", "rp"):
            if d[name][0] != d[name][1]:
                errs.append(f"dir {d['di']}: {name} read != declared")
        if not 0 <= d["endpad"] < 8:
            errs.append(f"dir {d['di']}: endpad {d['endpad']}")
        if pd["st"]["pcd_read"] != d["pcd"]:
            errs.append(f"dir {d['di']}: pcd C={d['pcd']} "
                        f"py={pd['st']['pcd_read']}")
        py_ep = spot.python_endpad(data, spot.celview.dcc_parse(data),
                                   d["di"], pd["st"])
        if py_ep != d["endpad"]:
            errs.append(f"dir {d['di']}: endpad C={d['endpad']} "
                        f"py={py_ep}")
    if [(x["di"], x["fi"], x["w"], x["h"]) for x in rec["frames"]] != \
       [(x["di"], x["fi"], x["w"], x["h"]) for x in pframes]:
        errs.append("frame dimension table differs")
    if any(a["fnv"] != b["fnv"] for a, b in zip(rec["frames"], pframes)):
        errs.append("per-frame FNV differs")
    if rec["allbin"] != blob:
        a, b = rec["allbin"], blob
        n = min(len(a), len(b))
        off = next((k for k in range(n) if a[k] != b[k]), n)
        errs.append(f"pixel blob differs at byte {off} "
                    f"(c_len={len(a)} py_len={len(b)})")
    d0 = rec["dirs"][0]
    row = dict(path=c["path"], archive=c["archive"], leg=c.get("leg", ""),
               band=band_of(c["size"]), size=c["size"], fpd=c["fpd"],
               dirs=rec["header"]["dirs"], frames=nframes,
               sha256=sha[:8], census_sha=(c["sha"][:8] if c["sha"] else ""),
               box0=f'{d0["w"]}x{d0["h"]}', pal0=d0["pal"],
               endpad_max=max(d["endpad"] for d in rec["dirs"]),
               fnv_all=f'{rec["fnv_all"]:08x}',
               verdict="AGREE" if not errs else "DISAGREE")
    if errs:
        row["errors"] = errs
    return errs, row


def stripped(rec: dict) -> dict:
    """Decode record minus run-specific paths (determinism compare)."""
    r = {k: v for k, v in rec.items() if k != "outbase"}
    for k in ("bin", "ppm"):
        if k in r:
            r[k] = {kk: vv for kk, vv in r[k].items() if kk != "path"}
    return r


# ------------------------------------------------------------------ #
# Tests: machinery + authored fixture (always run)                    #
# ------------------------------------------------------------------ #

class DccDirs16Machinery(unittest.TestCase):
    """Selection algorithm + authored dirs=16 fixture; no census needed."""

    def test_01_selection_stratification_synthetic(self) -> None:
        """Stratification on synthetic candidates: coverage, dedupe,
        determinism, caps, and the MIN_FILES veto."""
        def cand(path: str, fpd: int, size: int, sha: str,
                 arch: str = "d2char") -> dict:
            return dict(archive=arch, path=path, full="/nonexistent",
                        fpd=fpd, size=size, sha=sha,
                        detail=f"v=6 dirs=16 frames_per_dir={fpd} "
                               f"decoded=16/16 streams_exact=16")
        cands = []
        for i, fpd in enumerate(FPD_STRATA):          # one per stratum
            cands.append(cand(f"a{i}.dcc", fpd, 20000, f"{fpd:02d}a"))
        for i, (lo, hi, name) in enumerate(SIZE_BANDS):  # band fillers
            cands.append(cand(f"b{i}.dcc", 8, lo + 1, f"b{i}"))
        for i in range(12):                            # top-up pool
            cands.append(cand(f"t{i}.dcc", 8, 20000, f"t{i}"))
        dup = cand("dup.dcc", 8, 20000, "01a")         # sha already picked
        picks = stratify(cands + [dup])
        self.assertGreaterEqual(len(picks), MIN_FILES)
        self.assertLessEqual(len(picks), TARGET_FILES)
        self.assertEqual(len({p["sha"] for p in picks}), len(picks),
                         "sha256 picked twice")
        legs = {p["leg"] for p in picks}
        self.assertTrue(any(l.startswith("fpd=") for l in legs))
        self.assertTrue(any(l.startswith("band=") for l in legs))
        covered_fpd = {p["fpd"] for p in picks}
        self.assertTrue(set(FPD_STRATA) <= covered_fpd,
                        f"fpd strata missed: {set(FPD_STRATA) - covered_fpd}")
        covered_bands = {p["band"] for p in picks}
        self.assertEqual(covered_bands, {n for _, _, n in SIZE_BANDS},
                         "size bands missed")
        again = stratify(cands + [dup])
        self.assertEqual([(p["path"], p["leg"]) for p in picks],
                         [(p["path"], p["leg"]) for p in again],
                         "selection not deterministic")
        self.assertEqual(stratify(cands[:2]), [], "<MIN_FILES must veto")
        # dedupe: first archive in ARCH_ORDER owns a sha
        first = cand("x.dcc", 8, 100, "dd", "d2data")
        second = cand("y.dcc", 8, 100, "dd", "d2exp")
        self.assertEqual([c["path"] for c in dedupe([second, first])],
                         ["x.dcc"])
        self.assertEqual(parse_record("d2char", dict(
            fmt="dcc", v="OK", d="v=6 dirs=1 frames_per_dir=8 decoded=1/1",
            n="z.dcc", sz=10, sha="s", p="/nonexistent")), None,
            "dirs=1 record must not qualify")

    def test_02_authored_dirs16_fixture_exact(self) -> None:
        """16-direction authored DCC -> hand-derived pixels/numbers via
        the production decoder (gcc+clang), the Python oracle, and the
        celview CLI; byte-identical across reruns and compilers."""
        dcc = build_dirs16_dcc()
        self.assertEqual(len(dcc), DIR16_FILE_BYTES)  # hand-counted size
        run = OUTBASE / f"machinery-{time.strftime('%Y%m%d-%H%M%S')}"
        run.mkdir(parents=True, exist_ok=True)
        path = run / "dirs16.dcc"
        path.write_bytes(dcc)
        harness = spot.Harness(run)
        want_blob = DIR16_PIXELS * NDIRS16
        for cc in ("gcc", "clang"):
            with self.subTest(compiler=cc):
                rec = harness.decode(path, str(run / f"fix_{cc}"), cc=cc)
                self.assertEqual(rec["header"],
                                 dict(ver=2, dirs=NDIRS16, fpd=1,
                                      total=DIR16_FILE_BYTES))
                self.assertEqual(len(rec["dirs"]), NDIRS16)
                for d in rec["dirs"]:
                    with self.subTest(direction=d["di"], compiler=cc):
                        self.assertEqual((d["w"], d["h"], d["minx"],
                                          d["miny"]), (6, 6, 0, 0))
                        self.assertEqual(d["pal"], 29)
                        self.assertEqual(d["exact"], 1)
                        for name in ("ec", "pm", "et", "rp"):
                            self.assertEqual(d[name], (0, 0))
                        self.assertEqual(d["pcd"], spot.GOLDEN_PCD_BITS)
                        self.assertEqual(d["endpad"], DIR16_ENDPAD)
                        self.assertEqual(d["nframes"], 1)
                self.assertEqual(len(rec["frames"]), NDIRS16)
                for f in rec["frames"]:
                    self.assertEqual((f["w"], f["h"]), (6, 6))
                    self.assertEqual(f["fnv"], spot.fnv1a(DIR16_PIXELS))
                self.assertEqual(rec["allbin"], want_blob)
                self.assertEqual((run / f"fix_{cc}.bin").read_bytes(),
                                 DIR16_PIXELS)
        # Python oracle: every direction exact, same blob and endpad.
        pdirs, pframes, blob = spot.python_decode(path)
        self.assertEqual(len(pdirs), NDIRS16)
        for pd in pdirs:
            self.assertTrue(pd["st"]["exact"])
            self.assertEqual(pd["st"]["pcd_read"], spot.GOLDEN_PCD_BITS)
            self.assertEqual(spot.python_endpad(
                dcc, spot.celview.dcc_parse(dcc), pd["di"], pd["st"]),
                DIR16_ENDPAD)
        self.assertEqual(blob, want_blob)
        # celview CLI: first and last direction both hand-exact.
        for di in (0, NDIRS16 - 1):
            cli = subprocess.run(
                [sys.executable, str(ROOT / "tools" / "celview.py"),
                 "dcc", str(path), "--dir", str(di), "--frame", "0",
                 "--hash"], cwd=ROOT, capture_output=True, text=True,
                timeout=120)
            self.assertEqual(cli.returncode, 0, cli.stderr)
            m = re.search(r"idxhash=([0-9a-f]{8})", cli.stdout)
            self.assertIsNotNone(m, cli.stdout)
            self.assertEqual(int(m.group(1), 16),
                             spot.fnv1a(DIR16_PIXELS))


# ------------------------------------------------------------------ #
# Tests: the real dirs=16 stratum (SKIP without sweep census)         #
# ------------------------------------------------------------------ #

class DccDirs16Real(unittest.TestCase):
    """>= 16 census-OK dirs=16 files, dual-decoder verified per frame."""

    samples: list[dict]
    harness: spot.Harness
    run_dir: Path
    results: list[dict]

    @classmethod
    def setUpClass(cls) -> None:
        cls.samples = stratify(load_candidates())
        if len(cls.samples) < MIN_FILES:
            raise unittest.SkipTest(
                f"no dirs=16 census evidence under {SWEEP}/state.json "
                f"(need >= {MIN_FILES} resolvable samples); run "
                "tools/asset_sweep_full.py first")
        cls.run_dir = OUTBASE / (f"dirs16-{time.strftime('%Y%m%d-%H%M%S')}"
                                 f"-{uuid.uuid4().hex[:8]}")
        cls.run_dir.mkdir(parents=True)
        cls.harness = spot.Harness(cls.run_dir)
        cls.results = []

    def test_01_selection_contract(self) -> None:
        """The recorded selection spans its strata (>= MIN_FILES files,
        every represented fpd value, every size band)."""
        cands = load_candidates()
        want_fpd = {f for f in FPD_STRATA
                    if any(c["fpd"] == f for c in cands)}
        want_bands = {band_of(c["size"]) for c in cands}
        got_fpd = {c["fpd"] for c in self.samples}
        got_bands = {band_of(c["size"]) for c in self.samples}
        self.assertGreaterEqual(len(self.samples), MIN_FILES)
        self.assertLessEqual(want_fpd, got_fpd,
                             f"fpd strata missed: "
                             f"{sorted(want_fpd - got_fpd)}")
        self.assertEqual(got_bands, want_bands, "size-band coverage gap")

    def test_02_dual_decoder_full_blob_agreement(self) -> None:
        """Every frame of every selected file: C == Python byte-identical,
        streams exact to the bit, trailing pad in [0, 8), census match."""
        for c in self.samples:
            with self.subTest(path=c["path"]):
                errs, row = verify_sample(self.harness, c)
                self.results.append(row)
                self.assertEqual(errs, [], "dual-decoder disagreement")

    def test_03_fnv_determinism_rerun_and_clang(self) -> None:
        """Identical pixels + FNVs across reruns and gcc/clang on a
        spread subset (first, two mid, largest, last)."""
        idx = {0, len(self.samples) // 3, 2 * len(self.samples) // 3,
               max(range(len(self.samples)),
                   key=lambda i: self.samples[i]["size"]),
               len(self.samples) - 1}
        for i in sorted(idx):
            s = self.samples[i]
            with self.subTest(path=s["path"]):
                a = self.harness.decode(Path(s["full"]),
                                        str(self.run_dir / "det_a"), cc="gcc")
                b = self.harness.decode(Path(s["full"]),
                                        str(self.run_dir / "det_b"), cc="gcc")
                c = self.harness.decode(Path(s["full"]),
                                        str(self.run_dir / "det_c"),
                                        cc="clang")
                self.assertEqual(a["allbin"], b["allbin"])
                self.assertEqual(a["allbin"], c["allbin"])
                for x in (a, b, c):
                    for k in ("bin", "ppm"):
                        x.get(k, {}).pop("path", None)
                    x.pop("outbase", None)
                self.assertEqual(stripped(a), stripped(b))
                self.assertEqual(stripped(a), stripped(c))
                self.results.append(dict(
                    path=s["path"], determinism="PASS rerun+clang",
                    fnv_all=f"{a['fnv_all']:08x}"))

    @classmethod
    def tearDownClass(cls) -> None:
        rows = [r for r in cls.results if "verdict" in r]
        agree = sum(1 for r in rows if r["verdict"] == "AGREE")
        frames = sum(r["frames"] for r in rows)
        report = dict(
            run_dir=str(cls.run_dir),
            stratum="dirs=16 census-OK DCCs, build/glm2-asset-sweep",
            selected=[{k: v for k, v in s.items() if k != "detail"}
                      for s in cls.samples],
            results=cls.results,
            headline=dict(files=len(rows), agreed=agree, frames=frames),
        )
        (cls.run_dir / "report.json").write_text(json.dumps(report,
                                                            indent=1))
        print(f"\ndcc dirs16: {agree}/{len(rows)} files AGREE, "
              f"{frames} frames, artifacts in {cls.run_dir}")


if __name__ == "__main__":
    unittest.main(verbosity=2)
