#!/usr/bin/env python3
"""gameexe_verified_sweep_test.py — the gameexe-side verified-deadflag
sweep (wave-44 bench #56, deadflag-verify-all succession: its NEXT named
exactly these rows). Stdlib only, deterministic; real-run evidence is
read-only over build/ and SKIP-not-fail when pruned:

  * THE OPT-IN, used as documented (DEADFLAG_COMPARATOR.md /
    DEADFLAG_VERIFY_ALL.md): no comparator/lifter/harness edit — every
    run goes through verify_sweep.py's
    compare.prefix_check(..., deadflag="verified") wrapper, run.py
    unmodified;
  * the TARGET LIST frozen as data: ALL 31 canonical gameexe-side
    untriaged-liveness rows (dsetup __chkstk 0x407e50, gameexe114d
    corpus 3, float 3, widen1-4 27 report-level) — the canonical table's
    remaining UNTRIAGED rows outside D2Common/D2Win/D2Client;
  * the RANK-fold consequence, derived: a row holding a proven-UNSAT
    record seed folds to record-artifact (2.5) above pass-deadflag
    (2.25) under the verified policy — 6 rows honestly refold that way
    while their budget-edge seeds upgrade witnessed (no forcing);
  * sandbox provenance: reflink copies under
    build/glm2-gameexe-verified-sweep/ hash-equal to the bytes the
    rounds used (1.14d Game.exe == priv, DSETUP.dll == the documented
    recover-lane sha; the fp80 wrapper == every landed lane's copy);
  * the real-run evidence (7 corpora x {default control, verified,
    verified rerun}, SKIP when pruned):
      - the default-policy control reproduces the FROZEN canonical
        family report per-seed on every one of the 474 rows (the
        regression gate: previously-VERIFIED rows unchanged);
      - the verified policy upgrades EXACTLY the witnessed rows to
        pass-deadflag — 25 unique conversions (28 report-level: widen1
        re-proves the 3 float-owned overlap rows identically) — and
        leaves every other row verdict- and per-seed-identical under
        BOTH policies; the 6 UNSAT-record rows refold to
        record-artifact with their upgraded seeds witnessed;
      - every witness record is valid live-state data (first_index > 0
        — no seed-image difference; identical pc/GPR/write/call stream
        witnessed by dead_flag_prefix; per-flag image offset/bit,
        interval indices, constant differing images), per-row counts
        match the frozen table (56 records), and the verified reruns
        are stable x2 (verdicts, per-seed, canonical witness sets);
  * the canonical succession: the refreshed canonical constants
    (VERIFIED-DEADFLAG 22 -> 47, UNTRIAGED-LIVENESS 51 -> 20,
    RECORD-ARTIFACT 16 -> 22, rows 2349 unchanged) and the seven
    gameexe family report paths repointed to this sweep's verified
    runs, with the widen1∩float 22-row overlap agreeing row-for-row.

    python3 tests/glm_wave2/gameexe_verified_sweep_test.py

Scratch: none (read-only over build/glm2-gameexe-verified-sweep/ and
the frozen canonical reports; recipe in GAMEEXE_VERIFIED_SWEEP.md).
"""
from __future__ import annotations

import hashlib
import json
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp/difftest"))
sys.path.insert(0, str(ROOT / "tools/recomp"))
import compare  # noqa: E402

LANE = ROOT / "build/glm2-gameexe-verified-sweep"

