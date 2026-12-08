#!/usr/bin/env python3
"""Synthetic-fixture tests for tools/check_third_party.py.

Every test builds its own throwaway tree in a unique per-run temporary
directory (tempfile.mkdtemp), so concurrent runs cannot race and no live
repository state is mutated. The final class cross-checks the checker's
pinned constants against the real docs/THIRD_PARTY.md when it is reachable,
purely read-only, to catch doc<->tool drift.
"""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import check_third_party as ctp  # noqa: E402

UPSTREAM_C_NAMES = [f"s_fake_{i:02d}.c" for i in range(ctp.EXPECTED_UPSTREAM_C_COUNT)]
UPSTREAM_C_BODY = (
    "/* Berkeley SoftFloat Release 3e — synthetic stand-in for one upstream file. */\n"
)
COPYING_BODY = (
    "License for Berkeley SoftFloat Release 3e\n"
    "\n"
    "John R. Hauser\n"
    "2018 January 20\n"
    "\n"
    "Copyright 2011, 2012, 2013, 2014, 2015, 2016, 2017, 2018 The Regents of the\n"
    "University of California.  All rights reserved.\n"
)
PLATFORM_H_BODY = (
    "/* platform.h — Not part of the SoftFloat distribution. */\n"
)
D2R_H_BODY = (
    "/* d2r_softfloat.h — Not part of the SoftFloat distribution. */\n"
)
LICENSE_BODY = "MIT License (synthetic stand-in)\n"
SDL3_CMAKE_BODY = "fetch_content: GIT_TAG release-3.4.20 GIT_SHALLOW TRUE)\n"


DOC_STUB = (
    "# Third-party code and build provenance (synthetic stub)\n"
    "\n"
    "Pinned commit: `885eea067f0d41a4fb75de2e88b3704215859a58`.\n"
    "\n"
    "`d2r_softfloat.c` cites README.d2r.md, which is not in the tree; the\n"
    "pointer is explained in this inventory and reported as known-dangling by\n"
    "tools/check_third_party.py (tests: tests/test_third_party.py).\n"
)


def build_tree(root: Path, *, include_all: bool = True, readme: bool = False) -> None:
    """Create a minimal tree that passes every check."""
    (root / "docs").mkdir(parents=True)
    (root / "docs" / "THIRD_PARTY.md").write_text(DOC_STUB, encoding="utf-8")
    sdir = root / "third_party" / "softfloat"
    sdir.mkdir(parents=True)
    for name in UPSTREAM_C_NAMES:
        (sdir / name).write_text(UPSTREAM_C_BODY, encoding="utf-8")
    for name in ctp.SOFTFLOAT_UPSTREAM_HEADERS:
        (sdir / name).write_text(UPSTREAM_C_BODY, encoding="utf-8")
    (sdir / "COPYING.txt").write_text(COPYING_BODY, encoding="utf-8")
    (sdir / "platform.h").write_text(PLATFORM_H_BODY, encoding="utf-8")
    (sdir / "d2r_softfloat.h").write_text(D2R_H_BODY, encoding="utf-8")
    includes = "".join(f'#include "{name}"\n' for name in UPSTREAM_C_NAMES) \
        if include_all else ""
    (sdir / "d2r_softfloat.c").write_text(
        "/* d2r_softfloat.c — Not part of the SoftFloat distribution "
        "(see README.d2r.md). */\n" + includes,
        encoding="utf-8",
    )
    if readme:
        (sdir / "README.d2r.md").write_text("wrapper notes\n", encoding="utf-8")
    lic = root / "platform" / "apple" / "licenses"
    lic.mkdir(parents=True)
    (lic / "AbyssEngine-MIT.txt").write_text(LICENSE_BODY, encoding="utf-8")
    ref = root / "reference" / "AbyssEngine"
    ref.mkdir(parents=True)
    (ref / "LICENSE").write_text(LICENSE_BODY, encoding="utf-8")
    cmake = root / "platform" / "apple"
    (cmake / "CMakeLists.txt").write_text(SDL3_CMAKE_BODY, encoding="utf-8")


class CheckerTestBase(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="w15-license-check-"))

    def tearDown(self):
        shutil.rmtree(self.root, ignore_errors=True)

    def check(self, root: Path | None = None):
        return ctp.run_checks(root if root is not None else self.root)


class PassingTreeTests(CheckerTestBase):
    def test_good_tree_has_zero_violations(self):
        build_tree(self.root)
        rep = self.check()
        self.assertEqual(rep.violations, 0)
        self.assertIn("census", "\n".join(rep.lines))

    def test_output_is_deterministic(self):
        build_tree(self.root)
        first = self.check()
        second = self.check()
        self.assertEqual(first.lines, second.lines)
        self.assertEqual(first.violations, second.violations)

    def test_known_dangling_reference_reported_but_not_fatal(self):
        build_tree(self.root)
        rep = self.check()
        self.assertEqual(rep.violations, 0)
        self.assertEqual(rep.known, 1)
        self.assertTrue(any("[known]" in ln and "README.d2r.md" in ln
                            for ln in rep.lines))

    def test_resolved_registered_reference_becomes_inert(self):
        build_tree(self.root, readme=True)
        rep = self.check()
        self.assertEqual(rep.violations, 0)
        self.assertTrue(any("registry entry resolved" in ln for ln in rep.lines))

    def test_reference_checkout_absent_is_skipped_not_failed(self):
        build_tree(self.root)
        shutil.rmtree(self.root / "reference")
        rep = self.check()
        self.assertEqual(rep.violations, 0)
        self.assertGreaterEqual(rep.skipped, 2)  # LICENSE compare + HEAD pin


