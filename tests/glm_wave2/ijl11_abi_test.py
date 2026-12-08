#!/usr/bin/env python3
"""ijl11_abi_test.py — binary re-derivation of docs/fleet/IJL11_ABI.md.

The doc is the claim; the read-only binaries are the truth. Everything
below is re-derived with tools/recomp/pe.py (imported as a library) —
no Ghidra needed at test time:

  1. Identity (FACT): ijl11.dll 1.14d exports exactly six named ordinals
     with the doc's RVAs and no forwarders.
  2. IAT (FACT): Game.exe 1.14d imports ijl11.dll exactly by ordinals
     #2/#3/#5 (never by name) — the registration surface.
  3. ABI epilogues (GHIDRA-BINARY): every epilogue site the doc cites
     decodes from raw bytes as C2 imm16 00 with imm == the row's
     callee-pop bytes == args * 4, and sits inside the function's
     export-to-next-export window. (That every RET in the body carries
     the same imm is the headless listing's finding, recorded in the doc;
     the suite re-proves the cited sites byte-exactly.)
  4. Doc consistency: convention column __stdcall on all rows, return
     int32 (IJLERR), and the registrar sketch binds via
     d2r_register_shim_ordinal(..., D2R_CONV_STDCALL) with nargs 1/1/2.
  5. Runtime parity: audio_stub_adapters.c defers exactly ijl11 #2/#3/#5
     as JPEG-scope — the gap this ABI verification closes.
  6. Portability: the 1.14b twin's ordinal->name map is identical (its
     RVAs differ; pop-byte claims are 1.14d-only, as the doc states).

Skipped (not failed) when priv/ or the doc is absent. Binaries are opened
read-only; no Blizzard/vendor bytes enter tracked files. Report JSON lands
in a unique per-run dir under build/glm2-ijl11-abi/.

Run:  python3 tests/glm_wave2/ijl11_abi_test.py
"""
from __future__ import annotations

import hashlib
import json
import re
import sys
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "recomp"))

from pe import PEImage  # noqa: E402

DOC = ROOT / "docs" / "fleet" / "IJL11_ABI.md"
IJL14D = ROOT / "priv" / "game" / "1.14d" / "ijl11.dll"
IJL14B = ROOT / "priv" / "game" / "1.14b" / "PC" / "ijl11.dll"
GAME = ROOT / "priv" / "game" / "1.14d" / "Game.exe"
STUBS_C = ROOT / "runtime" / "src" / "audio_stub_adapters.c"

# | 2* | ijlInit | 0x187d0 | __stdcall | 1 (guest struct ptr) | 4 | int32 (IJLERR) |
ROW_RE = re.compile(
    r"^\|\s*(\d+)(\*)?\s*\|\s*(\w+)\s*\|\s*0x([0-9a-f]+)\s*\|\s*(\S+)\s*\|"
    r"\s*(\d+)\s*\([^)]*\)\s*\|\s*(\d+)\s*\|\s*([^|]+?)\s*\|", re.M)
# #2 `ret 4` @ 0x1896e, 0x18ab9   (segments separated by '·')
SITE_RE = re.compile(r"#(\d+)\s+`ret\s+(\d+)`\s+@\s+([^·\n]+)")
# registrar sketch in the doc's C block
REGISTRAR_RE = re.compile(
    r'int d2r_register_audio_stub_ijl11_ordinals\(uint32_t init_ord,\s*'
    r'uint32_t free_ord,\s*uint32_t write_ord\);')
# deferred rows in audio_stub_adapters.c
DEFERRED_RE = re.compile(
    r'\{"ijl11\.dll",\s*(\d+),\s*D2R_AUDIO_SCOPE_JPEG')

NAMES_BY_ORDINAL = {1: "ijlGetLibVersion", 2: "ijlInit", 3: "ijlFree",
                    4: "ijlRead", 5: "ijlWrite", 6: "ijlErrorStr"}