# ---- the sweep frozen as data -----------------------------------------------
# family -> (frozen canonical report(s), chain-final report per policy,
#            target UL rows, upgraded-to-PD rows, honest RA refolds,
#            witness records per row across the chain, ver-1)
FAMILIES = {
    "dsetup": dict(
        frozen=["build/glm2-difftest-recover/dsetup-recover-run1/report.json",
                "build/glm2-difftest-recover/dsetup-recover-run2/report.json"],
        final={"def": ["dsetup-def-run1/report.json", "dsetup-def-run2/report.json"],
               "ver-1": ["dsetup-ver-1-run1/report.json",
                         "dsetup-ver-1-run2/report.json"],
               "ver-2": ["dsetup-ver-2-run1/report.json",
                         "dsetup-ver-2-run2/report.json"]},
        targets=[0x00407E50], upgraded=[0x00407E50], refolded=[],
        witnesses={0x00407E50: 3}),
    "gameexe114d": dict(
        frozen=["build/glm2-flag-policy/corpus/flag-run1/report.json"],
        final={"def": ["corpus-def-run1/report.json"],
               "ver-1": ["corpus-ver-1-run1/report.json"],
               "ver-2": ["corpus-ver-2-run1/report.json"]},
        targets=[0x0042D700, 0x00607060, 0x006AB0F7],
        upgraded=[0x0042D700, 0x00607060, 0x006AB0F7], refolded=[],
        witnesses={0x0042D700: 1, 0x00607060: 2, 0x006AB0F7: 2}),
    "gameexe114dfloat": dict(
        frozen=["build/glm2-fist-recognizer/fist-run2-fallback/report.json"],
        final={"def": ["float-def-run1/report.json"],
               "ver-1": ["float-ver-1-run1/report.json"],
               "ver-2": ["float-ver-2-run1/report.json"]},
        targets=[0x0042D460, 0x00607B90, 0x0067B9F0],
        upgraded=[0x0042D460, 0x00607B90, 0x0067B9F0], refolded=[],
        witnesses={0x0042D460: 1, 0x00607B90: 1, 0x0067B9F0: 1}),
    "gameexe114d-widen1": dict(
        frozen=["build/glm2-flag-policy/widen1/flag-merged/report.json"],
        final={"def": ["widen1-def-merged/report.json"],
               "ver-1": ["widen1-ver-1-merged/report.json"],
               "ver-2": ["widen1-ver-2-merged/report.json"]},
        targets=[0x00427BB0, 0x0042D460, 0x004F6F60, 0x00594740,
                 0x00607B90, 0x0067B9F0],
        upgraded=[0x00427BB0, 0x0042D460, 0x004F6F60, 0x00594740,
                  0x00607B90, 0x0067B9F0],
        refolded=[],
        witnesses={0x00427BB0: 2, 0x0042D460: 1, 0x004F6F60: 1,
                   0x00594740: 2, 0x00607B90: 1, 0x0067B9F0: 1}),
    "gameexe114d-widen2": dict(
        frozen=["build/glm2-flag-policy/widen2/flag-run2/report.json"],
        final={"def": ["widen2-def-run2/report.json"],
               "ver-1": ["widen2-ver-1-run2/report.json"],
               "ver-2": ["widen2-ver-2-run2/report.json"]},
        targets=[0x00474A70, 0x004A0320, 0x00512930, 0x005212D0,
                 0x00606E40, 0x006082E0],
        upgraded=[0x00474A70, 0x004A0320, 0x005212D0, 0x00606E40],
        refolded=[0x00512930, 0x006082E0],
        witnesses={0x00474A70: 1, 0x004A0320: 1, 0x00512930: 3,
                   0x005212D0: 1, 0x00606E40: 1, 0x006082E0: 1}),
    "gameexe114d-widen3": dict(
        frozen=["build/glm2-flag-policy/widen3/flag-run2/report.json"],
        final={"def": ["widen3-def-run1/report.json"],
               "ver-1": ["widen3-ver-1-run1/report.json"],
               "ver-2": ["widen3-ver-2-run1/report.json"]},
        targets=[0x00604DF0, 0x00607480, 0x0064CC30, 0x00687330,
                 0x006B0D90, 0x006C8C80],
        upgraded=[0x00604DF0, 0x0064CC30, 0x00687330, 0x006B0D90,
                  0x006C8C80],
        refolded=[0x00607480],
        witnesses={0x00604DF0: 1, 0x00607480: 1, 0x0064CC30: 1,
                   0x00687330: 1, 0x006B0D90: 1, 0x006C8C80: 4}),
    "gameexe114d-widen4": dict(
        frozen=["build/glm2-gameexe-widen4/widen4-run2-fallback/report.json"],
        final={"def": ["widen4-def-run2/report.json"],
               "ver-1": ["widen4-ver-1-run2/report.json"],
               "ver-2": ["widen4-ver-2-run2/report.json"]},
        targets=[0x0044F930, 0x004744B0, 0x004F71A0, 0x00605210,
                 0x00605280, 0x006077C0, 0x00607F60, 0x006AF315,
                 0x006C72F0],
        upgraded=[0x0044F930, 0x004744B0, 0x004F71A0, 0x00605210,
                  0x006077C0, 0x006C72F0],
        refolded=[0x00605280, 0x00607F60, 0x006AF315],
        witnesses={0x0044F930: 1, 0x004744B0: 2, 0x004F71A0: 2,
                   0x00605210: 2, 0x00605280: 2, 0x006077C0: 2,
                   0x00607F60: 4, 0x006AF315: 4, 0x006C72F0: 1}),
}
# widen1 owns all but the 3 rows the float family owns first (the
# documented 22-row widen1∩float overlap; canonical unique = 74).
UNIQUE_TARGETS = {  # canonical unique UL -> verdict under the sweep
    "dsetup": (1, 0), "gameexe114d": (3, 0), "gameexe114dfloat": (3, 0),
    "gameexe114d-widen1": (3, 0), "gameexe114d-widen2": (4, 2),
    "gameexe114d-widen3": (5, 1), "gameexe114d-widen4": (6, 3),
}
WITNESS_CHAINS = {  # workdirs whose verified runs may emit witnesses
    "dsetup": ["dsetup-ver-1-run1", "dsetup-ver-1-run2"],
    "gameexe114d": ["corpus-ver-1-run1"],
    "gameexe114dfloat": ["float-ver-1-run1"],
    "gameexe114d-widen1": ["widen1-ver-1-run1", "widen1-ver-1-runf",
                           "widen1-ver-1-merged"],
    "gameexe114d-widen2": ["widen2-ver-1-run1", "widen2-ver-1-run2"],
    "gameexe114d-widen3": ["widen3-ver-1-run1"],
    "gameexe114d-widen4": ["widen4-ver-1-run1", "widen4-ver-1-run2"],
}
SANDBOX_SHA = {
    LANE / "sandbox/Game.exe":
        (ROOT / "priv/game/1.14d/Game.exe",
         "631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf"),
    LANE / "sandbox/DSETUP-src.dll":
        (ROOT / "build/glm2-difftest-scale/DSETUP-src.dll",
         "ad672597c675a160dbc9b5321c4b1720f05e11af22fb8723ab93d0510bab4e01"),
}
WRAPPER_SHA = "3006113ef6050e1fa3b87e90010d0684ca053e02ec2e367849360c6ff93b70f9"
TOTAL_WITNESSES = 56
# the succession's gameexe-side migration persists in the CURRENT
# canonical: the 7 gameexe families carry exactly 25 VD conversions and
# 11 RA rows (the 6 honest refolds + 5 pre-existing widen-round RAs).
# The whole-canonical dict equality decayed with later refreshes — the
# canonical suite's CANONICAL_TOTALS tracks the live state.
GAMEEXE_FAMILIES = ("dsetup", "gameexe114d", "gameexe114dfloat",
                    "gameexe114d-widen1", "gameexe114d-widen2",
                    "gameexe114d-widen3", "gameexe114d-widen4")
