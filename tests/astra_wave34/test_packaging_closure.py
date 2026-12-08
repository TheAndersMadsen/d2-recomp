#!/usr/bin/env python3
"""Packaging closure check for the IP1 gameplay-input-generator package.

Independent gate for the three-file package that
`docs/fleet/INTEGRATION_PACKAGES_W32.md` (IP1, w29-gameplay-scripts via the
shared privatebuild history) proposes for staging:

  * `tools/recomp/make_gameplay_input_plan.py`
  * `tests/astra_wave29/test_gameplay_input_plan.py`
  * `docs/fleet/GAMEPLAY_INPUT_PLANS.md`

This checker proves the closure that the W32 package claimed, and keeps
proving it after staging:

  * the three package bytes are pinned (live bytes == W32 package pins,
    drift 0 at verification time; see docs/fleet/PACKAGING_CLOSURE_CHECK.md);
  * the doc's frozen sha256 table regenerates byte-identically through the
    generator (both prefixes, all five plans);
  * every CLI flag used by the doc's generator and runner recipes exists;
  * the owner suite runs green as a subprocess gate (`Ran 19 tests`/`OK`);
  * the boot_probe.c schema facts the owner suite cross-checks are pinned
    here too, with the dependency NAMED on failure: those facts exist only
    in the boot lineage's modified working-tree `boot_probe.c` (HEAD has no
    `input_load()` parser), so staging this package without the boot
    lineage's parser commit leaves the owner suite at 17/19 (2 schema
    cross-check failures). This checker turns that into an explained
    failure instead of a mystery.

Byte pins are staged-package provenance, not bureaucracy: if a successor
legitimately edits a packaged file, re-run this check plus the owner suite
and re-pin deliberately (update the hash and, if the suite grew, the test
count in `OwnerSuiteGateTests`).

Run: python3 tests/astra_wave34/test_packaging_closure.py
Stdlib only; this checker itself writes nothing (the gated child suite
uses its own unique dirs under build/privatebuild/).
"""

from __future__ import annotations

import hashlib
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents]
     if (p / "tools" / "recomp" / "make_gameplay_input_plan.py").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit(
        "test_packaging_closure: cannot locate "
        "tools/recomp/make_gameplay_input_plan.py above %s" % HERE)

TOOL = ROOT / "tools" / "recomp" / "make_gameplay_input_plan.py"
SUITE = ROOT / "tests" / "astra_wave29" / "test_gameplay_input_plan.py"
DOC = ROOT / "docs" / "fleet" / "GAMEPLAY_INPUT_PLANS.md"
PROBE = ROOT / "platform" / "host" / "boot_probe.c"
RUNNER = ROOT / "tools" / "recomp" / "run_boot.py"

sys.path.insert(0, str(TOOL.parent))

import make_gameplay_input_plan as mgip  # noqa: E402

# ---- the package under check (live bytes verified 2026-10-07; identical to
# ---- the W32 IP1 pins, drift 0). ------------------------------------------

PACKAGE = {
    "tools/recomp/make_gameplay_input_plan.py":
        "837b20e22a9ae76f61297f664f5a0375866c326f5a066fce0b72565496450e25",
    "tests/astra_wave29/test_gameplay_input_plan.py":
        "8717fcbc9f2035cf6ae40e467ada8624488ed3de3a82c54c07759578fd2f5920",
    "docs/fleet/GAMEPLAY_INPUT_PLANS.md":
        "d0dc74be985cee886e698a86da245a8411fb8f36418591fb019701fb9964a84a",
}

OWNER_SUITE_TEST_COUNT = 19

# ---- schema facts the owner suite cross-checks against boot_probe.c --------
# (mirrors SchemaCrossCheckTests plus the full key-name table the doc
# documents; every string verified present in the boot lineage's modified
# working-tree file and ABSENT from HEAD's 89b8d88d… version).

SCHEMA_PINS = (
    "scripted input (--input FILE)",
    "4096u",
    '"%15s %95s %31s %1s"',
    "0x8000u",
) + tuple('"%s"' % c for c in (
    "wait", "move", "ldown", "lup", "rdown", "rup",
    "click", "rclick", "key", "keydown", "keyup", "text", "shot", "log",
)) + tuple('{"%s"' % k for k in (
    "RETURN", "ENTER", "ESCAPE", "ESC", "TAB", "SPACE", "BACK",
    "LEFT", "UP", "RIGHT", "DOWN", "SHIFT", "CONTROL", "ALT",
))

SCHEMA_DEPENDENCY_NOTE = (
    "platform/host/boot_probe.c is missing the scripted-input schema facts "
    "required by tests/astra_wave29/test_gameplay_input_plan.py::"
    "SchemaCrossCheckTests. The facts exist only in the boot lineage's "
    "MODIFIED working-tree file (HEAD 89b8d88d… has no input_load() "
    "parser at all). Stage the gameplay-input package with or after the "
    "boot lineage's parser commit (w33-combat-observation / successors), "
    "or the committed tree runs the owner suite at 17/%d — exactly the two "
    "schema-cross-check tests fail. See "
    "docs/fleet/PACKAGING_CLOSURE_CHECK.md." % OWNER_SUITE_TEST_COUNT)