def parse_doc(text: str) -> tuple[dict[int, dict], dict[int, list[int]]]:
    """(rows by ordinal, epilogue sites by ordinal) from IJL11_ABI.md."""
    rows: dict[int, dict] = {}
    for m in ROW_RE.finditer(text):
        ordinal = int(m.group(1))
        rows[ordinal] = {
            "starred": m.group(2) == "*",
            "name": m.group(3),
            "rva": int(m.group(4), 16),
            "conv": m.group(5),
            "args": int(m.group(6)),
            "pop": int(m.group(7)),
            "ret": m.group(8),
        }
    sites: dict[int, list[int]] = {o: [] for o in rows}
    for m in SITE_RE.finditer(text):
        ordinal, imm, rvas = int(m.group(1)), int(m.group(2)), m.group(3)
        if ordinal in sites:
            assert imm == rows[ordinal]["pop"], "doc site imm != row pop"
            sites[ordinal] = [int(t, 16) for t in re.findall(r"0x[0-9a-f]+", rvas)]
    return rows, sites


def exports_of(path: Path) -> dict[int, tuple[str | None, int, str | None]]:
    """ordinal -> (name, rva, forwarder) via pe.py."""
    return {e.ordinal: (e.name, e.rva, e.forwarder)
            for e in PEImage.from_file(str(path)).exports()}