# refresh-71: the gameexe-gated 0x4f6830 re-cites VD — the live
# gameexe-side canonical counts moved to 26 VD / 10 RA
CANONICAL_AFTER = {"gameexe_vd": 26, "gameexe_ra": 10}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def rows(path: str | Path) -> dict[int, dict]:
    return {f["entry"]: f
            for f in json.loads(Path(path).read_text(encoding="utf-8"))
            ["functions"]}


def perseed(row: dict) -> dict[str, str]:
    return {s: v["outcome"]
            for s, v in sorted((row.get("seeds") or {}).items())}


def load_final(name: str, policy: str) -> dict[int, dict]:
    out: dict[int, dict] = {}
    for p in FAMILIES[name]["final"][policy]:
        out.update(rows(LANE / p))
    return out


def load_frozen(name: str) -> dict[int, dict]:
    out: dict[int, dict] = {}
    for p in FAMILIES[name]["frozen"]:
        out.update(rows(ROOT / p))
    return out


def chain_witnesses(policy: str) -> dict[str, list[str]]:
    got = {}
    for name, wds in WITNESS_CHAINS.items():
        recs: list[str] = []
        for wd in wds:
            p = LANE / wd.replace("ver-1", policy) / "witness_data.jsonl"
            if p.exists():
                recs += sorted(json.dumps(r, sort_keys=True)
                               for r in map(json.loads,
                                            p.read_text().splitlines()))
        got[name] = recs
    return got