class CensusAndNoticeTests(CheckerTestBase):
    def test_missing_copying_txt_fails(self):
        build_tree(self.root)
        (self.root / "third_party" / "softfloat" / "COPYING.txt").unlink()
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)

    def test_upstream_file_without_release_marker_fails(self):
        build_tree(self.root)
        target = self.root / "third_party" / "softfloat" / UPSTREAM_C_NAMES[0]
        target.write_text("/* no marker here */\n", encoding="utf-8")
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)
        self.assertTrue(any(UPSTREAM_C_NAMES[0] in ln for ln in rep.lines))

    def test_wrapper_without_local_marker_fails(self):
        build_tree(self.root)
        target = self.root / "third_party" / "softfloat" / "platform.h"
        target.write_text("/* plain header */\n", encoding="utf-8")
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)

    def test_upstream_c_count_drift_fails(self):
        build_tree(self.root)
        (self.root / "third_party" / "softfloat" / UPSTREAM_C_NAMES[0]).unlink()
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)
        self.assertTrue(any("census drift" in ln for ln in rep.lines))

    def test_unexpected_file_fails_census(self):
        build_tree(self.root)
        (self.root / "third_party" / "softfloat" / "stray.txt").write_text(
            "x", encoding="utf-8")
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)

    def test_wrapped_regents_notice_matches(self):
        # The real COPYING.txt wraps the notice across lines; the checker
        # must normalise whitespace before matching.
        build_tree(self.root)
        rep = self.check()
        self.assertTrue(any("Regents notice" in ln and ln.startswith("[ok]")
                            for ln in rep.lines))


class IncludeListTests(CheckerTestBase):
    def test_missing_include_fails(self):
        build_tree(self.root, include_all=False)
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)
        self.assertTrue(any("include list missing" in ln for ln in rep.lines))

    def test_stale_include_fails(self):
        build_tree(self.root)
        wrapper = self.root / "third_party" / "softfloat" / "d2r_softfloat.c"
        wrapper.write_text(
            wrapper.read_text(encoding="utf-8")
            + '#include "s_gone_away.c"\n',
            encoding="utf-8")
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)
        self.assertTrue(any("not in the directory" in ln for ln in rep.lines))


class ReferenceAndPinTests(CheckerTestBase):
    def test_undocumented_dangling_reference_fails(self):
        build_tree(self.root)
        wrapper = self.root / "third_party" / "softfloat" / "d2r_softfloat.c"
        wrapper.write_text(
            wrapper.read_text(encoding="utf-8") + "/* see NOTICE-extra.md */\n",
            encoding="utf-8")
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)
        self.assertTrue(any("NOTICE-extra.md" in ln for ln in rep.lines))

    def test_license_copy_drift_fails(self):
        build_tree(self.root)
        lic = self.root / "platform" / "apple" / "licenses" / "AbyssEngine-MIT.txt"
        lic.write_text(LICENSE_BODY + "tampered\n", encoding="utf-8")
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)
        self.assertTrue(any("drift" in ln for ln in rep.lines))

    def test_missing_documented_license_file_fails(self):
        build_tree(self.root)
        (self.root / "platform" / "apple" / "licenses" / "AbyssEngine-MIT.txt").unlink()
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)

    def test_sdl3_pin_drift_fails(self):
        build_tree(self.root)
        cmake = self.root / "platform" / "apple" / "CMakeLists.txt"
        cmake.write_text("GIT_TAG release-9.9.9\n", encoding="utf-8")
        rep = self.check()
        self.assertGreaterEqual(rep.violations, 1)
        self.assertTrue(any("release-3.4.20" in ln for ln in rep.lines))


class CliTests(CheckerTestBase):
    def test_cli_exit_zero_on_good_tree(self):
        build_tree(self.root)
        proc = subprocess.run(
            [sys.executable, str(TOOLS / "check_third_party.py"),
             "--root", str(self.root)],
            capture_output=True, text=True)
        self.assertEqual(proc.returncode, ctp.EXIT_OK, proc.stdout + proc.stderr)

    def test_cli_exit_two_on_violations(self):
        build_tree(self.root)
        (self.root / "third_party" / "softfloat" / "COPYING.txt").unlink()
        proc = subprocess.run(
            [sys.executable, str(TOOLS / "check_third_party.py"),
             "--root", str(self.root)],
            capture_output=True, text=True)
        self.assertEqual(proc.returncode, ctp.EXIT_VIOLATIONS)
        self.assertIn("[FAIL]", proc.stdout)


class LiveDocConsistencyTests(unittest.TestCase):
    """Read-only cross-checks against the real checkout when present."""

    REPO = TOOLS.parent

    def setUp(self):
        self.doc = self.REPO / "docs" / "THIRD_PARTY.md"

    @unittest.skipUnless(
        (TOOLS.parent / "docs" / "THIRD_PARTY.md").is_file(),
        "docs/THIRD_PARTY.md not present",
    )
    def test_checker_pin_matches_doc(self):
        self.assertIn(ctp.ABYSS_PIN, self.doc.read_text(encoding="utf-8"))

    @unittest.skipUnless(
        (TOOLS.parent / "docs" / "THIRD_PARTY.md").is_file(),
        "docs/THIRD_PARTY.md not present",
    )
    def test_doc_mentions_the_checker(self):
        text = self.doc.read_text(encoding="utf-8")
        self.assertIn("check_third_party.py", text)
        self.assertIn("test_third_party.py", text)


if __name__ == "__main__":
    unittest.main()
