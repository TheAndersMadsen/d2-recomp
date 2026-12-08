#!/usr/bin/env python3
"""Synthetic-fixture tests for tools/check_test_registration.py.

Every test builds its own throwaway repository-shaped tree (Makefile,
platform/host/host.mk, .github/workflows/ci.yml, fake tests) in a unique
per-run temporary directory, so the suite stays deterministic while fleet
peers concurrently edit the real files: the live tree is never written and
never scanned wholesale. Verifies each classification (AUTO_WILDCARD,
REGISTERED via direct recipe reference and via `unittest discover`,
MANUAL_ONLY with its curated exact command, UNREGISTERED without one,
MISSING), the curated default scope (no arguments audits exactly the curated
table), evidence-kind labeling (`direct` vs `runner-mediated` owner
commands), registered curated entries withholding their fallback command,
sub-make target closure, CI coverage reachability through the
fleet-runner `--target` form, exit codes, JSON output, the heuristic-scan
label, and the read-only guarantee (running the checker twice changes
nothing in the fixture tree).

Run: python3 tests/test_test_registration.py
"""

from __future__ import annotations

import hashlib
import importlib.util
import json
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent
TOOL = REPO / "tools" / "check_test_registration.py"

MAKEFILE = """\
PYTHON ?= python3
RUNTIME_TEST_SRC := $(wildcard runtime/src/*_test.c)
RUNTIME_MODULES := $(sort $(patsubst runtime/src/%_test.c,%,$(RUNTIME_TEST_SRC)))
RUNTIME_MODULE_TARGETS := $(addprefix runtime-module-,$(RUNTIME_MODULES))

.PHONY: all test runtime unit-tests mod-prereq
all:
\t+@$(MAKE) --no-print-directory -k test runtime

test:
\t@failed=0; $(PYTHON) tests/registered/aggregated_test.py || failed=1; \\
\t$(PYTHON) -m unittest tests.modstyle_test || failed=1; exit $$failed

mod-prereq: tests/registered/prereq_test.py
\t$(PYTHON) tests/registered/prereq_test.py

runtime:
\t+@$(MAKE) --no-print-directory -k $(RUNTIME_MODULE_TARGETS)

unit-tests:
\t$(PYTHON) -m unittest discover -s tests/discovered -v
"""

HOST_MK = """\
.PHONY: host-only-test
host-only-test:
\t$(PYTHON) tests/registered/host_only_test.py
"""

CI_YML = """\
jobs:
  test:
    steps:
      - name: core
        run: nice -n 10 make -k -j3 test runtime
      - name: synthetic
        run: nice -n 10 make -k -j3 unit-tests
      - name: runner
        run: tools/check_all.sh --target host-only-test
"""

PLAIN_PY = "raise SystemExit(0)\n"
C_TEST = "int main(void) { return 0; }\n"

MANUAL_REL = "tests/manual/manual_test.py"
# Injects one synthetic curated entry into the fixture's copy of the tool, so
# the subprocess classifies it MANUAL_ONLY without touching the real table.
MANUAL_TABLE_ENTRY = (
    '    "%s": {\n'
    '        "kind": "python",\n'
    '        "delivered_by": "synthetic",\n'
    '        "provenance": "synthetic fixture",\n'
    '        "command": "python3 %s",\n'
    '        "command_note": "synthetic",\n'
    '    },\n'
) % (MANUAL_REL, MANUAL_REL)


class FixtureTree:
    """Minimal repo-shaped tree; run() invokes the checker inside it."""

    def __init__(self, makefile=MAKEFILE, host_mk=HOST_MK, ci=CI_YML,
                 tool_patch=None):
        self.root = Path(tempfile.mkdtemp(prefix="regcheck-test-"))
        (self.root / "platform/host").mkdir(parents=True)
        (self.root / ".github/workflows").mkdir(parents=True)
        (self.root / "runtime/src").mkdir(parents=True)
        (self.root / "tools").mkdir(parents=True)
        (self.root / "Makefile").write_text(makefile)
        (self.root / "platform/host/host.mk").write_text(host_mk)
        (self.root / ".github/workflows/ci.yml").write_text(ci)
        tool_text = TOOL.read_text()
        if tool_patch:
            old, new = tool_patch
            assert old in tool_text, "tool patch anchor missing"
            tool_text = tool_text.replace(old, new, 1)
        (self.root / "tools/check_test_registration.py").write_text(tool_text)

    def write(self, rel, body):
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(body)
        return rel

    def snapshot(self):
        return sorted(str(p.relative_to(self.root))
                      for p in self.root.rglob("*") if p.is_file())

    def digest(self, rel):
        return hashlib.sha256((self.root / rel).read_bytes()).hexdigest()

    def run(self, *args):
        return subprocess.run(
            [sys.executable, "tools/check_test_registration.py", *args],
            cwd=self.root, capture_output=True, text=True, check=False)

    def dispose(self):
        shutil.rmtree(self.root, ignore_errors=True)