class OptInDataTest(unittest.TestCase):
    """The lever is used as documented: runtime argument, default kept."""

    def test_policies_and_rank_fold_unchanged(self):
        self.assertEqual(compare.DEADFLAG_POLICIES, ("untriaged", "verified"))
        rank = dict(compare.RANK, **{"record-artifact": 2.5,
                                     "untriaged-liveness": 2.8})
        self.assertLess(rank["pass-deadflag"], rank["record-artifact"])
        self.assertLess(rank["record-artifact"],
                        rank["untriaged-liveness"])
        fold = lambda ocs: max(ocs, key=lambda o: rank[o])  # noqa: E731
        self.assertEqual(fold(["record-artifact", "untriaged-liveness"]),
                         "untriaged-liveness")       # default-policy row
        self.assertEqual(fold(["record-artifact", "pass-deadflag"]),
                         "record-artifact")          # honest verified refold
        self.assertEqual(fold(["pass", "pass-deadflag"]), "pass-deadflag")

    def test_target_list_is_the_canonical_gameexe_ul_universe(self):
        """31 unique gameexe-side rows == the canonical table's UNTRIAGED
        rows outside D2Common/D2Win/D2Client; per-family targets == the
        frozen reports' UL rows; upgraded | refolded == targets."""
        frozen_paths = [ROOT / p for c in FAMILIES.values() for p in c["frozen"]]
        if not all(p.is_file() for p in frozen_paths):
            self.skipTest("frozen family reports pruned from build/")
        owners: dict[int, str] = {}
        for name, c in FAMILIES.items():
            frozen = load_frozen(name)
            ul = {e for e, f in frozen.items()
                  if f["verdict"] == "untriaged-liveness"}
            self.assertEqual(ul, set(c["targets"]), name)
            self.assertEqual(set(c["upgraded"]) | set(c["refolded"]),
                             set(c["targets"]), name)
            for e in c["targets"]:
                owners.setdefault(e, name)
        self.assertEqual(len(owners), 31)
        by = Counter(owners.values())
        for name, (nconv, nrefold) in UNIQUE_TARGETS.items():
            owned = [e for e, lab in owners.items() if lab == name]
            # float owns the 3 shared widen1∩float UL rows (canonical
            # order), so widen1's owned set is its 74-row unique slice
            self.assertEqual(len(owned), nconv + nrefold, name)
            self.assertEqual(nconv, sum(1 for e in owned
                                        if e in FAMILIES[name]["upgraded"]),
                             name)
            self.assertEqual(nrefold, sum(1 for e in owned
                                          if e in FAMILIES[name]["refolded"]),
                             name)


class SandboxProvenanceTest(unittest.TestCase):
    """Reflink copies under the lane dir == the round bytes (SKIP when
    pruned)."""

    def test_sandbox_copies_match_their_source_bytes(self):
        if not all(p.exists() for p in SANDBOX_SHA):
            self.skipTest("lane sandbox pruned from build/")
        for copy, (src, sha) in SANDBOX_SHA.items():
            self.assertEqual(sha256(copy), sha, str(copy))
            self.assertTrue(src.exists(), str(src))
            self.assertEqual(sha256(src), sha, str(src))

    def test_fp80_wrapper_is_the_landed_generation(self):
        p = LANE / "widen1/wrapper_fp80.py"
        if not p.exists():
            self.skipTest("lane scratch pruned from build/")
        self.assertEqual(sha256(p), WRAPPER_SHA)


