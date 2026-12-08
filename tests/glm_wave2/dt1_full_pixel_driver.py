#!/usr/bin/env python3
"""Full-coverage driver for the DT1 pixel tier (wave 44 glm2-dt1-full-pixel).

The pixel tier (dt1_pixel_tier_test.py) proves the method on a
deterministic 16-file v7.6 sample + the 6 shipped v4.1 tilesets; this
driver scales the SAME machinery, UNMODIFIED, to the whole census: every
census-OK v7.6 DT1 (262) + all 6 v4.1 files under the asset-sweep
extract (build/glm2-asset-sweep/, DT1_PIXEL_EVIDENCE overrides).

Per file, exactly the tier's invariants, fleet-wide:
  - full decode through the generated C helper (links ONLY
    runtime/src/{dt1,d2pal,address_space.c}; gcc AND clang, both built
    -Wall -Wextra -Werror), gcc vs clang decode records identical
    (per-tile stats, FNVs, allbin bytes, PPM bytes);
  - check_invariants: size classes, orientation range, block coords,
    decoded-count coherence, 5x5 subtile-cover permutations;
  - census agreement: decoder tiles/decoded == the sweep's census
    detail string (v7.6), DT1_V41.md shipped counts (v4.1);
  - ppm_smoke: selected tile palette-applied via d2pal == the Python
    recomposition of the helper's .bin indices + palette bytes.

Artifacts land in a unique dir under build/glm2-dt1-full-pixel/
(gitignored): harness sources + binaries, per-file .bin/.ppm,
report.json (aggregate + the full per-file FNV table).  Per-file
.allbin canvases are hashed/compared in memory, then deleted (the
report keeps their byte counts; the goldens re-prove allbin exactness).

Skips cleanly (exit 0) when the sweep extract or compilers are absent;
any per-file failure is recorded with a traceback and exits non-zero.

Run:  python3 tests/glm_wave2/dt1_full_pixel_driver.py
"""
from __future__ import annotations

import json
import sys
import time
import traceback
import unittest
import uuid
from pathlib import Path, PurePosixPath

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import dt1_pixel_tier_test as tier  # the pixel-tier machinery, unmodified


class _Probe(unittest.TestCase):
    """Assertion host for the tier's invariant helpers (never run)."""

    def runTest(self) -> None:
        pass


