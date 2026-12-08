#!/usr/bin/env python3
"""Wave-42 registration-census delta regression for tools/check_test_registration.py.

Focused successor check (w42-census-update) for the curated-census growth
this wave: the two completed wave-38 tests curated one-entry-each per the
w40-focused-registration census handoff
(docs/fleet/outbox/w40-focused-registration.md, TO root) and the w41-exit-ci
CI wiring. Full census narrative: docs/fleet/REGISTRATION_CENSUS_W42.md.

Live census (real repo, read-only, one checker invocation):

  * tests/astra_wave38/test_cooperative_exit.py — REGISTERED via exactly the
    aggregate-only make target `test-cooperative-exit` with ci=yes (w41-exit-ci
    wired it into ci.yml's Synthetic Python suites make line; the gate
    self-matrixes gcc+clang internally, so it must never join a per-compiler
    lane) and its curated fallback command withheld while registered.
  * tests/astra_wave38/cine_surface_owner_test.c — REGISTERED via exactly the
    `test-cine-surface-owner{,-sanitize}` lane pair, pinned ci=no at this
    snapshot: no ci.yml invocation reaches those lanes, and this census
    claims no CI coverage for them (wiring is the build/CI owners' decision;
    re-pin deliberately if that changes).
  * the three wave-37 curated standalone regressions stay MANUAL_ONLY with
    their owner-published commands and the default audit stays exit 2 with
    exactly those three gaps — expected honest registration gaps, neither
    faked to a pass nor counted as coverage.
  * no planned wave-42 work is claimed: no curated candidate lives under
    tests/astra_wave42/ and no census row names a wave-42 target (the
    in-flight USER32 exit lane belongs to w42-build-integration and is out
    of this census's scope).

Synthetic drift (throwaway fixture trees; the live tree is never written;
existing checker semantics only — registration supersedes a curated entry,
and a curated candidate with zero registration references degrades to
MANUAL_ONLY carrying exactly its published command, not UNREGISTERED triage
bait):

  * a curated Python candidate whose registering phony lane exists classifies
    REGISTERED with fallback withheld; deleting the lane flips it to
    MANUAL_ONLY with the curated command verbatim.
  * a curated C candidate dropped from its artifact rule's link-set variable
    (lane kept) flips to MANUAL_ONLY the same way.

Run: PYTHONDONTWRITEBYTECODE=1 python3 tests/astra_wave42/test_registration_delta.py
"""

from __future__ import annotations

import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
TOOL = REPO / "tools" / "check_test_registration.py"

# The wave-42 curated delta (wave-38 suites, registered by wave-40 lanes).
GATE_REL = "tests/astra_wave38/test_cooperative_exit.py"
GATE_LANE = "test-cooperative-exit"
OWNER_REL = "tests/astra_wave38/cine_surface_owner_test.c"
OWNER_LANES = {"test-cine-surface-owner", "test-cine-surface-owner-sanitize"}

# The three wave-37 curated standalone regressions: expected manual status,
# reported as actual gaps (tool exit 2) — never coverage.
MANUAL_GAPS = (
    "tests/astra_wave21/public_header_verify.py",
    "tests/astra_wave33/apple_geometry_order_test.py",
    "tests/astra_wave35/thread_membership_test.c",
)

# Wave-42 in-flight registration (w42-build-integration's USER32 exit lane):
# asserted ABSENT from every census row — no planned build claimed registered.
WAVE42_TARGET_PREFIX = "test-user32-cooperative-exit"
WAVE42_DIR_PREFIX = "tests/astra_wave42/"

MAKEFILE_LANES = """\
test-gate-lane:
\tpython3 tests/astra_wave38/test_cooperative_exit.py

OWNER_TEST_SRC := tests/astra_wave38/cine_surface_owner_test.c platform/host/cine_surface_owner.c

$(BUILD_DIR)/owner_test: $(OWNER_TEST_SRC)
\tcc -o $@ $(OWNER_TEST_SRC)

test-owner-lane: $(BUILD_DIR)/owner_test
\t$(BUILD_DIR)/owner_test
"""

HOST_MK = "# intentionally empty\n"
CI_YML = "jobs: {}\n"

GATE_STUB = 'raise SystemExit("synthetic census stub; never executed")\n'
OWNER_STUB = "int main(void) { return 0; }\n"


def load_tool_module():
    spec = importlib.util.spec_from_file_location("ctr_w42_delta", TOOL)
    module = importlib.util.module_from_spec(spec)
    saved = sys.dont_write_bytecode
    sys.dont_write_bytecode = True
    try:
        spec.loader.exec_module(module)
    finally:
        sys.dont_write_bytecode = saved
    return module