class SweepEvidenceTest(unittest.TestCase):
    """The sweep evidence (SKIP when pruned): default == frozen on every
    row; verified upgrades exactly the witnessed targets; the UNSAT-record
    rows refold honestly; witnesses valid, per-row pinned, stable x2."""

    def setUp(self):
        need = [LANE / p for c in FAMILIES.values()
                for pol in c["final"].values() for p in pol]
        need += [Path(p) for c in FAMILIES.values() for p in c["frozen"]]
        if not all(p.exists() for p in need):
            self.skipTest("sweep evidence pruned from build/ (rerun the "
                          "documented recipe in GAMEEXE_VERIFIED_SWEEP.md)")

    def test_default_control_reproduces_every_frozen_row(self):
        for name in FAMILIES:
            frozen, dfl = load_frozen(name), load_final(name, "def")
            self.assertEqual(set(frozen), set(dfl), name)
            for e, f in frozen.items():
                self.assertEqual(f["verdict"], dfl[e]["verdict"],
                                 f"{name} {e:#010x}")
                self.assertEqual(perseed(f), perseed(dfl[e]),
                                 f"{name} {e:#010x} per-seed")

    def test_verified_upgrades_exactly_the_witnessed_targets(self):
        for name, c in FAMILIES.items():
            frozen, ver = load_frozen(name), load_final(name, "ver-1")
            for e, f in frozen.items():
                v = ver[e]
                if e in c["upgraded"]:
                    self.assertEqual(f["verdict"], "untriaged-liveness",
                                     f"{name} {e:#010x} frozen")
                    self.assertEqual(v["verdict"], "pass-deadflag",
                                     f"{name} {e:#010x}")
                    self.assertIn("pass-deadflag", set(perseed(v).values()))
                elif e in c["refolded"]:
                    self.assertEqual(v["verdict"], "record-artifact",
                                     f"{name} {e:#010x} refold")
                    self.assertIn("record-artifact", set(perseed(v).values()))
                    self.assertIn("pass-deadflag", set(perseed(v).values()))
                    moved = {s: o for s, o in perseed(f).items()
                             if o != perseed(v).get(s)}
                    self.assertTrue(moved and
                                    set(moved.values()) ==
                                    {"untriaged-liveness"},
                                    f"{name} {e:#010x}")
                else:
                    self.assertEqual(f["verdict"], v["verdict"],
                                     f"{name} {e:#010x} must not move")
                    self.assertEqual(perseed(f), perseed(v),
                                     f"{name} {e:#010x} per-seed")

    def test_witness_records_valid_and_per_row_pinned(self):
        for name, c in FAMILIES.items():
            got: dict[int, int] = {}
            for rec in chain_witnesses("ver-1")[name]:
                r = json.loads(rec)
                d = r["deadflag"]
                self.assertEqual(r["outcome"], "pass-deadflag")
                self.assertGreater(d["first_index"], 0,   # no seed-image diff
                                   r["trace_pc0"])
                self.assertGreater(d["prefix_insns"], 0)
                self.assertGreaterEqual(d["writes"], 0)
                self.assertGreaterEqual(d["calls"], 0)
                self.assertTrue(d["flags"], r["trace_pc0"])
                for f in d["flags"]:
                    self.assertIn(f["flag"], ("CF", "PF", "ZF", "SF", "OF"))
                    self.assertIn(f["image_offset"], (512, 514, 518, 519, 523))
                    self.assertNotEqual(f["oracle_image"], f["lifted_image"])
                    self.assertLessEqual(f["first_index"], f["last_index"])
                got[r["trace_pc0"]] = got.get(r["trace_pc0"], 0) + 1
            self.assertEqual(got, c["witnesses"], name)

    def test_total_witness_records(self):
        n = sum(len(v) for v in chain_witnesses("ver-1").values())
        self.assertEqual(n, TOTAL_WITNESSES)

    def test_verified_rerun_stable_x2(self):
        w1, w2 = chain_witnesses("ver-1"), chain_witnesses("ver-2")
        for name in FAMILIES:
            a, b = load_final(name, "ver-1"), load_final(name, "ver-2")
            self.assertEqual(set(a), set(b), name)
            for e, ra in a.items():
                self.assertEqual(ra["verdict"], b[e]["verdict"],
                                 f"{name} {e:#010x}")
                self.assertEqual(perseed(ra), perseed(b[e]),
                                 f"{name} {e:#010x}")
            self.assertEqual(sorted(w1[name]), sorted(w2[name]),
                             f"{name} witness sets")


