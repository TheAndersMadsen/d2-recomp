#!/usr/bin/env python3
"""excel_production_closure_test.py — production-closure gate for the
excel→bin vertical (wave 44 bench #40, glm2-excel-production-closure).

The microdigs lane proved the compile path 36/36 bit-exact with the fold
parse modeled harness-side (md_patch rebind + XVA_FOLD_* callbacks).
This lane adopted the fold parse in the PRODUCTION writer
(excel_compile.c xc_fold, replacing xc_parse_ll for descriptor types
2/3/4/6/8/26 — Game.exe FUN_006bd780 0x006bde15..0x006bde31) and
repointed the Makefile's EXCEL_COMPILE_TEST_SRC to the canonical harness,
retiring the stale w45 test-excel-compile shadow (txtbin outbox PROPOSAL
4 / microdigs outbox PROPOSAL 2). Layers:

  1. Adoption: excel_compile.c carries xc_fold with the recovered
     semantics and no atol-style numeric parse; the census constants
     (7 residual cells, 279,724 numeric-bound cells) still hold against
     the registry as transcribed.
  2. Retirement: the harness carries no md_patch/md_rebind/md_schema/
     XVA_FOLD_* rebind surface; the acceptance compiles the REGISTRY
     schemas via d2r_xc_schema_by_name.
  3. Makefile repoint: EXCEL_COMPILE_TEST_SRC names
     runtime/src/excel_compile_test.c; no reference to the stale w45
     draft remains; the no-argument recipe bytes and the W46 block
     marker survive (the surviving invariants of the w46/w51
     registration gate, tests/glm_wave46/excel_registration_test.py).
  4. Census oracle: the microdigs suite (independent python census,
     8 tests) still passes against the adopted tree.
  5. Make-invoked acceptance (real tier, SKIPPED not failed when the
     gitignored reference data is absent): `make
     runtime-module-excel_compile` runs THE acceptance harness —
     "0 failures" + "ACCEPTANCE 36/36 bit-exact" — and every emitted
     payload is sha256-identical to its 1.14b reference.

Run:  python3 tests/glm_wave2/excel_production_closure_test.py
"""
from __future__ import annotations

import hashlib
import re
import struct
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROD = ROOT / "runtime" / "src" / "excel_compile.c"
HARNESS = ROOT / "runtime" / "src" / "excel_compile_test.c"
MAKEFILE = ROOT / "Makefile"
EXTRACT = ROOT / "build" / "glm2-txt-census" / "run-001" / "extract"
BINS = ROOT / "build" / "glm2-txt-bin" / "run-001" / "bins"
EMIT = ROOT / "build" / "glm2-txtbin" / "acceptance-run"
CENSUS = ROOT / "tests" / "glm_wave2" / "excel_microdigs_test.py"

U32 = 1 << 32


def fold(s: str | None) -> int:
    """The recovered fold parse — structurally independent of the C
    (signed-char fold over EVERY byte, single leading '-', u32 wrap)."""
    if s is None:
        return 0
    acc = 0
    body = s[1:] if s.startswith("-") else s
    for ch in body:
        code = ord(ch) - 128 if ord(ch) >= 128 else ord(ch)  # MOVSX
        acc = (acc * 10 + code - 48) % U32
    if s.startswith("-"):
        acc = (-acc) % U32
    return acc - U32 if acc >= (1 << 31) else acc


def registry_schemas() -> dict[str, list[dict]]:
    """Parse the 36-table schema registry out of excel_compile.c."""
    src = PROD.read_text()
    blocks = dict(re.findall(
        r"static const d2r_xc_col (k_cols_\w+)\[\] = \{(.*?)\n\};",
        src, re.S))
    schemas: dict[str, list[dict]] = {}
    for cols_name, block in blocks.items():
        cols = []
        for m in re.finditer(
                r'XC_C\("([^"]*)",\s*(\d+),\s*(\d+),\s*(0x[0-9a-fA-F]+|\d+)'
                r",\s*(\d+),\s*(0x[0-9a-fA-F]+|\d+),\s*(\d+)\)", block):
            cols.append({"name": m.group(1), "type": int(m.group(2)),
                         "aux": int(m.group(3)), "off": int(m.group(4), 0),
                         "width": int(m.group(5))})
        schemas[cols_name] = cols
    tab2cols = re.findall(
        r'\{\s*"(\w+)",\s*\d+,\s*(k_cols_\w+)\s*\}',
        re.search(r"static const d2r_xc_schema k_schemas\[\] = \{(.*?)\n\};",
                  src, re.S).group(1))
    assert len(tab2cols) == 36, len(tab2cols)
    return {t: schemas[c] for t, c in tab2cols}