def load_tool_module():
    spec = importlib.util.spec_from_file_location("ctr_under_test", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class CheckerTest(unittest.TestCase):
    def setUp(self):
        self.fixtures = []

    def tearDown(self):
        for fix in self.fixtures:
            fix.dispose()

    def make_fixture(self, populate=True, **kwargs):
        fix = FixtureTree(**kwargs)
        self.fixtures.append(fix)
        if populate:
            fix.write("tests/registered/aggregated_test.py", PLAIN_PY)
            fix.write("tests/registered/host_only_test.py", PLAIN_PY)
            fix.write("tests/discovered/disc_test.py", PLAIN_PY)
            fix.write("runtime/src/example_test.c", C_TEST)
            fix.write("tests/stray/unknown_test.py", PLAIN_PY)
        return fix

    @staticmethod
    def rows(proc):
        return {r["path"]: r for r in json.loads(proc.stdout)["candidates"]}

    def test_explicit_recipe_reference_is_registered(self):
        fix = self.make_fixture()
        proc = fix.run("tests/registered/aggregated_test.py", "--json")
        self.assertEqual(proc.returncode, 0)
        row = self.rows(proc)["tests/registered/aggregated_test.py"]
        self.assertEqual(row["status"], "REGISTERED")
        self.assertIn("test", row["targets"])
        self.assertTrue(row["ci_covered"])  # ci.yml runs `make test`

    def test_discover_directory_membership_is_registered(self):
        fix = self.make_fixture()
        proc = fix.run("tests/discovered/disc_test.py", "--json")
        row = self.rows(proc)["tests/discovered/disc_test.py"]
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(row["status"], "REGISTERED")
        self.assertIn("unit-tests", row["targets"])
        self.assertTrue(row["ci_covered"])

    def test_runtime_wildcard_is_auto_and_ci_covered(self):
        fix = self.make_fixture()
        proc = fix.run("runtime/src/example_test.c", "--json")
        row = self.rows(proc)["runtime/src/example_test.c"]
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(row["status"], "AUTO_WILDCARD")
        self.assertEqual(row["wildcard"], "runtime/src/*_test.c")
        self.assertIn("runtime", row["targets"])
        self.assertTrue(row["ci_covered"])

    def test_module_style_and_prereq_line_registration(self):
        """`python -m unittest tests.modstyle_test` and a prerequisite on the
        target line both count as registration."""
        fix = self.make_fixture()
        fix.write("tests/modstyle_test.py", PLAIN_PY)
        fix.write("tests/registered/prereq_test.py", PLAIN_PY)
        proc = fix.run("tests/modstyle_test.py", "tests/registered/prereq_test.py",
                       "--json")
        rows = self.rows(proc)
        self.assertEqual(rows["tests/modstyle_test.py"]["status"], "REGISTERED")
        self.assertIn("test", rows["tests/modstyle_test.py"]["targets"])
        self.assertEqual(rows["tests/registered/prereq_test.py"]["status"], "REGISTERED")
        self.assertIn("mod-prereq", rows["tests/registered/prereq_test.py"]["targets"])
        self.assertEqual(proc.returncode, 0)

    def test_variable_listed_source_counts_as_registration(self):
        """Sources named in a `NAME := tests/...` assignment that a rule
        references as $(NAME) are registered (common Makefile idiom)."""
        makefile = MAKEFILE + """
SYNC_TEST_SRC := tests/registered/varlisted_test.c runtime/src/example.c

var-target: $(SYNC_TEST_SRC)
\t$(PYTHON) -m unittest discover -s tests/discovered -v
"""
        fix = self.make_fixture(makefile=makefile)
        fix.write("tests/registered/varlisted_test.py", PLAIN_PY)
        fix.write("tests/registered/varlisted_test.c", C_TEST)
        proc = fix.run("tests/registered/varlisted_test.c", "--json")
        row = self.rows(proc)["tests/registered/varlisted_test.c"]
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(row["status"], "REGISTERED")
        self.assertIn("var-target", row["targets"])

    def test_ci_direct_python_invocation_counts_as_registration(self):
        fix = self.make_fixture()
        fix.write("tools/directly_run_test.py", PLAIN_PY)
        ci = "jobs:\n  guard:\n    steps:\n      - run: python3 tools/directly_run_test.py\n"
        fix2 = self.make_fixture(populate=False, ci=ci)
        fix2.write("tools/directly_run_test.py", PLAIN_PY)
        proc = fix2.run("tools/directly_run_test.py", "--json")
        row = self.rows(proc)["tools/directly_run_test.py"]
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(row["status"], "REGISTERED")
        self.assertEqual(row["targets"], ["ci-direct"])
        self.assertTrue(row["ci_covered"])
        # the same file in a tree whose CI does not name it stays unregistered
        proc_plain = fix.run("tools/directly_run_test.py", "--json")
        self.assertEqual(
            self.rows(proc_plain)["tools/directly_run_test.py"]["status"],
            "UNREGISTERED")

    def test_host_mk_target_reachable_via_runner_ci_target(self):
        fix = self.make_fixture()
        proc = fix.run("tests/registered/host_only_test.py", "--json")
        row = self.rows(proc)["tests/registered/host_only_test.py"]
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(row["status"], "REGISTERED")
        self.assertIn("host-only-test", row["targets"])
        # ci.yml invokes the fleet runner with --target host-only-test.
        self.assertTrue(row["ci_covered"])

    def test_known_manual_only_has_exact_curated_command(self):
        fix = self.make_fixture(
            tool_patch=("KNOWN_MANUAL_TESTS = {",
                        "KNOWN_MANUAL_TESTS = {\n" + MANUAL_TABLE_ENTRY))
        fix.write(MANUAL_REL, PLAIN_PY)
        proc = fix.run(MANUAL_REL, "--json")
        row = self.rows(proc)[MANUAL_REL]
        self.assertEqual(proc.returncode, 2)  # manual-only is a registration gap
        self.assertEqual(row["status"], "MANUAL_ONLY")
        self.assertEqual(row["command"], "python3 %s" % MANUAL_REL)
        self.assertEqual(row["delivered_by"], "synthetic")
        self.assertFalse(row["ci_covered"])

    def test_unregistered_file_gets_no_command_and_fails_gate(self):
        fix = self.make_fixture()
        proc = fix.run("tests/stray/unknown_test.py", "--json")
        row = self.rows(proc)["tests/stray/unknown_test.py"]
        self.assertEqual(proc.returncode, 2)
        self.assertEqual(row["status"], "UNREGISTERED")
        self.assertNotIn("command", row)  # never invents a runnable command
        self.assertFalse(row["ci_covered"])

    def test_missing_candidate(self):
        fix = self.make_fixture()
        proc = fix.run("tests/nowhere_test.py", "--json")
        row = self.rows(proc)["tests/nowhere_test.py"]
        self.assertEqual(proc.returncode, 2)
        self.assertEqual(row["status"], "MISSING")

    def test_registered_but_not_ci_invoked_is_informational_only(self):
        fix = self.make_fixture(ci="jobs: {}\n")
        proc = fix.run("tests/registered/aggregated_test.py", "--json")
        row = self.rows(proc)["tests/registered/aggregated_test.py"]
        self.assertEqual(proc.returncode, 0)  # registration exists; CI wiring is not audited as a gap
        self.assertEqual(row["status"], "REGISTERED")
        self.assertFalse(row["ci_covered"])

    def test_submake_closure_attributes_child_target(self):
        # ci runs `make all`; `all` sub-invokes `test`, and the file appears
        # only in the child recipe. Registration target stays `test`, but CI
        # reachability propagates through the sub-make edge.
        fix = self.make_fixture(ci="jobs:\n  steps:\n    - run: make all\n")
        proc = fix.run("tests/registered/aggregated_test.py", "--json")
        row = self.rows(proc)["tests/registered/aggregated_test.py"]
        self.assertEqual(row["status"], "REGISTERED")
        self.assertIn("test", row["targets"])
        self.assertTrue(row["ci_covered"])

    def test_scan_reports_unregistered_and_labels_heuristic(self):
        fix = self.make_fixture()
        as_text = fix.run("--scan")
        as_json = fix.run("--scan", "--json")
        payload = json.loads(as_json.stdout)
        self.assertTrue(payload["scan_heuristic"])
        rows = self.rows(as_json)
        self.assertEqual(rows["tests/stray/unknown_test.py"]["status"], "UNREGISTERED")
        self.assertNotEqual(rows["runtime/src/example_test.c"]["status"], "UNREGISTERED")
        self.assertIn("NOT a completeness claim", as_text.stdout)
        self.assertEqual(payload["gap_count"],
                         sum(r["status"] in ("MANUAL_ONLY", "UNREGISTERED", "MISSING")
                             for r in payload["candidates"]))

    def test_checker_is_read_only_and_deterministic(self):
        fix = self.make_fixture()
        before = fix.snapshot()
        digests = {rel: fix.digest(rel) for rel in before}
        first = fix.run("tests/registered/aggregated_test.py", "--scan")
        second = fix.run("tests/registered/aggregated_test.py", "--scan")
        self.assertEqual(first.stdout, second.stdout)
        self.assertEqual(first.returncode, second.returncode)
        self.assertEqual(fix.snapshot(), before)
        self.assertEqual({rel: fix.digest(rel) for rel in before}, digests)

    def test_missing_makefile_is_operational_error(self):
        fix = self.make_fixture(populate=False)
        (fix.root / "Makefile").unlink()
        proc = fix.run()
        self.assertEqual(proc.returncode, 1)
        self.assertIn("operational error", proc.stderr)

    def test_json_and_text_views_agree(self):
        fix = self.make_fixture()
        as_json = fix.run("runtime/src/example_test.py", "--json")
        as_text = fix.run("runtime/src/example_test.py")
        self.assertEqual(json.loads(as_json.stdout)["gap_count"], 1)
        self.assertIn("RESULT 1 candidate(s), 1 gap(s)", as_text.stdout)

    def test_default_candidates_are_the_curated_table(self):
        """With no path arguments the tool audits exactly the curated table's
        keys — the bounded audit scope, never a tree-wide census."""
        fix = self.make_fixture()
        proc = fix.run("--json")
        payload = json.loads(proc.stdout)
        tool = load_tool_module()
        self.assertEqual(sorted(r["path"] for r in payload["candidates"]),
                         sorted(tool.KNOWN_MANUAL_TESTS))
        # none of the curated paths exist in the fixture tree: every row is
        # MISSING, so the gate must fail rather than report green.
        self.assertEqual(payload["gap_count"], len(payload["candidates"]))
        self.assertEqual(proc.returncode, 2)

    def test_registered_curated_entry_withholds_fallback_command(self):
        """A curated entry whose file is registered classifies REGISTERED and
        must NOT carry its curated command: landing a registration supersedes
        the manual-only fallback (no manual lane is counted as covered)."""
        reg_rel = "tests/registered/aggregated_test.py"
        entry = (
            '    "%s": {\n'
            '        "kind": "python",\n'
            '        "delivered_by": "synthetic",\n'
            '        "provenance": "synthetic fixture",\n'
            '        "command": "python3 %s",\n'
            '        "command_note": "synthetic",\n'
            '        "evidence": "runner-mediated",\n'
            '    },\n'
        ) % (reg_rel, reg_rel)
        fix = self.make_fixture(
            tool_patch=("KNOWN_MANUAL_TESTS = {",
                        "KNOWN_MANUAL_TESTS = {\n" + entry))
        as_json = fix.run(reg_rel, "--json")
        as_text = fix.run(reg_rel)
        row = self.rows(as_json)[reg_rel]
        self.assertEqual(as_json.returncode, 0)
        self.assertEqual(row["status"], "REGISTERED")
        self.assertIn("test", row["targets"])
        self.assertNotIn("command", row)   # fallback withheld while registered
        self.assertNotIn("command:", as_text.stdout)

    def test_manual_only_entry_labels_evidence_kind(self):
        """MANUAL_ONLY rows carry their owner-published evidence kind, so a
        runner-mediated command is never mistaken for a registered lane."""
        fix = self.make_fixture(
            tool_patch=("KNOWN_MANUAL_TESTS = {",
                        "KNOWN_MANUAL_TESTS = {\n" + MANUAL_TABLE_ENTRY))
        fix.write(MANUAL_REL, PLAIN_PY)
        as_json = fix.run(MANUAL_REL, "--json")
        as_text = fix.run(MANUAL_REL)
        row = self.rows(as_json)[MANUAL_REL]
        self.assertEqual(row["status"], "MANUAL_ONLY")
        self.assertEqual(row["evidence"], "direct")
        self.assertIn("evidence: direct", as_text.stdout)

    def test_curated_table_matches_the_live_repository(self):
        """Honesty guard on the real table: every curated path and every
        repo file a curated command names must exist right now, and every
        entry must carry provenance, a command and an evidence kind."""
        tool = load_tool_module()
        for rel, entry in sorted(tool.KNOWN_MANUAL_TESTS.items()):
            self.assertTrue((REPO / rel).is_file(), "candidate missing: %s" % rel)
            self.assertTrue(entry["provenance"], rel)
            self.assertTrue(entry["command"], rel)
            self.assertIn(entry.get("evidence"), ("direct", "runner-mediated"),
                          "%s: evidence kind must be direct or runner-mediated" % rel)
            for word in shlex.split(entry["command"]):
                if word.startswith("$") or "/" not in word:
                    continue
                if word.startswith("build/"):
                    # gitignored owner evidence snapshots: only usable while
                    # that private run exists; the audit re-run (pasted in the
                    # status doc), not this regression, checks their presence.
                    continue
                candidate = REPO / word
                if candidate.suffix in (".py", ".c", ".h", ".md"):
                    self.assertTrue(candidate.is_file(),
                                    "%s command names missing %s" % (rel, word))


if __name__ == "__main__":
    unittest.main(verbosity=2)