class Ijl11AbiTest(unittest.TestCase):
    rows: dict[int, dict]
    sites: dict[int, list[int]]
    reports: dict = {}

    @classmethod
    def setUpClass(cls) -> None:
        if not (IJL14D.exists() and GAME.exists() and DOC.exists()):
            raise unittest.SkipTest("priv/game/1.14d ijl11+Game.exe or "
                                    "docs/fleet/IJL11_ABI.md absent")
        text = DOC.read_text(encoding="utf-8")
        cls.rows, cls.sites = parse_doc(text)
        cls.exp = exports_of(IJL14D)
        cls.exp_b = exports_of(IJL14B) if IJL14B.exists() else None
        cls.fingerprint = hashlib.sha256(IJL14D.read_bytes()).hexdigest()[:16]

    # -- 1. identity -------------------------------------------------------
    def test_export_table_is_exactly_six_named(self) -> None:
        truth = {o: (n, r, f) for o, (n, r, f) in self.exp.items()}
        self.assertEqual(sorted(truth), list(range(1, 7)),
                         "ijl11.dll export ordinals changed")
        for o, (name, rva, fwd) in truth.items():
            with self.subTest(ordinal=o):
                self.assertIsNone(fwd, f"#{o}: unexpected forwarder")
                self.assertEqual(name, NAMES_BY_ORDINAL[o],
                                 f"#{o}: export name drifted")
        self.reports["exports"] = {o: hex(r) for o, (_n, r, _f) in
                                   sorted(truth.items())}

    def test_doc_rows_match_export_table(self) -> None:
        self.assertEqual(sorted(self.rows), [2, 3, 5],
                         "doc must cover exactly the imported ordinals")
        for o, row in self.rows.items():
            with self.subTest(ordinal=o):
                name, rva, fwd = self.exp[o]
                self.assertTrue(row["starred"], f"#{o} must be starred")
                self.assertEqual(row["name"], name)
                self.assertEqual(row["rva"], rva)
                self.assertIsNone(fwd)

    # -- 2. Game.exe IAT ----------------------------------------------------
    def test_game_imports_exactly_235_by_ordinal(self) -> None:
        thunks: list[int | str] | None = None
        for imp in PEImage.from_file(str(GAME)).imports():
            if imp.dll.lower() == "ijl11.dll":
                self.assertIsNone(thunks, "duplicate ijl11 import descriptor")
                thunks = list(imp.thunks)
        self.assertIsNotNone(thunks, "no ijl11.dll import descriptor")
        self.assertEqual(
            [t for t in thunks if not isinstance(t, int)], [],
            "Game.exe must import ijl11 by ordinal only (no names)")
        self.assertEqual(sorted(thunks), [2, 3, 5],
                         "Game.exe ijl11 IAT must be ordinals 2,3,5 only")
        self.reports["game_iat_ijl11"] = thunks

    # -- 3. epilogue bytes ---------------------------------------------------
    def test_epilogue_sites_decode_c2_imm(self) -> None:
        img = PEImage.from_file(IJL14D)
        # windows are [export rva, next export rva) ordered by address
        ordered = sorted(self.exp.values(), key=lambda e: e[1])
        starts = [rva for _n, rva, _f in ordered]
        for o, row in self.rows.items():
            window_end = min((s for s in starts if s > row["rva"]),
                             default=img.size_of_image)
            with self.subTest(ordinal=o):
                self.assertTrue(self.sites[o],
                                f"#{o}: doc cites no epilogue sites")
                for rva in self.sites[o]:
                    self.assertGreaterEqual(rva, row["rva"])
                    self.assertLess(rva + 3, window_end,
                                    f"#{o} site {rva:#x} outside function window")
                    b = img.read(rva, 3)
                    self.assertEqual(b[0], 0xC2,
                                     f"#{o} site {rva:#x}: not RET imm16")
                    imm = b[1] | (b[2] << 8)
                    self.assertEqual(b[2], 0, f"#{o} site {rva:#x}: imm > 255")
                    self.assertEqual(
                        imm, row["pop"],
                        f"#{o} site {rva:#x}: pop {imm} != doc {row['pop']}")
                self.reports[f"epilogues_{o}"] = {
                    "sites": [hex(r) for r in self.sites[o]],
                    "ret_imm": row["pop"]}

    def test_pop_equals_args_times_four(self) -> None:
        for o, row in self.rows.items():
            with self.subTest(ordinal=o):
                self.assertEqual(row["pop"], row["args"] * 4)
                self.assertIn(row["conv"], ("__stdcall", "stdcall"))
                self.assertIn("int32", row["ret"])

    # -- 4. doc/registrar consistency ----------------------------------------
    def test_registrar_sketch_binds_by_ordinal_stdcall(self) -> None:
        text = DOC.read_text(encoding="utf-8")
        self.assertRegex(text, REGISTRAR_RE)
        self.assertIn('d2r_register_shim_ordinal("ijl11.dll"', text)
        self.assertIn("D2R_CONV_STDCALL", text)
        # nargs / stack-bytes pairing spelled out in the doc
        self.assertIn("nargs 1 / 1 / 2 = stack_bytes 4 / 4 / 8", text)
        self.assertIn("stub_ijl_init", text)
        self.assertIn("stub_ijl_free", text)
        self.assertIn("stub_ijl_write", text)

    # -- 5. runtime parity ----------------------------------------------------
    def test_audio_stub_defers_exactly_235(self) -> None:
        if not STUBS_C.exists():
            self.skipTest("runtime/src/audio_stub_adapters.c absent")
        found = [int(m.group(1)) for m in
                 DEFERRED_RE.finditer(STUBS_C.read_text(encoding="utf-8"))]
        self.assertEqual(sorted(found), [2, 3, 5],
                         "deferred ijl11 rows != the verified set")
        self.reports["deferred"] = sorted(found)

    # -- 6. cross-version portability ------------------------------------------
    def test_14b_twin_has_identical_ordinal_name_map(self) -> None:
        if self.exp_b is None:
            self.skipTest("priv/game/1.14b/PC/ijl11.dll absent")
        a = {o: n for o, (n, _r, _f) in self.exp.items()}
        b = {o: n for o, (n, _r, _f) in self.exp_b.items()}
        self.assertEqual(a, b, "1.14b->1.14d ordinal->name map drifted")
        # The twin's bytes differ (different sha256) but its export RVAs
        # coincide here; report the fact, assert only the name map.
        rvas_a = {o: r for o, (_n, r, _f) in self.exp.items()}
        rvas_b = {o: r for o, (_n, r, _f) in self.exp_b.items()}
        self.reports["twin_rvas_equal"] = rvas_a == rvas_b


def main() -> int:
    run_dir = (ROOT / "build" / "glm2-ijl11-abi" /
               f"run-{time.strftime('%Y%m%d-%H%M%S')}-{id(object()):x}")
    run_dir.mkdir(parents=True, exist_ok=True)
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(Ijl11AbiTest)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    Ijl11AbiTest.reports["verdict"] = "PASS" if result.wasSuccessful() else "FAIL"
    if hasattr(Ijl11AbiTest, "fingerprint"):
        Ijl11AbiTest.reports["ijl11_sha256_16"] = Ijl11AbiTest.fingerprint
    (run_dir / "report.json").write_text(
        json.dumps(Ijl11AbiTest.reports, indent=1, sort_keys=True) + "\n",
        encoding="utf-8")
    print(f"report: {run_dir / 'report.json'}")
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
