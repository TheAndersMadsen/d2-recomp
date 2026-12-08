#!/usr/bin/env python3
"""dcc_dirs16_full_test.py — exhaustive dirs=16 tier: cap-lift machinery.

Lane: wave 44 glm2-dcc-dirs16-full. Lifts glm2-dcc-dirs16's 18-file
stratified sample cap to EVERY census-OK dirs=16 DCC of the
ASSET_SWEEP_FULL census (~14.4k files / ~2.84M frames). The comparison
machinery is the predecessors', imported UNCHANGED
(tests/glm_wave2/dcc_dirs16_test.py); the cap lives in its stratify(),
which the full-sweep driver never calls.

This suite exercises the cap-lifting machinery on SYNTHETIC fixtures:

  1. Population math: census-OK + dirs-EXACTLY-16 + on-disk filters,
     first-archive sha ownership, determinism (no game bytes needed).
  2. Cap lifting: a >18-file population survives intact (vs the sample
     lane's TARGET_FILES cap) — the full tier compares everything.
  3. Resume semantics: only prior AGREE rows with matching sha256 skip;
     drift / DISAGREE / unknown re-verify; the plan hashes every file.
  4. Worker verify path: the authored 16-direction fixture of the
     sample lane through the driver's verify_with() (real gcc harness).

The REAL exhaustive run is minutes of wall and lives in the resumable
driver (game bytes stay under build/glm2-dcc-dirs16-full/):

    python3 build/glm2-dcc-dirs16-full/run_dirs16_full.py   # real run

It is opt-in here: set DCC_DIRS16_FULL_RUN=1 to have this suite invoke
the driver (resuming any completed work) and audit its report; without
census evidence — or without the env — the real leg is SKIP.
"""
from __future__ import annotations

import hashlib
import json
import os
import subprocess
import sys
import time
import unittest
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests" / "glm_wave2"))
sys.path.insert(0, str(ROOT / "build" / "glm2-dcc-dirs16-full"))

import dcc_dirs16_test as lane  # noqa: E402  (sample lane machinery)
import run_dirs16_full as full  # noqa: E402  (this lane's driver)

OUTBASE = ROOT / "build" / "glm2-dcc-dirs16-full"


def synth_record(path: str, fpd: int, sha: str, dirs: int = 16,
                 v: str = "OK", fmt: str = "dcc") -> dict:
    return dict(fmt=fmt, v=v, n=path.replace("/", "\\"),
                d=f"v=6 dirs={dirs} frames_per_dir={fpd} "
                  f"decoded={dirs}/{dirs} streams_exact={dirs}",
                sz=100, sha=sha, p="")


class SynthTree:
    """Real (tiny, authored) files so parse_record's on-disk filter
    passes; candidates look exactly like census-derived ones."""

    def __init__(self) -> None:
        self.dir = OUTBASE / f"synth-{time.strftime('%H%M%S')}" \
                             f"-{uuid.uuid4().hex[:6]}"
        self.dir.mkdir(parents=True, exist_ok=True)

    def file(self, name: str, payload: bytes = b"dcc-fixture") -> str:
        p = self.dir / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(payload)
        return str(p)

    def archives(self, spec: list[tuple[str, str, int, str]],
                 dirs: int = 16, sha_from_content: bool = False) -> dict:
        # spec: (archive, name, fpd, sha); payload = name -> distinct bytes
        out: dict[str, dict] = {}
        for arch, name, fpd, sha in spec:
            rec = synth_record(name, fpd, sha, dirs=dirs)
            payload = name.encode()
            if sha_from_content:
                rec["sha"] = hashlib.sha256(payload).hexdigest()
            rec["p"] = self.file(name, payload)
            out.setdefault(arch, {"records": []})["records"].append(rec)
        return out


