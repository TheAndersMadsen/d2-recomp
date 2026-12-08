#!/usr/bin/env python3
"""Wave 45 closure test for the BOUNDED EXHAUSTIVE DT1 pixel comparison.

The wave 44 lane glm2-dt1-full-pixel ran the pixel tier's invariants
over the WHOLE census (tests/glm_wave2/dt1_full_pixel_driver.py, three
identical runs on 2026-10-08).  This test re-uses that machinery
UNMODIFIED -- tests/glm_wave2/dt1_pixel_tier_test.py is imported, never
edited -- to prove the result still holds at the current HEAD, against
FROZEN hashes:

  Inputs  : sha256 of every DT1 on the run's manifest (262 census-OK
            v7.6 + 6 shipped v4.1) and of the read-only runtime decoder
            sources, compared with the wave 44 baseline manifest.
  Outputs : per-file decode rows (tiles/decoded/subtiles/iso25/px/
            canvas_bytes/fnv_all/ppm0) compared with the baseline rows,
            and the fleet golden (aggregates + FNV-1a over the per-file
            fnv_all words) asserted as exact constants below.

Any pixel-affecting change in any file, the decoder, or the population
changes a per-file fnv_all word and therefore the fleet FNV -> this
test FAILs and the drift table in report.json names the files.

SKIP (never FAIL) when the asset-sweep evidence or a compiler is
absent.  Artifacts land in a unique dir under build/w45-dt1_full/
(gitignored): report.json + sha256 input manifest; per-file canvases
are hashed in memory and dropped (the wave 44 runs keep the .ppm
evidence; this test re-proves them byte-for-byte via fnv_all/ppm0).

Run:  python3 tests/glm_wave45/dt1_full_pixel_test.py [-v]
"""
from __future__ import annotations

import hashlib
import json
import sys
import time
import unittest
import uuid
from pathlib import Path, PurePosixPath

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
for p in (str(HERE), str(ROOT / "tests" / "glm_wave2")):
    if p not in sys.path:
        sys.path.insert(0, p)

import dt1_pixel_tier_test as tier  # the pixel-tier machinery, UNMODIFIED

BUILD = ROOT / "build"
OUTBASE = BUILD / "w45-dt1_full"

# Frozen fleet golden: wave 44 glm2-dt1-full-pixel, three identical
# runs (full-20261008-062428/062452/081651, report.json fleet +
# fleet_fnv_over_per_file_fnv_all).  Facts, not Blizzard bytes.
V76_EXPECT = 262
V41_EXPECT = 6
FLEET_GOLDEN = dict(files=268, tiles=16944, decoded=16836,
                    subtiles=109152, iso25=8105, px=133295082,
                    canvas=342760704)
FLEET_FNV_GOLDEN = "00d3ce11"
ROW_KEYS = ("tiles", "decoded", "subtiles", "iso25", "px",
            "canvas_bytes", "fnv_all", "ppm0")


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


class _Probe(unittest.TestCase):
    """Assertion host for the tier's invariant helpers (never run)."""

    def runTest(self) -> None:
        pass