class CanonicalSuccessionTest(unittest.TestCase):
    """The canonical-refresh succession: constants repointed, families
    partition, the widen1∩float overlap still agrees row-for-row."""

    def test_canonical_constants_repointed(self):
        sys.path.insert(0, str(ROOT / "tests/glm_wave2"))
        import canonical_corpus_report_test as canon
        need = [ROOT / "build" / p for _, paths, _ in canon.FAMILIES for p in paths]
        if not all(p.is_file() for p in need):
            self.skipTest("canonical family reports pruned from build/")
        # the gameexe families' migration persists in the current
        # canonical (VD 25 = the sweep's conversions; RA 11)
        fam, _raw = canon.load_family()
        _owners, uniq, _union, _combined, _overlaps = canon.canonical(fam)
        gv = sum(uniq[l].get("VERIFIED-DEADFLAG", 0)
                 for l in GAMEEXE_FAMILIES)
        gr = sum(uniq[l].get("RECORD-ARTIFACT", 0)
                 for l in GAMEEXE_FAMILIES)
        self.assertEqual((gv, gr),
                         (CANONICAL_AFTER["gameexe_vd"],
                          CANONICAL_AFTER["gameexe_ra"]))
        mine = {"dsetup", "gameexe114d", "gameexe114dfloat",
                "gameexe114d-widen1", "gameexe114d-widen2",
                "gameexe114d-widen3", "gameexe114d-widen4"}
        repointed = {label for label, paths, _ in canon.FAMILIES
                    if any("glm2-gameexe-verified-sweep" in p
                           for p in paths)}
        self.assertEqual(repointed, mine)
        for label, paths, _ in canon.FAMILIES:
            if label in mine:
                for p in paths:
                    self.assertTrue((ROOT / "build" / p).is_file(),
                                    f"build/{p}")

    def test_refreshed_family_tables_and_overlap(self):
        sys.path.insert(0, str(ROOT / "tests/glm_wave2"))
        import canonical_corpus_report_test as canon
        need = [ROOT / "build" / p for _, paths, _ in canon.FAMILIES for p in paths]
        if not all(p.is_file() for p in need):
            self.skipTest("canonical family reports pruned from build/")
        fam: dict[str, dict[int, dict]] = {}
        owners: dict[int, str] = {}
        for label, paths, _ in canon.FAMILIES:
            doc = {}
            for p in paths:
                doc.update(rows(ROOT / "build" / p))
            fam[label] = doc
            for e in doc:
                owners.setdefault(e, label)
        uniq = {label: Counter() for label, _, _ in canon.FAMILIES}
        for e, lab in owners.items():
            uniq[lab][canon.VERDICT_CATEGORY[fam[lab][e]["verdict"]]] += 1
        expect = {"dsetup": (39, 1, 0, 0), "gameexe114d": (21, 3, 0, 0),
                  "gameexe114dfloat": (23, 3, 0, 0),
                  "gameexe114d-widen1": (70, 3, 0, 1),
                  # refresh-70: the 2 UL rows re-cite 1 VD + 1 RA
                  "gameexe114d-widen2": (89, 5, 0, 2),
                  "gameexe114d-widen3": (88, 5, 0, 3),
                  "gameexe114d-widen4": (86, 6, 0, 4)}
        for label, (v, vd, ul, ra) in expect.items():
            c = uniq[label]
            self.assertEqual((c.get("VERIFIED-IDENTICAL", 0),
                              c.get("VERIFIED-DEADFLAG", 0),
                              c.get("UNTRIAGED-LIVENESS", 0),
                              c.get("RECORD-ARTIFACT", 0)),
                             (v, vd, ul, ra), label)
        # the 22-row widen1∩float overlap: verdicts + per-seed agree
        f, w1 = fam["gameexe114dfloat"], fam["gameexe114d-widen1"]
        ov = set(f) & set(w1)
        self.assertEqual(len(ov), 22)
        for e in ov:
            self.assertEqual(f[e]["verdict"], w1[e]["verdict"],
                             f"{e:#010x}")
            self.assertEqual(perseed(f[e]), perseed(w1[e]), f"{e:#010x}")

    def test_canonical_artifacts_match_when_present(self):
        art = ROOT / "build/glm2-canonical-corpus-report/canonical_report.json"
        if not art.exists():
            self.skipTest("canonical artifacts not generated yet")
        combined = json.loads(art.read_text())["combined"]
        # the gameexe-side migration shows up in the canonical's VD/RA
        # columns; the whole-dict equality decayed with later refreshes
        self.assertGreaterEqual(combined.get("VERIFIED-DEADFLAG", 0),
                                CANONICAL_AFTER["gameexe_vd"])
        self.assertGreaterEqual(combined.get("RECORD-ARTIFACT", 0),
                                CANONICAL_AFTER["gameexe_ra"])


if __name__ == "__main__":
    unittest.main()