class DccDirs16FullMachinery(unittest.TestCase):
    """Cap-lift machinery on synthetic fixtures; no census needed."""

    def test_01_population_math_synthetic(self) -> None:
        """Population = census-OK dcc records with dirs EXACTLY 16 that
        resolve on disk, sha-deduped first-archive-wins, no cap."""
        t = SynthTree()
        spec = [("d2char", "b/a.dcc", 8, "s1"),
                ("d2data", "a/z.dcc", 16, "s2"),
                ("d2exp", "c/m.dcc", 40, "s3")]
        archives = t.archives(spec)
        # sha duplicate across archives: first in ARCH_ORDER owns it
        archives["d2exp"]["records"].append(dict(
            synth_record("d/z.dcc", 16, "s2"),
            p=t.file("d/z.dcc", b"z")))
        # non-qualifying: dirs=1, FAIL verdict, wrong fmt, substring trap
        archives["d2data"]["records"] += [
            dict(synth_record("e/one.dcc", 8, "s4", dirs=1),
                 p=t.file("e/one.dcc")),
            dict(synth_record("e/bad.dcc", 8, "s5", v="FAIL"),
                 p=t.file("e/bad.dcc")),
            dict(synth_record("e/dc6.dcc", 8, "s6", fmt="dc6"),
                 p=t.file("e/dc6.dcc")),
        ]
        pop = full.population_from(archives)
        self.assertEqual([(c["path"], c["archive"]) for c in pop],
                         [("a/z.dcc", "d2data"), ("b/a.dcc", "d2char"),
                          ("c/m.dcc", "d2exp")],
                         "dirs=1/FAIL/dc6 must drop; sha dup: "
                         "d2data owns z.dcc over d2exp")
        self.assertTrue(all(c["fpd"] in (8, 16, 40) for c in pop))
        # missing on disk -> dropped (the SKIP evidence gate side); the
        # dropped owner's sha-duplicate now legitimately qualifies
        archives["d2data"]["records"][0]["p"] = "/nonexistent"
        self.assertEqual([c["path"] for c in full.population_from(archives)],
                         ["b/a.dcc", "c/m.dcc", "d/z.dcc"])
        # dirs=160 substring must NOT qualify (strict == 16)
        rec = dict(synth_record("f/wide.dcc", 8, "s7", dirs=160),
                   p=t.file("f/wide.dcc"))
        archives2 = {"d2data": {"records": [rec]}}
        self.assertEqual(full.population_from(archives2), [])
        # determinism
        archives["d2data"]["records"][0]["p"] = t.file("a/z.dcc", b"z")
        self.assertEqual([(c["path"], c["archive"]) for c in
                          full.population_from(archives)],
                         [(c["path"], c["archive"]) for c in pop])

    def test_02_cap_lifting(self) -> None:
        """A >TARGET_FILES population survives intact: the full tier
        compares everything, the sample lane's stratify() caps at 18."""
        t = SynthTree()
        spec = [(lane.ARCH_ORDER[i % 3], f"p{i:03d}.dcc",
                 (i % 9) * 4 + 4, f"sha{i:03d}") for i in range(40)]
        pop = full.population_from(t.archives(spec))
        self.assertEqual(len(pop), 40, "population must not be capped")
        self.assertLessEqual(len(lane.stratify(pop)), lane.TARGET_FILES)
        self.assertEqual([c["path"] for c in full.population_from(
            t.archives(spec))], [c["path"] for c in pop])
        # driver-side load_population mirrors the SKIP evidence gate
        self.assertIsInstance(full.load_population(), list)

    def test_03_resume_semantics(self) -> None:
        """resume_ok: prior AGREE + same sha only. plan(): hashes every
        file, counts drift, pending = population minus resume hits."""
        self.assertFalse(full.resume_ok(None, "aa"))
        self.assertFalse(full.resume_ok(dict(verdict="DISAGREE",
                                             sha256="aa"), "aa"))
        self.assertFalse(full.resume_ok(dict(verdict="AGREE",
                                             sha256="bb"), "aa"))
        self.assertTrue(full.resume_ok(dict(verdict="AGREE",
                                            sha256="aab"), "aa"))
        # plan over real files (census shas match content): r1 resumed,
        # r2 drifted (mutated after a prior AGREE), r3 prior DISAGREE
        t = SynthTree()
        spec = [("d2data", "r1.dcc", 8, ""), ("d2data", "r2.dcc", 8, ""),
                ("d2data", "r3.dcc", 8, "")]
        pop = full.population_from(
            t.archives(spec, sha_from_content=True))
        Path(pop[1]["full"]).write_bytes(b"mutated-r2")
        sha1 = hashlib.sha256(b"r1.dcc").hexdigest()
        sha2 = hashlib.sha256(b"r2.dcc").hexdigest()  # pre-mutation sha
        old = {pop[0]["path"]: dict(verdict="AGREE",
                                    sha256=sha1[:8], frames=128),
               pop[1]["path"]: dict(verdict="AGREE",
                                    sha256=sha2[:8], frames=128),
               pop[2]["path"]: dict(verdict="DISAGREE", sha256="ff",
                                    frames=0)}
        pending, skipped, drift = full.plan(pop, old)
        self.assertEqual(skipped, 1)
        self.assertEqual([c["path"] for c in pending],
                         ["r2.dcc", "r3.dcc"],
                         "changed bytes and DISAGREE must re-verify; "
                         "drift overrides a prior AGREE")
        self.assertEqual(drift, ["r2.dcc"], "sha drift must be flagged")
        self.assertTrue(all("sha_now" in c for c in pop))
        # rewrite a resumed file: it must fall back into pending
        Path(pop[0]["full"]).write_bytes(b"mutated-r1")
        pending2, skipped2, drift2 = full.plan(pop, old)
        self.assertEqual(skipped2, 0)
        self.assertEqual(drift2, ["r1.dcc", "r2.dcc"])

    def test_04_worker_verify_path_authored_fixture(self) -> None:
        """The sample lane's authored 16-direction DCC through the
        driver's verify_with() (gcc): AGREE row, 16 frames; a wrong
        census sha is caught as drift by the same path."""
        run = OUTBASE / f"machinery-{time.strftime('%Y%m%d-%H%M%S')}" \
                        f"-{uuid.uuid4().hex[:6]}"
        run.mkdir(parents=True, exist_ok=True)
        path = run / "dirs16.dcc"
        dcc = lane.build_dirs16_dcc()
        path.write_bytes(dcc)
        try:
            harness = lane.spot.Harness(run)  # gcc+clang, -Werror
        except unittest.SkipTest as exc:  # pragma: no cover
            raise unittest.SkipTest(f"compiler unavailable: {exc}")
        c = dict(archive="synth", path="dirs16.dcc", full=str(path),
                 fpd=1, size=len(dcc), sha="",
                 detail=f"v=2 dirs=16 frames_per_dir=1 decoded=16/16 "
                        f"streams_exact=16")
        row = full.verify_with(harness, c)
        self.assertEqual(row["verdict"], "AGREE", row.get("errors"))
        self.assertEqual((row["dirs"], row["frames"], row["fpd"]),
                         (16, 16, 1))
        self.assertEqual(row["fnv_all"],
                         f'{lane.spot.fnv1a(lane.DIR16_PIXELS * 16):08x}')
        self.assertLess(row["endpad_max"], 8)
        # census-sha drift surfaces through the identical code path
        bad = dict(c, sha="deadbeef" * 8)
        row2 = full.verify_with(harness, bad)
        self.assertIn("census sha256 drift", row2["errors"])
        self.assertEqual(row2["verdict"], "DISAGREE")