def main() -> int:
    t0 = time.time()
    if not (tier.SWEEP / "state.json").is_file():
        print(f"SKIP: asset-sweep state.json absent under {tier.SWEEP}")
        return 0
    v76 = sorted(tier.sweep_ok_dt1s(), key=lambda r: r["path"])
    v41 = tier.v41_files()
    if not v76 and not v41:
        print(f"SKIP: no census-OK DT1 files on disk under {tier.SWEEP}")
        return 0

    stamp = time.strftime("%Y%m%d-%H%M%S")
    run_dir = (tier.BUILD / "glm2-dt1-full-pixel" /
               f"full-{stamp}-{uuid.uuid4().hex[:8]}")
    run_dir.mkdir(parents=True)

    real = tier.SWEEP / "files/d2data/data/global/palette/ACT1/pal.dat"
    if real.is_file() and real.stat().st_size >= 768:
        palette, pal_kind = str(real), "real ACT1 pal.dat"
    else:
        p = run_dir / "authored.pal.dat"
        p.write_bytes(tier.AUTHORED_PAL)
        palette, pal_kind = str(p), "authored 768B palette"
    pal_dat = Path(palette).read_bytes()[:768]

    try:
        harness = tier.Harness(run_dir)
    except unittest.SkipTest as exc:
        print(f"SKIP: {exc}")
        return 0
    probe = _Probe()

    rows: list[dict] = []
    failures: list[dict] = []
    fleet = dict(files=0, tiles=0, decoded=0, subtiles=0, iso25=0,
                 px=0, canvas=0)
    fnv_words: list[str] = []

    def norm(rec: dict) -> dict:
        """Path-stripped copy for the cross-compiler comparison (the
        pristine record keeps its .bin/.ppm paths for ppm_smoke)."""
        out = {k: v for k, v in rec.items()
               if k not in ("allbin", "outbase", "stderr")}
        for k in ("bin", "ppm"):
            if k in out:
                out[k] = {kk: vv for kk, vv in out[k].items()
                          if kk != "path"}
        return out

    def run_one(idx: int, s: dict, is_v41: bool) -> None:
        tag = f"{idx:03d}-" + (PurePosixPath(s["path"]).stem or "dt1")
        base = str(run_dir / tag)
        recs = [harness.tiles(s["full"], f"{base}.{cc[0]}",
                              pal=palette, cc=cc)
                for cc in ("gcc", "clang")]
        if (norm(recs[0]) != norm(recs[1])
                or recs[0]["allbin"] != recs[1]["allbin"]):
            raise AssertionError("gcc vs clang decode record differs")
        rec = recs[0]
        tier.check_invariants(probe, rec, is_v41=is_v41)
        if s.get("detail"):
            m = tier.DETAIL_RE.search(s["detail"])
            if m:
                got = (rec["file"]["vmaj"], rec["file"]["vmin"],
                       rec["file"]["ntiles"], rec["file"]["decoded"],
                       rec["file"]["ntiles"])
                want = (int(m.group(1)), int(m.group(2)), int(m.group(3)),
                        int(m.group(4)), int(m.group(5)))
                if got != want:
                    raise AssertionError(
                        f"decoder disagrees with the sweep census detail: "
                        f"{got} != {want}")
        if is_v41:
            name = PurePosixPath(s["path"]).name
            got = (rec["file"]["ntiles"], rec["file"]["decoded"])
            if got != tier.V41_TILES[name]:
                raise AssertionError(
                    f"v4.1 shipped counts differ: {got} != "
                    f"{tier.V41_TILES[name]}")
        tier.ppm_smoke(probe, rec, pal_dat)

        ver = "4.1" if is_v41 else "7.6"
        subt = sum(t["flagsnz"] for t in rec["tiles"])
        iso25 = sum(1 for t in rec["tiles"] if t["perm"] >= 0)
        rows.append(dict(
            path=s["path"], ver=ver,
            tiles=rec["file"]["ntiles"], decoded=rec["file"]["decoded"],
            subtiles=subt, iso25=iso25,
            px=rec["file"]["total_px"], canvas_bytes=len(rec["allbin"]),
            fnv_all=f'{rec["fnv_all"]:08x}',
            ppm0=f'{rec["ppm"]["rgbfnv"]:08x}', status="PASS"))
        fnv_words.append(f'{rec["fnv_all"]:08x}')
        fleet["files"] += 1
        fleet["tiles"] += rec["file"]["ntiles"]
        fleet["decoded"] += rec["file"]["decoded"]
        fleet["subtiles"] += subt
        fleet["iso25"] += iso25
        fleet["px"] += rec["file"]["total_px"]
        fleet["canvas"] += len(rec["allbin"])
        for cc in ("g", "c"):  # canvases hashed + compared; drop the files
            Path(f"{base}.{cc}.allbin").unlink(missing_ok=True)

    jobs = [(s, True) for s in v41] + [(s, False) for s in v76]
    for idx, (s, is_v41) in enumerate(jobs, 1):
        try:
            run_one(idx, s, is_v41)
        except Exception:
            failures.append(dict(path=s["path"],
                                 error=traceback.format_exc()))
            print(f"FAIL {idx}/{len(jobs)} {s['path']}", flush=True)
        else:
            if idx % 50 == 0 or idx == len(jobs):
                print(f".. {idx}/{len(jobs)} files "
                      f"({fleet['px']} px so far)", flush=True)

    fleet_fnv = tier.fnv1a("\n".join(fnv_words).encode())
    report = dict(
        run_dir=str(run_dir), compilers=sorted(harness.binaries),
        palette=pal_kind, fleet=fleet,
        fleet_fnv_over_per_file_fnv_all=f"{fleet_fnv:08x}",
        note="per-file FNV words in run order (6 v4.1, then the v7.6 "
             "census sorted by path), FNV-1a over the newline-joined "
             "words; per-file rows are the pixel-tier invariants at "
             "full scale, gcc == clang on every file",
        failures=failures, rows=rows)
    (run_dir / "report.json").write_text(json.dumps(report, indent=1))

    print(f"\ndt1 full-pixel sweep: {fleet['files']}/{len(jobs)} files PASS "
          f"({len(v76)} v7.6 + {len(v41)} v4.1), gcc == clang on every "
          f"file, {len(failures)} failures")
    print(f"  tiles={fleet['tiles']} decoded={fleet['decoded']} "
          f"subtiles(flagsnz)={fleet['subtiles']} iso25={fleet['iso25']} "
          f"pixels={fleet['px']} canvas_bytes={fleet['canvas']}")
    print(f"  fleet fnv(fnv_all words, run order) = {fleet_fnv:08x}  "
          f"palette: {pal_kind}")
    print(f"  artifacts: {run_dir} ({time.time() - t0:.1f} s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