class FixtureTree:
    """Minimal repo-shaped tree; run() invokes the checker inside it."""

    def __init__(self, makefile=MAKEFILE_LANES):
        self.root = Path(tempfile.mkdtemp(prefix="w42-regdelta-"))
        (self.root / "platform/host").mkdir(parents=True)
        (self.root / ".github/workflows").mkdir(parents=True)
        (self.root / "tools").mkdir(parents=True)
        (self.root / "Makefile").write_text(makefile)
        (self.root / "platform/host/host.mk").write_text(HOST_MK)
        (self.root / ".github/workflows/ci.yml").write_text(CI_YML)
        shutil.copyfile(TOOL, self.root / "tools" / "check_test_registration.py")
        self.write(GATE_REL, GATE_STUB)
        self.write(OWNER_REL, OWNER_STUB)

    def write(self, rel, body):
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(body)

    def run(self, *args):
        return subprocess.run(
            [sys.executable, "tools/check_test_registration.py", *args],
            cwd=self.root, capture_output=True, text=True, check=False)

    def dispose(self):
        shutil.rmtree(self.root, ignore_errors=True)


def rows_of(proc):
    return {r["path"]: r for r in json.loads(proc.stdout)["candidates"]}


class LiveTreeDelta(unittest.TestCase):
    """The curated census delta against the real audited files (read-only)."""

    @classmethod
    def setUpClass(cls):
        cls.tool = load_tool_module()
        cls.proc = subprocess.run(
            [sys.executable, "tools/check_test_registration.py", "--json"],
            cwd=REPO, capture_output=True, text=True, check=False)
        cls.rows = rows_of(cls.proc)

    def test_curated_delta_present_and_gate_registered_ci_covered(self):
        """The cooperative-exit gate is curated and REGISTERED via exactly its
        aggregate-only lane, with ci=yes from the w41-exit-ci synthetic-job
        wiring; a per-compiler lane would violate the gate's single-pass
        requirement, so the exact target set is pinned. Re-pin deliberately
        if the CI wiring ever changes."""
        self.assertIn(GATE_REL, self.tool.KNOWN_MANUAL_TESTS,
                      "the wave-42 curated delta lost the gate entry")
        row = self.rows[GATE_REL]
        self.assertEqual(row["status"], "REGISTERED", GATE_REL)
        self.assertEqual(row["targets"], [GATE_LANE],
                         "%s: must stay the single aggregate-only lane"
                         % GATE_REL)
        self.assertTrue(row["ci_covered"],
                        "%s: census pinned ci=yes (w41-exit-ci synthetic-job "
                        "wiring); if ci.yml changed, re-pin deliberately"
                        % GATE_REL)
        self.assertNotIn("command", row,
                         "%s: fallback must be withheld while registered"
                         % GATE_REL)

    def test_surface_owner_registered_without_any_ci_claim(self):
        """The surface-owner suite is curated and REGISTERED via exactly its
        w40 lane pair. ci=no at this snapshot: nothing in ci.yml reaches
        those lanes and this census claims no coverage — informational only,
        the wiring decision belongs to the build/CI owners."""
        self.assertIn(OWNER_REL, self.tool.KNOWN_MANUAL_TESTS,
                      "the wave-42 curated delta lost the surface-owner entry")
        row = self.rows[OWNER_REL]
        self.assertEqual(row["status"], "REGISTERED", OWNER_REL)
        self.assertEqual(set(row["targets"]), OWNER_LANES,
                         "%s: lane set drifted from the pinned wave-40 pair"
                         % OWNER_REL)
        self.assertFalse(row["ci_covered"],
                         "%s: census pinned ci=no — no ci.yml invocation "
                         "reaches these lanes; if wiring lands, re-pin "
                         "deliberately" % OWNER_REL)
        self.assertNotIn("command", row,
                         "%s: fallback must be withheld while registered"
                         % OWNER_REL)

    def test_manual_gaps_stay_honest(self):
        """Expected manual status stays MANUAL_ONLY with the owner's exact
        command; the audit's exit 2 and gap count 3 are the honest gate — a
        green exit here would be a fake pass."""
        self.assertEqual(self.proc.returncode, 2,
                         "the three documented manual-only suites are real "
                         "registration gaps; a green exit would be a fake pass")
        payload = json.loads(self.proc.stdout)
        self.assertEqual(payload["gap_count"], len(MANUAL_GAPS))
        for rel in MANUAL_GAPS:
            row = self.rows[rel]
            self.assertEqual(row["status"], "MANUAL_ONLY", rel)
            self.assertFalse(row["ci_covered"], rel)
            self.assertEqual(row["command"],
                             self.tool.KNOWN_MANUAL_TESTS[rel]["command"],
                             "%s: command drifted from the curated table" % rel)
            self.assertEqual(row["evidence"],
                             self.tool.KNOWN_MANUAL_TESTS[rel]["evidence"], rel)
        statuses = [r["status"] for r in self.rows.values()]
        self.assertNotIn("UNREGISTERED", statuses)
        self.assertNotIn("MISSING", statuses)
        # Every non-manual curated candidate is REGISTERED (15 = 12 legacy
        # + w39 cine-callers + the two wave-42 delta entries).
        self.assertEqual(statuses.count("REGISTERED"), 15)
        self.assertEqual(statuses.count("MANUAL_ONLY"), len(MANUAL_GAPS))

    def test_no_wave42_registration_claims(self):
        """The census claims no planned wave-42 build: no curated candidate
        under tests/astra_wave42/ and no row naming the in-flight USER32
        exit lane (w42-build-integration's scope, still mutating shared
        sources). A successor curating finished wave-42 work must re-pin
        this deliberately."""
        for rel in self.tool.KNOWN_MANUAL_TESTS:
            self.assertFalse(rel.startswith(WAVE42_DIR_PREFIX),
                             "%s: wave-42 work claimed by the census" % rel)
        for row in self.rows.values():
            for target in row["targets"]:
                self.assertFalse(target.startswith(WAVE42_TARGET_PREFIX),
                                 "%s: %s claims a wave-42 target"
                                 % (row["path"], target))