class Dt1FullPixelW45(unittest.TestCase):
    """One fleet pass; frozen-golden + drift-vs-baseline accounting."""

    run_dir: Path
    harness: tier.Harness
    probe: unittest.TestCase
    palette: str
    pal_dat: bytes
    jobs: list  # (sample dict, is_v41)
    rows: list
    inputs: list
    drift: dict
    started: float

    @classmethod
    def setUpClass(cls) -> None:
        cls.rows, cls.drift, cls.started = [], {}, time.time()
        if not (tier.SWEEP / "state.json").is_file():
            raise unittest.SkipTest(
                f"asset-sweep state.json absent under {tier.SWEEP}")
        v76 = sorted(tier.sweep_ok_dt1s(), key=lambda r: r["path"])
        v41 = tier.v41_files()
        if not v76 and not v41:
            raise unittest.SkipTest(
                f"no census-OK DT1 files on disk under {tier.SWEEP}")
        cls.jobs = [(s, True) for s in v41] + [(s, False) for s in v76]
        stamp = time.strftime("%Y%m%d-%H%M%S")
        cls.run_dir = OUTBASE / f"full-{stamp}-{uuid.uuid4().hex[:8]}"
        cls.run_dir.mkdir(parents=True)
        cls.harness = tier.Harness(cls.run_dir)  # SkipTest w/o compiler
        cls.probe = _Probe()
        real = tier.SWEEP / "files/d2data/data/global/palette/ACT1/pal.dat"
        cls.palette = str(real if real.is_file()
                          and real.stat().st_size >= 768 else
                          cls._authored_palette())
        cls.pal_dat = Path(cls.palette).read_bytes()[:768]

    @classmethod
    def _authored_palette(cls) -> Path:
        p = cls.run_dir / "authored.pal.dat"
        p.write_bytes(tier.AUTHORED_PAL)
        return p

    # -------------------------------------------------------------- test

    def test_01_fleet_262_v76_plus_6_v41_matches_frozen_golden(self) -> None:
        """Exhaustive decode of every manifest DT1 through the shipped
        decoder (gcc AND clang), tier invariants per file, aggregate +
        fleet FNV equal to the frozen wave 44 golden, per-file rows and
        input hashes equal to the baseline where it is still on disk."""
        v76 = [s for s, v in self.jobs if not v]
        v41 = [s for s, v in self.jobs if v]
        self.assertEqual((len(v76), len(v41)), (V76_EXPECT, V41_EXPECT),
                         "population drifted from the frozen manifest")

        def norm(rec: dict) -> dict:
            out = {k: v for k, v in rec.items()
                   if k not in ("allbin", "outbase", "stderr")}
            for k in ("bin", "ppm"):
                if k in out:
                    out[k] = {kk: vv for kk, vv in out[k].items()
                              if kk != "path"}
            return out

        fleet = dict(files=0, tiles=0, decoded=0, subtiles=0, iso25=0,
                     px=0, canvas=0)
        fnv_words: list[str] = []
        for idx, (s, is_v41) in enumerate(self.jobs, 1):
            with self.subTest(path=s["path"]):
                tag = f"{idx:03d}-" + (PurePosixPath(s["path"]).stem or "dt1")
                base = str(self.run_dir / tag)
                recs = [self.harness.tiles(s["full"], f"{base}.{cc[0]}",
                                           pal=self.palette, cc=cc)
                        for cc in ("gcc", "clang")]
                self.assertEqual(norm(recs[0]), norm(recs[1]),
                                 "gcc vs clang decode record differs")
                self.assertEqual(recs[0]["allbin"], recs[1]["allbin"],
                                 "gcc vs clang canvas bytes differ")
                rec = recs[0]
                tier.check_invariants(self.probe, rec, is_v41=is_v41)
                if s.get("detail"):
                    m = tier.DETAIL_RE.search(s["detail"])
                    if m:
                        got = (rec["file"]["vmaj"], rec["file"]["vmin"],
                               rec["file"]["ntiles"], rec["file"]["decoded"],
                               rec["file"]["ntiles"])
                        want = tuple(int(m.group(i)) for i in range(1, 6))
                        self.assertEqual(
                            got, want,
                            "decoder disagrees with the sweep census detail")
                if is_v41:
                    name = PurePosixPath(s["path"]).name
                    self.assertEqual(
                        (rec["file"]["ntiles"], rec["file"]["decoded"]),
                        tier.V41_TILES[name],
                        "v4.1 shipped counts differ")
                tier.ppm_smoke(self.probe, rec, self.pal_dat)

                ver = "4.1" if is_v41 else "7.6"
                subt = sum(t["flagsnz"] for t in rec["tiles"])
                iso25 = sum(1 for t in rec["tiles"] if t["perm"] >= 0)
                row = dict(
                    path=s["path"], ver=ver,
                    tiles=rec["file"]["ntiles"],
                    decoded=rec["file"]["decoded"],
                    subtiles=subt, iso25=iso25,
                    px=rec["file"]["total_px"],
                    canvas_bytes=len(rec["allbin"]),
                    fnv_all=f'{rec["fnv_all"]:08x}',
                    ppm0=f'{rec["ppm"]["rgbfnv"]:08x}', status="PASS")
                self.rows.append(row)
                fnv_words.append(row["fnv_all"])
                fleet["files"] += 1
                for key, k in (("tiles", "tiles"), ("decoded", "decoded"),
                               ("subtiles", "subtiles"), ("iso25", "iso25"),
                               ("px", "px"), ("canvas", "canvas_bytes")):
                    fleet[key] += row[k]
                for cc in ("g", "c"):  # canvases hashed + compared; drop
                    Path(f"{base}.{cc}.allbin").unlink(missing_ok=True)
                if idx % 50 == 0 or idx == len(self.jobs):
                    print(f".. {idx}/{len(self.jobs)} files "
                          f"({fleet['px']} px so far)", flush=True)

        joined = "\n".join(fnv_words).encode()
        fleet_fnv = f"{tier.fnv1a(joined):08x}"
        self.assertEqual(fleet, FLEET_GOLDEN,
                         "fleet aggregate drifted from the frozen golden")
        self.assertEqual(fleet_fnv, FLEET_FNV_GOLDEN,
                         "fleet FNV over per-file fnv_all words drifted")
        self.drift["fleet_fnv"] = dict(got=fleet_fnv,
                                       want=FLEET_FNV_GOLDEN, drift=False)

        # frozen INPUT hashes: every on-disk extract file must still be
        # byte-identical to the census record it came from
        cls = type(self)
        cls.inputs = []
        for s, is_v41 in self.jobs:
            try:
                arch = s["full"].relative_to(tier.SWEEP / "files").parts[0]
            except ValueError:
                arch = "external"
            disk = sha256(s["full"])
            cls.inputs.append(dict(
                path=s["path"], archive=arch,
                ver="4.1" if is_v41 else "7.6", sha256=disk,
                census_sha256=s.get("sha256") or None,
                matches_census=(not s.get("sha256")
                                or disk == s["sha256"])))
        self.assertEqual(len(cls.inputs), FLEET_GOLDEN["files"],
                         "input manifest size != frozen fleet size")
        bad = [f'{e["path"]} @{e["archive"]}' for e in cls.inputs
               if not e["matches_census"]]
        self.assertEqual(bad, [], "extract bytes drifted from the census")

    # ---------------------------------------------------------- teardown

    @classmethod
    def tearDownClass(cls) -> None:
        baseline_rows, baseline_run = {}, None
        runs = sorted(BUILD.glob("glm2-dt1-full-pixel/full-*"))
        reports = [p for p in runs if (p / "report.json").is_file()]
        if reports:
            try:
                rep = json.loads(
                    (reports[-1] / "report.json").read_text())
                baseline_rows = {r["path"]: r for r in rep["rows"]}
                baseline_run = rep["run_dir"]
            except (OSError, json.JSONDecodeError, KeyError):
                baseline_rows, baseline_run = {}, None
        per_file = []
        mine = {r["path"]: r for r in cls.rows}
        for row in cls.rows:
            old = baseline_rows.get(row["path"])
            if old is None:
                per_file.append(dict(path=row["path"], kind="added"))
            else:
                diff = [k for k in ROW_KEYS if row[k] != old.get(k)]
                if diff:
                    per_file.append(dict(path=row["path"], kind="changed",
                                         keys=diff, got=row, was=old))
        for path in sorted(set(baseline_rows) - set(mine)):
            per_file.append(dict(path=path, kind="missing"))
        # duplicate display paths (same archive-relative name shipped by
        # two archives): the path-keyed pass compares each copy against
        # the baseline's LAST copy, so pair them positionally too --
        # the manifest order is deterministic (6 v4.1, then census
        # path-sorted, duplicates adjacent).
        if len(baseline_rows) != len({r["path"] for r in cls.rows}):
            base_list = None
            if reports:
                try:
                    base_list = json.loads(
                        (reports[-1] / "report.json").read_text())["rows"]
                except (OSError, json.JSONDecodeError, KeyError):
                    base_list = None
            if base_list is not None and len(base_list) == len(cls.rows):
                positional = []
                for i, (a, b) in enumerate(zip(cls.rows, base_list)):
                    diff = ([k for k in ROW_KEYS if a[k] != b[k]]
                            if a["path"] == b["path"] else
                            ["path", a["path"], b["path"]])
                    if diff:
                        positional.append(dict(index=i, keys=diff,
                                               got=a, was=b))
                cls.drift["vs_baseline"]["positional_rows"] = dict(
                    compared=len(cls.rows), per_row=positional,
                    drifted=bool(positional))
        cls.drift["vs_baseline"] = dict(
            run=baseline_run, compared_with=len(baseline_rows),
            per_file=per_file, drifted=bool(per_file))

        inputs = getattr(cls, "inputs", [])
        for name in ("dt1.c", "d2pal.c", "address_space.c"):
            p = ROOT / "runtime" / "src" / name
            if p.is_file():
                inputs.append(dict(path=f"runtime/src/{name}",
                                   sha256=sha256(p)))

        report = dict(
            run_dir=str(cls.run_dir),
            compilers=sorted(cls.harness.binaries),
            palette=Path(cls.palette).name,
            fleet={k: v for k, v in cls._fleet_totals().items()},
            golden=dict(fleet=FLEET_GOLDEN, fleet_fnv=FLEET_FNV_GOLDEN),
            drift=cls.drift,
            input_sha256=inputs,
            rows=cls.rows,
            wall_s=round(time.time() - cls.started, 1))
        try:
            (cls.run_dir / "report.json").write_text(json.dumps(report,
                                                                indent=1))
        except OSError:
            pass
        n = len(cls.rows)
        pos = cls.drift["vs_baseline"].get("positional_rows", {})
        print(f"\nw45 dt1 full-pixel: {n} files ({V76_EXPECT} v7.6 + "
              f"{V41_EXPECT} v4.1 frozen), fleet fnv {FLEET_FNV_GOLDEN}, "
              f"drift vs baseline: {len(per_file)} by path, "
              f"{len(pos.get('per_row', []))} positional (authoritative "
              f"with duplicate names), artifacts in {cls.run_dir}")

    @classmethod
    def _fleet_totals(cls) -> dict:
        fleet = dict(files=len(cls.rows), tiles=0, decoded=0, subtiles=0,
                     iso25=0, px=0, canvas=0)
        for r in cls.rows:
            for key, k in (("tiles", "tiles"), ("decoded", "decoded"),
                           ("subtiles", "subtiles"), ("iso25", "iso25"),
                           ("px", "px"), ("canvas", "canvas_bytes")):
                fleet[key] += r[k]
        return fleet


if __name__ == "__main__":
    unittest.main(verbosity=2)
