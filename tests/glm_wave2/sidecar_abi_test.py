#!/usr/bin/env python3
"""sidecar_abi_test.py — ABI manifest verification for the codec sidecars.

Validates docs/fleet/SIDECAR_ABI.md (the manifest of record) against
ground truth re-derived with tools/recomp/pe.py (imported as a library;
the only parsing helper lives here — no new tools/ files):

  1. Manifest completeness — every export of every 1.14d sidecar
     (binkw32.dll, ijl11.dll, SmackW32.dll) appears in the doc with its
     exact ordinal, name and RVA, and nothing extra.
  2. Cross-version ordinal stability — 1.14b and 1.14d export tables
     carry an identical ordinal->name map for all three DLLs, and the
     doc claims exactly that.
  3. Must-implement subset — the exports the doc stars (`*`) are exactly
     the set Game.exe 1.14d statically imports from the sidecars
     (9 binkw32 + 6 smackw32 by name, 3 ijl11 by ordinal), and the doc's
     must-implement summary counts match.
  4. Corollaries the doc states as FACT: no forwarders in any of the six
     export tables; ijl11 ordinal identities; the runtime stub surface
     (audio_stub_adapters.c) equals the bink/smack must-implement set.

Skipped (not failed) when priv/ is absent. Sidecar DLLs are opened
read-only; no bytes are ever written back or embedded in outputs. Report
JSON lands in a unique per-run dir under build/glm2-sidecar-abi/.

Run:  python3 tests/glm_wave2/sidecar_abi_test.py
"""
from __future__ import annotations

import json
import re
import sys
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "recomp"))

from pe import PEImage  # noqa: E402

DOC = ROOT / "docs" / "fleet" / "SIDECAR_ABI.md"
D14D = ROOT / "priv" / "game" / "1.14d"
D14B = ROOT / "priv" / "game" / "1.14b" / "PC"
SIDECARS = ("binkw32.dll", "ijl11.dll", "SmackW32.dll")
# Disk name -> the lowercase DLL name Game.exe's import table uses.
IAT_NAME = {"binkw32.dll": "binkw32.dll", "ijl11.dll": "ijl11.dll",
            "SmackW32.dll": "smackw32.dll"}

CELL_RE = re.compile(r"(\d+)(\*)?\s+(\S+)\s+0x([0-9a-f]+)")
STUBS_C = ROOT / "runtime" / "src" / "audio_stub_adapters.c"
STUB_RE = re.compile(r'"(binkw32|smackw32)\.dll",\s*"([^"]+)"')


def exports_of(path: Path) -> dict[int, tuple[str | None, int, str | None]]:
    """(ordinal -> (name, rva, forwarder)) from a real PE, via pe.py."""
    return {e.ordinal: (e.name, e.rva, e.forwarder) for e in PEImage.from_file(str(path)).exports()}


def parse_manifest(doc_text: str) -> dict[str, dict[int, tuple[str, int, bool]]]:
    """Pull the per-DLL manifest tables out of SIDECAR_ABI.md.

    A section starts at `### <dllfile> —`; table rows following it are
    `| ordinal[*] name 0xrva | ordinal[*] name 0xrva |` cells (the second
    cell may be empty). Scanning stops at the next heading.
    """
    out: dict[str, dict[int, tuple[str, int, bool]]] = {}
    cur: str | None = None
    for line in doc_text.splitlines():
        if line.startswith("#"):
            cur = None
            for fn in SIDECARS:
                if line.startswith("###") and fn in line:
                    cur = fn
                    out.setdefault(cur, {})
                    break
            continue
        if cur is None or not line.startswith("|"):
            continue
        for m in CELL_RE.finditer(line):
            ordinal, star, name, rva = m.groups()
            out[cur][int(ordinal)] = (name, int(rva, 16), star == "*")
    return out