# ------------------------------------------------------------------ #
# Real exhaustive run: documented opt-in, SKIP without evidence       #
# ------------------------------------------------------------------ #

class DccDirs16FullReal(unittest.TestCase):
    """Opt-in audit of the real exhaustive sweep (DCC_DIRS16_FULL_RUN=1
    + build/glm2-asset-sweep census). Without either: SKIP."""

    def test_01_full_sweep_report(self) -> None:
        if os.environ.get("DCC_DIRS16_FULL_RUN") != "1":
            self.skipTest(
                "opt-in only: run build/glm2-dcc-dirs16-full/"
                "run_dirs16_full.py (or DCC_DIRS16_FULL_RUN=1) — "
                "minutes of wall, resumable")
        pop = full.load_population()
        if len(pop) < lane.MIN_FILES:
            self.skipTest(
                f"no dirs=16 census evidence under {lane.SWEEP}"
                f"/state.json (need >= {lane.MIN_FILES} resolvable); "
                "run tools/asset_sweep_full.py first")
        proc = subprocess.run(
            [sys.executable,
             str(ROOT / "build" / "glm2-dcc-dirs16-full" /
                 "run_dirs16_full.py")],
            cwd=ROOT, capture_output=True, text=True, timeout=3600)
        self.assertEqual(proc.returncode, 0,
                         f"sweep failed:\n{proc.stdout[-2000:]}\n"
                         f"{proc.stderr[-2000:]}")
        rep = json.loads((OUTBASE / "report.json").read_text())
        self.assertEqual(rep["population"], len(pop))
        self.assertEqual(rep["disagreed"], 0, rep["failures"][:5])
        self.assertEqual(rep["agreement_pct"], 100.0)
        self.assertEqual(rep["compared"], rep["population"])
        self.assertEqual(sum(d["files"] for d in rep["per_fpd"].values()),
                         rep["compared"])
        self.assertEqual(sum(d["frames"] for d in rep["per_fpd"].values()),
                         rep["frames"])
        for d in rep["per_fpd"].values():  # per-fpd rollup all-agrees
            self.assertEqual(d["agree"], d["files"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
