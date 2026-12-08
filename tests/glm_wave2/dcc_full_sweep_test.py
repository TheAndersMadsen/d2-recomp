#!/usr/bin/env python3
"""dcc_full_sweep_test.py — tracked regression gate: exhaustive DCC pixel-tier sweep.

Authored by glm2-dcc-full-sweep (wave 44) and promoted to the tracked suite
by root. Drives the glm2-dcc-pixel-tier dual-decoder machinery (shipped
runtime/src/dcc.c vs tools/celview.py's independent Python decoder) over
EVERY census-OK DCC. Skips cleanly when census evidence is absent (it
depends on the gitignored build/glm2-asset-census census.json produced by
tools/asset_census.py with the real extracted payload under priv/).

Original docstring of the promoted driver follows.
"""


from __future__ import annotations

import hashlib
import json
import re
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "glm_wave2"))

import dcc_spotcheck_test as spot  # noqa: E402  (predecessor's machinery)

CELCENSUS = ROOT / "build" / "glm2-asset-census"
HERE = ROOT / "build" / "glm2-dcc-sweep"
STATE = HERE / "state.json"
REPORT = HERE / "report.json"
DETAIL_RE = re.compile(r"v=(\d+) dirs=(\d+) frames_per_dir=(\d+)")


def load_ok_dccs() -> list[dict] | None:
    census = CELCENSUS / "run-001" / "census.json"
    if not census.is_file():
        return None  # no census evidence on this checkout: caller SKIPs
    extract = CELCENSUS / "extract-001"
    recs = [r for r in json.loads(census.read_text())["records"]
            if r.get("format", "").lower() == "dcc"
            and r.get("verdict") == "OK"]
    out = []
    for r in recs:
        full = spot.resolve_ci(extract, r["path"])
        if full is None:
            out.append(dict(rec=r, full=None, sha256=""))
            continue
        out.append(dict(rec=r, full=str(full), sha256=""))
    return out