class ProductionAdoption(unittest.TestCase):
    """Layer 1 — the production writer carries the fold parse."""

    def test_xc_fold_present_atol_gone(self):
        src = PROD.read_text()
        self.assertIn("static int32_t xc_fold(const char *s) {", src)
        self.assertNotIn("xc_parse_ll", src,
                         "the atol-style numeric parse must be retired")
        # write dispatch coverage: cases 2/8, 3, 4/6, 26 -> 4 call sites
        calls = len(re.findall(r"xc_fold\(", src)) - 1  # minus the def
        self.assertEqual(calls, 4, "cases 2/8, 3, 4/6, 26 call xc_fold")

    def test_fold_semantics_in_production_source(self):
        src = PROD.read_text()
        m = re.search(r"static int32_t xc_fold\(const char \*s\) \{(.*?)\n\}",
                      src, re.S)
        self.assertTrue(m, "xc_fold body")
        body = m.group(1)
        self.assertIn("uint32_t acc = 0;", body)
        self.assertIn("(int8_t)", body, "MOVSX sign-extended fold byte")
        self.assertIn("acc = acc * 10u", body)
        self.assertIn("if (*s == '-')", body, "single leading '-' negates")
        self.assertIn("0u - acc", body)

    def test_type26_set_and_clear(self):
        src = PROD.read_text()
        i = src.index("case 26:")
        seg = src[i:i + 900]
        self.assertIn("if (v != 0) rec[byte] |= (uint8_t)(1u << bit);", seg)
        self.assertIn("else rec[byte] &= (uint8_t)~(1u << bit);", seg,
                      "the CLEAR helper (0x00410b50) is mirrored too")

    def test_census_still_seven_cells(self):
        """Independent re-derivation: the registry + census extract still
        give exactly the seven residual fold-vs-atol cells."""
        schemas = registry_schemas()

        def atol(s: str | None) -> int:
            if s is None:
                return 0
            i = 0
            while i < len(s) and s[i] in " \t":
                i += 1
            neg = False
            if i < len(s) and s[i] in "+-":
                neg = s[i] == "-"
                i += 1
            v = 0
            while i < len(s) and "0" <= s[i] <= "9":
                v = v * 10 + (ord(s[i]) - 48)
                i += 1
            return -v if neg else v

        def load(table):
            rows = [ln.rstrip("\n").split("\t") for ln in
                    (EXTRACT / ("data__global__excel__%s.txt" % table))
                    .read_text(errors="replace").splitlines()]
            return rows[0], [r for r in rows[1:]
                             if not (r and r[0] == "Expansion")]

        diffs, scanned = [], 0
        for table, cols in schemas.items():
            headers, rows = load(table)
            for col in cols:
                if col["type"] not in {2, 3, 4, 6, 8, 26}:
                    continue
                idx = next((i for i, h in enumerate(headers)
                            if h is not None and h.lower()
                            == col["name"].lower()), -1)
                if idx < 0:
                    continue
                for ri, row in enumerate(rows):
                    scanned += 1
                    c = row[idx] if idx < len(row) else None
                    a, f = atol(c), fold(c)
                    if col["type"] == 26:
                        if (a != 0) != (f != 0):
                            diffs.append((table, ri, col["name"], c))
                    else:
                        mask = (1 << (8 * col["width"])) - 1
                        if (a & mask) != (f & mask):
                            diffs.append((table, ri, col["name"], c))
        self.assertEqual(scanned, 279724, "numeric-bound cell count")
        self.assertEqual(len(diffs), 7, "exactly the seven residual cells")
        self.assertTrue(all(c == " " for _, _, _, c in diffs))


class RebindRetirement(unittest.TestCase):
    """Layer 2 — the md_patch rebind + model callbacks are gone."""

    def test_no_rebind_surface(self):
        src = HARNESS.read_text()
        for gone in ("md_patch", "md_rebind", "md_schema", "g_md_cols_",
                     "g_md_sch_", "XVA_FOLD_BYTE", "XVA_FOLD_BIT",
                     "F0DE00", "F0DE01"):
            self.assertNotIn(gone, src, "rebind surface retired: " + gone)

    def test_acceptance_uses_registry_schemas(self):
        src = HARNESS.read_text()
        self.assertIn(
            "const d2r_xc_schema *sch = d2r_xc_schema_by_name(name);", src)
        self.assertIn('t.schema = d2r_xc_schema_by_name("skills");', src)
        self.assertIn('t.schema = d2r_xc_schema_by_name("misc");', src)

    def test_fold_units_pinned(self):
        src = HARNESS.read_text()
        self.assertIn("static int32_t x_fold(const char *s) {", src,
                      "x_fold stays as the unit-level pin")
        self.assertIn('"fold \' \' stores 0xF0 = 240', src)