RUNNER_DEPENDENCY_NOTE = (
    "docs/fleet/GAMEPLAY_INPUT_PLANS.md's run recipe uses "
    "tools/recomp/run_boot.py --input/--state-dir, which exist only in the "
    "boot lineage's MODIFIED working-tree runner (HEAD 32abda0d… has "
    "neither). Nothing in the package executes the runner, so this is a "
    "doc-level dependency: the recipe becomes runnable when the boot "
    "lineage's runner commit lands.")

GENERATOR_RECIPE_FLAGS = ("--plan", "--prefix", "--out", "--force", "--list")
RUNNER_RECIPE_FLAGS = ("--plan", "--timeout", "--install-data", "--input",
                       "--lib", "--out", "--state-dir")


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def doc_hash_table(doc_text: str) -> dict[str, tuple[str, str]]:
    """Parse the doc's frozen hash table: | plan | `none` | `reload` |."""
    table: dict[str, tuple[str, str]] = {}
    for line in doc_text.splitlines():
        m = re.match(r"^\| (\S+) \| `([0-9a-f]{64})` \| `([0-9a-f]{64})` \|$",
                     line)
        if m:
            table[m.group(1)] = (m.group(2), m.group(3))
    return table


class PackageBytePinsTests(unittest.TestCase):
    """The staged bytes are exactly the closure-verified package bytes."""

    def test_package_files_exist_with_pinned_bytes(self):
        for rel, want in PACKAGE.items():
            path = ROOT / rel
            with self.subTest(file=rel):
                self.assertTrue(path.is_file(), rel)
                got = sha256(path)
                self.assertEqual(
                    got, want,
                    f"byte drift in {rel}: live {got} != pinned {want}. "
                    "The staged bytes no longer match the closure-checked "
                    "package — re-run this checker plus the owner suite and "
                    "re-pin deliberately (see "
                    "docs/fleet/PACKAGING_CLOSURE_CHECK.md).")


class BootProbeSchemaDependencyTests(unittest.TestCase):
    """The parser source carries the schema the owner suite cross-checks.

    This is the current-modified-vs-HEAD distinction: at a HEAD base the
    pins below are all absent (no input_load()), which is exactly the two
    owner-suite failures a package-only commit would show."""

    @classmethod
    def setUpClass(cls):
        cls.src = PROBE.read_text()

    def test_scripted_input_schema_facts_exist(self):
        missing = [p for p in SCHEMA_PINS if p not in self.src]
        self.assertEqual(
            missing, [],
            SCHEMA_DEPENDENCY_NOTE + f" missing pins: {missing!r}")

    def test_owner_suite_pins_the_same_probe_file(self):
        suite_src = SUITE.read_text()
        pin = 'PROBE = ROOT / "platform" / "host" / "boot_probe.c"'
        self.assertTrue(
            pin in suite_src,
            "owner suite no longer cross-checks boot_probe.c "
            f"({pin!r} absent); re-derive the schema dependency before "
            "re-pinning")


class DocCliClosureTests(unittest.TestCase):
    """Doc ↔ generator ↔ runner consistency (CLI dependencies)."""

    @classmethod
    def setUpClass(cls):
        cls.doc_text = DOC.read_text()

    def test_doc_hash_table_regenerates_byte_identical(self):
        table = doc_hash_table(self.doc_text)
        self.assertEqual(len(table), 5, f"parsed {sorted(table)}")
        self.assertEqual(sorted(table), sorted(mgip.PLANS))
        for name, (h_none, h_reload) in table.items():
            for prefix, want in (("none", h_none), ("reload", h_reload)):
                text = mgip.render_plan(mgip.PLANS[name], prefix)
                got = hashlib.sha256(text.encode()).hexdigest()
                with self.subTest(plan=name, prefix=prefix):
                    self.assertEqual(
                        got, want,
                        f"doc hash for {name} prefix={prefix} does not "
                        "regenerate byte-identically through the generator")

    def test_doc_generator_recipe_flags_exist(self):
        src = TOOL.read_text()
        for flag in GENERATOR_RECIPE_FLAGS:
            with self.subTest(flag=flag):
                self.assertTrue(flag in src,
                                f"generator lost {flag}; doc recipe dangles")

    def test_doc_runner_recipe_flags_exist(self):
        src = RUNNER.read_text()
        for flag in RUNNER_RECIPE_FLAGS:
            with self.subTest(flag=flag):
                self.assertTrue(flag in src,
                                RUNNER_DEPENDENCY_NOTE
                                + f" missing flag: {flag}")


class OwnerSuiteGateTests(unittest.TestCase):
    """Run the owner suite itself — the package gate is 19/19, not claims."""

    def test_owner_suite_runs_19_tests_ok(self):
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
        r = subprocess.run(
            [sys.executable, "-B", str(SUITE)],
            capture_output=True, text=True, env=env, cwd=str(ROOT),
            timeout=120)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        self.assertIn(f"Ran {OWNER_SUITE_TEST_COUNT} tests", r.stderr,
                      "owner suite test count changed; re-verify the "
                      "package and update OWNER_SUITE_TEST_COUNT with the "
                      "closure doc")
        self.assertIn("\nOK", r.stderr, r.stderr[-2000:])


if __name__ == "__main__":
    unittest.main(verbosity=2)