def main() -> int:
    fresh = "--fresh" in sys.argv
    limit = None
    if "--limit" in sys.argv:
        limit = int(sys.argv[sys.argv.index("--limit") + 1])
    HERE.mkdir(parents=True, exist_ok=True)

    files = load_ok_dccs()
    if files is None:
        print("dcc-full-sweep: SKIP (no census evidence — run tools/asset_census.py "
              "against the real extracted payload first)")
        return 0
    unresolved = [f for f in files if f["full"] is None]
    files = [f for f in files if f["full"] is not None]
    t0 = time.time()

    state: dict = {}
    if STATE.is_file() and not fresh:
        try:
            state = json.loads(STATE.read_text()).get("files", {})
        except (json.JSONDecodeError, OSError):
            state = {}

    harness = spot.Harness(HERE)  # compiles gcc+clang, -Werror clean
    t_compile = time.time() - t0

    outbase = str(HERE / "cur")
    agree = disagree = skipped = 0
    total_frames = 0
    t_c = t_py = 0.0
    fams: dict[str, dict] = {}
    bad: list[dict] = []
    sha_drift: list[str] = []

    for i, f in enumerate(files):
        rec = f["rec"]
        path = rec["path"]
        full = Path(f["full"])
        data = full.read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        f["sha256"] = sha
        if rec.get("sha256") and rec["sha256"] != sha:
            sha_drift.append(path)
        prev = state.get(path)
        if prev and prev.get("sha256") == sha and prev.get("verdict") == "AGREE":
            agree += 1
            total_frames += prev["frames"]
            fam = spot.family_of(path)
            e = fams.setdefault(fam, dict(files=0, frames=0, agree=0))
            e["files"] += 1
            e["frames"] += prev["frames"]
            e["agree"] += 1
            skipped += 1
            continue

        tc0 = time.time()
        c = harness.decode(full, outbase, cc="gcc")
        t_c += time.time() - tc0
        tp0 = time.time()
        pdirs, pframes, blob = spot.python_decode(full)
        t_py += time.time() - tp0

        errs: list[str] = []
        # frame-count equality (C record vs Python vs header)
        nframes_c = len(c["frames"])
        if nframes_c != len(pframes):
            errs.append(f"frame count C={nframes_c} py={len(pframes)}")
        if nframes_c != c["header"]["dirs"] * c["header"]["fpd"]:
            errs.append("C frames != dirs*fpd")
        # census detail cross-check
        m = DETAIL_RE.search(rec.get("detail", ""))
        if m:
            hdr = (c["header"]["ver"], c["header"]["dirs"],
                   c["header"]["fpd"])
            if hdr != (int(m.group(1)), int(m.group(2)),
                       int(m.group(3))):
                errs.append(f"census detail mismatch {hdr} vs {m.groups()}")
        # invariants + per-direction accounting agreement
        if len(c["dirs"]) != c["header"]["dirs"]:
            errs.append("C direction count != header")
        for d, pd in zip(c["dirs"], pdirs):
            if d["exact"] != 1:
                errs.append(f"dir {d['di']}: streams_exact != 1")
            for name in ("ec", "pm", "et", "rp"):
                if d[name][0] != d[name][1]:
                    errs.append(f"dir {d['di']}: {name} read != declared")
            if not (0 <= d["endpad"] < 8):
                errs.append(f"dir {d['di']}: endpad {d['endpad']}")
            if pd["st"]["pcd_read"] != d["pcd"]:
                errs.append(f"dir {d['di']}: pcd C={d['pcd']} "
                            f"py={pd['st']['pcd_read']}")
            py_ep = spot.python_endpad(data, spot.celview.dcc_parse(data),
                                       d["di"], pd["st"])
            if py_ep != d["endpad"]:
                errs.append(f"dir {d['di']}: endpad C={d['endpad']} "
                            f"py={py_ep}")
        # frame dims + fnv agreement
        if [(x["di"], x["fi"], x["w"], x["h"]) for x in c["frames"]] != \
           [(x["di"], x["fi"], x["w"], x["h"]) for x in pframes]:
            errs.append("frame dimension table differs")
        if any(a["fnv"] != b["fnv"] for a, b in zip(c["frames"], pframes)):
            errs.append("per-frame FNV differs")
        # byte-identical full blob + minimal reproducer on mismatch
        first_diff = None
        if c["allbin"] != blob:
            a, b = c["allbin"], blob
            n = min(len(a), len(b))
            off = next((k for k in range(n) if a[k] != b[k]), n)
            first_diff = dict(offset=off,
                              c_len=len(a), py_len=len(b),
                              c_byte=(a[off] if off < len(a) else None),
                              py_byte=(b[off] if off < len(b) else None),
                              frame=(_frame_of(off, c["frames"])))
            errs.append(f"pixel blob differs at byte {off}")
        entry = dict(sha256=sha, frames=nframes_c,
                     fnv_all=f'{c["fnv_all"]:08x}',
                     endpad_max=max(d["endpad"] for d in c["dirs"]),
                     verdict="AGREE" if not errs else "DISAGREE")
        if errs:
            disagree += 1
            entry["errors"] = errs
            bad.append(dict(path=path, sha256=sha, **entry,
                            first_diff=first_diff))
        else:
            agree += 1
        total_frames += nframes_c
        fam = spot.family_of(path)
        e = fams.setdefault(fam, dict(files=0, frames=0, agree=0))
        e["files"] += 1
        e["frames"] += nframes_c
        e["agree"] += 0 if errs else 1
        state[path] = entry
        if (i + 1) % 50 == 0 or i + 1 == len(files):
            STATE.write_text(json.dumps(
                {"files": state, "elapsed_s": round(time.time() - t0, 1)},
                indent=1))
            print(f"[{i + 1}/{len(files)}] agree={agree} disagree={disagree} "
                  f"({time.time() - t0:.1f}s)", flush=True)
        if limit and i + 1 >= limit:
            break

    total_files = agree + disagree
    pct = 100.0 * agree / total_files if total_files else 0.0
    report = dict(
        files=len(files), unresolved=len(unresolved), compared=total_files,
        agreed=agree, disagreed=disagree, agreement_pct=round(pct, 3),
        frames=total_frames, skipped_resume=skipped,
        sha_drift=sha_drift, families=fams, disagreements=bad,
        budget=dict(compile_s=round(t_compile, 2), c_decode_s=round(t_c, 2),
                    py_decode_s=round(t_py, 2),
                    total_s=round(time.time() - t0, 2)),
        harness={k: str(v) for k, v in harness.binaries.items()},
    )
    REPORT.write_text(json.dumps(report, indent=1))
    STATE.write_text(json.dumps({"files": state}, indent=1))
    print(f"\nSWEEP: {total_files} files / {total_frames} frames / "
          f"agreement {agree}/{total_files} = {pct:.3f}%  "
          f"(disagreements {disagree}, resume-skipped {skipped})")
    print(f"BUDGET: compile {t_compile:.1f}s  C {t_c:.1f}s  "
          f"Python {t_py:.1f}s  total {time.time() - t0:.1f}s")
    for p in bad[:10]:
        fd = p.get("first_diff") or {}
        print(f"DISAGREE {p['path']} sha={p['sha256'][:8]} "
              f"frame={fd.get('frame')} off={fd.get('offset')} "
              f"{p['errors']}")
    return 0 if not bad else 1


def _frame_of(off: int, frames: list[dict]) -> int | None:
    """Map a flat byte offset in the concatenated blob to (di, fi)."""
    cur = 0
    for f in frames:
        n = f["w"] * f["h"]
        if off < cur + n:
            return f["di"] * 1000 + f["fi"]
        cur += n
    return None


if __name__ == "__main__":
    sys.exit(main())