class SyntheticDrift(unittest.TestCase):
    """Curated fallback semantics on existing checker semantics only."""

    def setUp(self):
        self.fixtures = []

    def tearDown(self):
        for fix in self.fixtures:
            fix.dispose()

    def make_fixture(self):
        fix = FixtureTree()
        self.fixtures.append(fix)
        return fix

    def test_landed_lanes_register_both_curated_candidates(self):
        fix = self.make_fixture()
        proc = fix.run(GATE_REL, OWNER_REL, "--json")
        rows = rows_of(proc)
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(rows[GATE_REL]["status"], "REGISTERED")
        self.assertEqual(rows[GATE_REL]["targets"], ["test-gate-lane"])
        self.assertEqual(rows[OWNER_REL]["status"], "REGISTERED")
        self.assertEqual(rows[OWNER_REL]["targets"], ["test-owner-lane"])
        for rel in (GATE_REL, OWNER_REL):
            self.assertNotIn("command", rows[rel])  # superseded while registered

    def test_gate_lane_disappearance_flips_to_manual_fallback(self):
        """Deleting the phony lane must degrade the curated candidate to
        MANUAL_ONLY carrying exactly its published command — an honest
        reported gap, not UNREGISTERED triage bait."""
        tool = load_tool_module()
        fix = self.make_fixture()
        proc = fix.run(GATE_REL, "--json")
        self.assertEqual(rows_of(proc)[GATE_REL]["status"], "REGISTERED")
        fix.write("Makefile", "\n".join(
            line for line in MAKEFILE_LANES.splitlines()
            if not line.startswith("test-gate-lane")
            and "test_cooperative_exit" not in line) + "\n")
        proc = fix.run(GATE_REL, "--json")
        row = rows_of(proc)[GATE_REL]
        self.assertEqual(proc.returncode, 2)
        self.assertEqual(row["status"], "MANUAL_ONLY")
        self.assertFalse(row["ci_covered"])
        self.assertEqual(row["command"],
                         tool.KNOWN_MANUAL_TESTS[GATE_REL]["command"])
        self.assertNotIn("UNREGISTERED", [row["status"]])

    def test_owner_wrong_link_set_flips_to_manual_fallback(self):
        """Dropping the curated C candidate from its artifact rule's link-set
        variable (lane kept) must degrade it to MANUAL_ONLY as well."""
        tool = load_tool_module()
        fix = self.make_fixture()
        proc = fix.run(OWNER_REL, "--json")
        self.assertEqual(rows_of(proc)[OWNER_REL]["status"], "REGISTERED")
        fix.write("Makefile", MAKEFILE_LANES.replace(
            "OWNER_TEST_SRC := tests/astra_wave38/cine_surface_owner_test.c"
            " platform/host/cine_surface_owner.c",
            "OWNER_TEST_SRC := platform/host/cine_surface_owner.c"))
        proc = fix.run(OWNER_REL, "--json")
        row = rows_of(proc)[OWNER_REL]
        self.assertEqual(proc.returncode, 2)
        self.assertEqual(row["status"], "MANUAL_ONLY")
        self.assertFalse(row["ci_covered"])
        self.assertEqual(row["command"],
                         tool.KNOWN_MANUAL_TESTS[OWNER_REL]["command"])
        self.assertNotIn("UNREGISTERED", [row["status"]])


if __name__ == "__main__":
    unittest.main(verbosity=2)