class MakefileRepoint(unittest.TestCase):
    """Layer 3 — the stale w45 shadow is retired, targets kept intact."""

    def test_excel_compile_test_src_repointed(self):
        make = MAKEFILE.read_text()
        m = re.search(r"^EXCEL_COMPILE_TEST_SRC := (.*?)(?=^[^ \t#\\])",
                      make, re.M | re.S)
        self.assertTrue(m, "EXCEL_COMPILE_TEST_SRC defined")
        listed = " ".join(
            m.group(1).replace("\\\n", " ").split()).split()
        self.assertEqual(
            listed,
            ["runtime/src/excel_compile_test.c", "runtime/src/excel_compile.c"])

    def test_stale_w45_draft_unreferenced(self):
        make = MAKEFILE.read_text()
        # live references (variable assignments, prerequisites, recipes)
        # must be gone; the retirement note in the block comment may
        # name the superseded path historically.
        live = [ln for ln in make.splitlines()
                if not ln.lstrip().startswith("##")
                and "tests/astra_wave45/excel_compile_test.c" in ln]
        self.assertEqual(live, [],
                         "the stale w45 shadow must have no live Makefile "
                         "reference: %r" % live)
        self.assertTrue(
            (ROOT / "runtime/src/excel_compile_test.c").is_file())

    def test_targets_and_recipes_intact(self):
        make = MAKEFILE.read_text()
        self.assertIn(".PHONY: test-excel-compile test-excel-compile-sanitize",
                      make)
        self.assertIn("$(BUILD_DIR)/excel_compile_test: "
                      "$(EXCEL_COMPILE_TEST_SRC) \\\n"
                      "                runtime/include/d2r/excel_compile.h"
                      " | $(BUILD_DIR)", make)
        self.assertIn("\t$(BUILD_DIR)/excel_compile_test\n", make,
                      "no-argument default recipe byte-exact")
        self.assertIn("\t\t$(BUILD_DIR)/excel_compile_test_san\n", make)


class CensusOracle(unittest.TestCase):
    """Layer 4 — the independent microdigs census against this tree."""

    def test_microdigs_suite_passes(self):
        p = subprocess.run([sys.executable, "-B", str(CENSUS)],
                           cwd=ROOT, capture_output=True, text=True,
                           timeout=600)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        # unittest reports to stderr
        self.assertIn("OK", p.stderr, p.stdout + p.stderr)
        self.assertIn("Ran 8 tests", p.stderr, p.stdout + p.stderr)


@unittest.skipUnless(BINS.is_dir(), "reference bins not staged")
class MakeInvokedAcceptance(unittest.TestCase):
    """Layer 5 — `make runtime` runs THE acceptance, bytes identical."""

    def test_make_runtime_module_runs_acceptance(self):
        p = subprocess.run(
            ["make", "--no-print-directory", "runtime-module-excel_compile"],
            cwd=ROOT, capture_output=True, text=True, timeout=600)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("PASS runtime/excel_compile", p.stdout)
        self.assertIn("0 failures", p.stdout)
        self.assertNotIn("synthetic+registry", p.stdout,
                         "the stale w45 draft must not run")
        if (BINS / "books.bin").exists():
            self.assertIn("ACCEPTANCE 36/36 bit-exact", p.stdout)

    def test_all_36_emitted_sha256_equal_reference(self):
        p = subprocess.run(
            ["make", "--no-print-directory", "runtime-module-excel_compile"],
            cwd=ROOT, capture_output=True, text=True, timeout=600)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        refs = sorted(BINS.glob("*.bin"))
        self.assertEqual(len(refs), 36, "reference corpus size")
        for rp in refs:
            ep = EMIT / rp.name
            self.assertTrue(ep.exists(), "emitted payload missing: %s" % ep)
            h_r = hashlib.sha256(rp.read_bytes()).hexdigest()
            h_e = hashlib.sha256(ep.read_bytes()).hexdigest()
            self.assertEqual(h_e, h_r, "byte-identical: %s" % rp.name)
        # the two former residual tables carry the recorded reference
        # hashes (EXCEL_MICRODIGS.md byte-parity record)
        self.assertEqual(
            hashlib.sha256((EMIT / "misc.bin").read_bytes()).hexdigest(),
            "4c0b0e6c2f888847b7a71225d15caf8708c1dd33a9cc8420b6cbbf594963bc1b")
        self.assertEqual(
            hashlib.sha256((EMIT / "skills.bin").read_bytes()).hexdigest(),
            "0b57ba62b6b5c74be6a579adb9327641ecfe880ebc0c217d341c9d5bba89043b")

    def test_residual_bytes_present_in_emission(self):
        # misc rec45-47 TMogMin/TMogMax == 0xF0; skills rec159 byte 0x8
        # == 0x10 — the seven adopted bytes, now produced by the
        # production writer itself.
        misc = (EMIT / "misc.bin").read_bytes()
        n = struct.unpack("<I", misc[:4])[0]
        stride = (len(misc) - 4) // n
        for ri in (45, 46, 47):
            self.assertEqual(misc[4 + ri * stride + 0x13A], 240)
            self.assertEqual(misc[4 + ri * stride + 0x13B], 240)
        sk = (EMIT / "skills.bin").read_bytes()
        n = struct.unpack("<I", sk[:4])[0]
        stride = (len(sk) - 4) // n
        self.assertEqual(sk[4 + 159 * stride + 0x8], 0x10)


if __name__ == "__main__":
    unittest.main(verbosity=2)