def game_imports(game: Path) -> dict[str, list[str | int]]:
    """Sidecar imports of a Game.exe: lowercase dll -> thunks (pe.py)."""
    want = {IAT_NAME[f] for f in SIDECARS}
    found: dict[str, list[str | int]] = {}
    for imp in PEImage.from_file(str(game)).imports():
        if imp.dll.lower() in want:
            found[imp.dll.lower()] = list(imp.thunks)
    return found


def star_marked(man: dict[int, tuple[str, int, bool]]) -> dict[str, set[int]]:
    """Doc's starred exports per DLL, keyed by the IAT dll name."""
    return {IAT_NAME[fn]: {o for o, (_n, _r, star) in tbl.items() if star}
            for fn, tbl in man.items()}


class SidecarAbiTest(unittest.TestCase):
    manifest: dict[str, dict[int, tuple[str, int, bool]]]
    doc_text: str
    reports: dict = {}

    @classmethod
    def setUpClass(cls) -> None:
        if not all((D14D / f).exists() for f in SIDECARS) or not DOC.exists():
            raise unittest.SkipTest("priv/game sidecars or SIDECAR_ABI.md absent")
        cls.doc_text = DOC.read_text(encoding="utf-8")
        cls.manifest = parse_manifest(cls.doc_text)
        cls.exp = {f: exports_of(D14D / f) for f in SIDECARS}
        cls.exp_b = {f: exports_of(D14B / f) for f in SIDECARS
                     if (D14B / f).exists()}
        cls.iat = game_imports(D14D / "Game.exe")

    # -- 1. manifest completeness ----------------------------------------
    def test_manifest_covers_every_export_exactly(self) -> None:
        for fn in SIDECARS:
            with self.subTest(dll=fn):
                tbl = self.manifest.get(fn)
                self.assertTrue(tbl, f"no manifest table for {fn} in doc")
                truth = self.exp[fn]
                self.assertEqual(sorted(tbl), sorted(truth),
                                 f"{fn}: doc ordinals != export table")
                for ordinal, (name, rva, _star) in tbl.items():
                    tname, trva, fwd = truth[ordinal]
                    self.assertEqual((name, rva), (tname, trva),
                                     f"{fn}#{ordinal}: doc row != binary")
                    self.assertIsNone(fwd, f"{fn}#{ordinal}: unexpected forwarder")
                self.reports.setdefault(fn, {})["manifest_rows"] = len(tbl)

    def test_manifest_header_counts_match_binary(self) -> None:
        for fn, n in (("binkw32.dll", 68), ("SmackW32.dll", 61), ("ijl11.dll", 6)):
            with self.subTest(dll=fn):
                header = next(l for l in self.doc_text.splitlines()
                              if l.startswith(f"### {fn}"))
                self.assertIn(f"{n} exports", header)
                self.assertEqual(len(self.exp[fn]), n)

    def test_no_forwarders_anywhere(self) -> None:
        for tag, table in [("1.14d", self.exp)] + [("1.14b", self.exp_b)]:
            for fn, tbl in table.items():
                fwd = {o: f for o, (_n, _r, f) in tbl.items() if f}
                self.assertEqual(fwd, {}, f"{tag} {fn}: forwarders found")

    # -- 2. cross-version ordinal stability -------------------------------
    def test_ordinal_name_map_identical_across_versions(self) -> None:
        for fn in self.exp_b:
            with self.subTest(dll=fn):
                a = {o: n for o, (n, _r, _f) in self.exp[fn].items()}
                b = {o: n for o, (n, _r, _f) in self.exp_b[fn].items()}
                self.assertEqual(a, b, f"{fn}: ordinal->name map drifted 1.14b->1.14d")
        self.assertIn("EXACT", self.doc_text,
                      "doc must state the cross-version map is exact")

    def test_doc_counts_table_covers_both_versions(self) -> None:
        for fn, n in (("binkw32.dll", 68), ("SmackW32.dll", 61), ("ijl11.dll", 6)):
            row = f"| {fn} | {n} | {n} | EXACT |"
            self.assertIn(row, self.doc_text, f"counts/stability row missing: {row}")

    # -- 3. must-implement subset == Game.exe IAT -------------------------
    def test_must_implement_exactly_the_iat_set(self) -> None:
        self.assertEqual(set(self.iat), {"binkw32.dll", "smackw32.dll", "ijl11.dll"},
                         "Game.exe sidecar import set changed?")
        stars = star_marked(self.manifest)
        for dll, thunks in self.iat.items():
            with self.subTest(dll=dll):
                truth: set[int] = set()
                for t in thunks:
                    if isinstance(t, int):
                        truth.add(t)  # imported by ordinal
                    else:
                        by_name = {o for o, (n, _r, _f) in self.exp_by_iat(dll).items()
                                   if n == t}
                        self.assertEqual(len(by_name), 1, f"{dll}: {t} not unique")
                        truth |= by_name
                self.assertEqual(stars[dll], truth,
                                 f"{dll}: starred set != IAT set {sorted(truth)}")
                self.reports[dll] = {"iat_thunks": len(thunks),
                                     "must_implement": sorted(truth)}

    def test_total_must_implement_is_18(self) -> None:
        stars = star_marked(self.manifest)
        self.assertEqual(sum(len(s) for s in stars.values()), 18)
        self.assertIn("(18 exports)", self.doc_text)

    def test_ijl11_imports_resolve_to_encode_lifecycle(self) -> None:
        thunks = self.iat.get("ijl11.dll", [])
        self.assertEqual(sorted(t for t in thunks if isinstance(t, int)),
                         [2, 3, 5], "ijl11 IAT ordinals changed")
        names = {o: n for o, (n, _r, _f) in self.exp["ijl11.dll"].items()}
        self.assertEqual([names[1], names[2], names[3], names[4], names[5], names[6]],
                         ["ijlGetLibVersion", "ijlInit", "ijlFree",
                          "ijlRead", "ijlWrite", "ijlErrorStr"])
        self.assertEqual({names[2], names[3], names[5]},
                         {"ijlInit", "ijlFree", "ijlWrite"})
        self.assertNotIn(4, thunks, "ijlRead (decode) must not be imported")

    # -- 4. runtime stub parity -------------------------------------------
    def test_audio_stub_registers_exactly_the_named_must_implement(self) -> None:
        if not STUBS_C.exists():
            self.skipTest("runtime/src/audio_stub_adapters.c absent")
        registered: dict[str, set[str]] = {}
        for m in STUB_RE.finditer(STUBS_C.read_text(encoding="utf-8")):
            registered.setdefault(m.group(1) + ".dll", set()).add(m.group(2))
        want = {"binkw32.dll": 9, "smackw32.dll": 6}
        for dll, n in want.items():
            with self.subTest(dll=dll):
                iat_names = {t for t in self.iat[dll] if isinstance(t, str)}
                self.assertEqual(registered.get(dll), iat_names,
                                 f"{dll}: stub surface != must-implement set")
                self.assertEqual(len(iat_names), n)

    # -- helpers -----------------------------------------------------------
    def exp_by_iat(self, dll: str):
        for fn in SIDECARS:
            if IAT_NAME[fn] == dll:
                return self.exp[fn]
        raise KeyError(dll)


def main() -> int:
    # Unique per-run dir: concurrent runs can't race on shared artifacts.
    run_dir = ROOT / "build" / "glm2-sidecar-abi" / f"run-{time.strftime('%Y%m%d-%H%M%S')}-{id(object()):x}"
    run_dir.mkdir(parents=True, exist_ok=True)
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(SidecarAbiTest)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    SidecarAbiTest.reports["verdict"] = "PASS" if result.wasSuccessful() else "FAIL"
    (run_dir / "report.json").write_text(
        json.dumps(SidecarAbiTest.reports, indent=1, sort_keys=True) + "\n",
        encoding="utf-8")
    print(f"report: {run_dir / 'report.json'}")
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
