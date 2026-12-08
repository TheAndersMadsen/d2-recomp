#!/usr/bin/env python3
"""Wave-37 census regression for tools/check_test_registration.py.

Two layers, mirroring the audit in docs/fleet/TEST_REGISTRATION_W37.md:

Live census (real repo, read-only): the curated table's twelve legacy
focused tests must stay REGISTERED and CI-covered — each explained by its
landed make lane, including the completed wave-31 media lanes and wave-36
cine-frame lanes owned by the build-rules owner — the wave-39 wiring
(cine-caller census self-test into ci.yml's Synthetic Python suites step,
by w39-caller-ci) must show that suite REGISTERED via the synthetic
ci-direct target with ci=yes and its curated fallback command withheld, and
the two wave-40 curated wave-38 entries (cooperative-exit gate, cine
surface owner; W40_REGISTERED below) must stay REGISTERED via their landed
make lanes. The three remaining wave-37 curated standalone regressions (public header
checker, apple geometry order, thread membership) must stay MANUAL_ONLY
with exactly their owner-published command: an expected manual status that
is reported as an actual registration gap (tool exit 2), neither faked to a
pass nor forced to a failure, and never counted as coverage. The wave-36
frame-lane fixtures are pinned to their exact phony lane pairs.

Synthetic drift (throwaway fixture trees; the live tree is never written
and never scanned wholesale): a candidate whose registering phony lane
disappears (missing target) and a candidate dropped from its rule's
link-set variable (wrong link set) must both flip to UNREGISTERED and be
counted as gaps. These use only the checker's existing textual semantics —
an `$(VAR)`-form artifact rule registers nothing on its own; the candidate
file must be reachable from a runnable phony target (verified against the
tool before relying on it).

Run: python3 tests/astra_wave37/test_registration_census.py
"""

from __future__ import annotations

import hashlib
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

# The twelve pre-wave-37 curated candidates: all registered via landed lanes
# (w15 aggregates through w31 media lanes). Order/pairs asserted loosely; the
# per-candidate target pins live in the tool's rendered output and the census
# doc, not here — these keys must classify REGISTERED + ci_covered.
LEGACY_REGISTERED = [
    "tests/astra_wave15/memory_access_test.c",
    "tests/astra_wave15/save_header_test.py",
    "tests/astra_wave19/async_preflight_test.c",
    "tests/astra_wave20/save_itemdb_verify.py",
    "tests/astra_wave20/seh_activation_test.c",
    "tests/astra_wave22/async_source_test.c",
    "tests/astra_wave22/seh_recovery_test.c",
    "tests/drlg_harness_test.py",
    "tests/test_d2s_bundle.py",
    "tests/test_doc_links.py",
    "tests/test_mapview.py",
    "tests/test_third_party.py",
]

# Wave-37 curated standalone regressions still expected manual: documented
# owner, expected manual status. MANUAL_ONLY is a *reported* gap (exit 2),
# with the owner's exact command — the tool never invents one and never
# counts manual as covered. The fourth original entry,
# tests/astra_wave32/test_cine_metadata_callers.py, moved to W39_REGISTERED.
WAVE37_MANUAL = {
    "tests/astra_wave21/public_header_verify.py": "direct",
    "tests/astra_wave33/apple_geometry_order_test.py": "direct",
    "tests/astra_wave35/thread_membership_test.c": "runner-mediated",
}

# w39-caller-ci wired the wave-32 cine-metadata callers suite into ci.yml's
# existing Synthetic Python suites step as a direct `python3` invocation
# (stdlib-only synthetic; no make lane — Makefile owned by the active
# w38-runtime-build). The tool classifies a ci.yml-invoked test path
# REGISTERED with the synthetic "ci-direct" target and ci=yes; landing a
# registration supersedes the curated entry, so its fallback command is
# withheld. No coverage claim is made for the three WAVE37_MANUAL suites.
W39_REGISTERED = ["tests/astra_wave32/test_cine_metadata_callers.py"]

# Wave-40 build-owner registrations curated into the tool's table (the
# "wave 42 census extension" block in tools/check_test_registration.py,
# served from the w40-focused-registration census handoff
# docs/fleet/outbox/w40-focused-registration.md TO root): the wave-38
# cooperative-exit gate (aggregate-only lane test-cooperative-exit) and the
# wave-38 cine surface owner suite (test-cine-surface-owner{,-sanitize}).
# Both classify REGISTERED via their landed make lanes today, so their
# curated fallback commands are withheld; a future lane loss degrades to an
# honest MANUAL_ONLY gap with a published command, not UNREGISTERED triage
# bait. The live REGISTERED count must include them — derived from the
# curated entries, never a bare number.
W40_REGISTERED = [
    "tests/astra_wave38/test_cooperative_exit.py",
    "tests/astra_wave38/cine_surface_owner_test.c",
]

# Exact lane pins for the wave-40 curated entries (live table; re-pin
# deliberately if a lane or its CI wiring changes).
W40_LANES = {
    "tests/astra_wave38/test_cooperative_exit.py":
        {"test-cooperative-exit"},
    "tests/astra_wave38/cine_surface_owner_test.c":
        {"test-cine-surface-owner", "test-cine-surface-owner-sanitize"},
}

# Completed wave-36 build-frame lanes (w36-build-frame-lanes link sets in the
# Makefile): the census pins each fixture to its exact phony pair so a
# vanished lane or a retargeted artifact is a visible census diff. CI wiring
# is the build owner's decision and is informational only in the tool; these
# were wired into ci.yml's Synthetic C lanes step by w38-frame-ci during this
# census window, so they pin ci=yes — re-pin deliberately if that changes.
FRAME_LANES = {
    "tests/astra_wave28/cine_frame_copy_test.c":
        {"test-cine-frame-copy", "test-cine-frame-copy-sanitize"},
    "tests/astra_wave29/cine_frame_session_test.c":
        {"test-cine-frame-session", "test-cine-frame-session-sanitize"},
}

MAKEFILE = """\
PYTHON ?= python3
FRAME_TEST_SRC := tests/reg/linked_test.c platform/host/helper.c

$(BUILD_DIR)/linked_test: $(FRAME_TEST_SRC)
\tcc -o $@ $(FRAME_TEST_SRC)

test-linked-lane: $(BUILD_DIR)/linked_test
\t$(BUILD_DIR)/linked_test
"""

HOST_MK = "# intentionally empty\n"
CI_YML = "jobs: {}\n"

CANDIDATE_REL = "tests/reg/linked_test.c"
CANDIDATE_C = "int main(void) { return 0; }\n"
HELPER_C = "int helper(void) { return 0; }\n"


def load_tool_module():
    spec = importlib.util.spec_from_file_location("ctr_w37_census", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class FixtureTree:
    """Minimal repo-shaped tree; run() invokes the checker inside it."""

    def __init__(self, makefile=MAKEFILE):
        self.root = Path(tempfile.mkdtemp(prefix="w37-census-"))
        (self.root / "platform/host").mkdir(parents=True)
        (self.root / ".github/workflows").mkdir(parents=True)
        (self.root / "tools").mkdir(parents=True)
        (self.root / "Makefile").write_text(makefile)
        (self.root / "platform/host/host.mk").write_text(HOST_MK)
        (self.root / ".github/workflows/ci.yml").write_text(CI_YML)
        shutil.copyfile(TOOL, self.root / "tools" / "check_test_registration.py")
        self.write(CANDIDATE_REL, CANDIDATE_C)
        self.write("platform/host/helper.c", HELPER_C)

    def write(self, rel, body):
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(body)

    def digest(self, rel):
        return hashlib.sha256((self.root / rel).read_bytes()).hexdigest()

    def run(self, *args):
        return subprocess.run(
            [sys.executable, "tools/check_test_registration.py", *args],
            cwd=self.root, capture_output=True, text=True, check=False)

    def dispose(self):
        shutil.rmtree(self.root, ignore_errors=True)


def rows_of(proc):
    return {r["path"]: r for r in json.loads(proc.stdout)["candidates"]}


class LiveTreeCensus(unittest.TestCase):
    """The curated census against the real audited files (read-only)."""

    @classmethod
    def setUpClass(cls):
        cls.proc = subprocess.run(
            [sys.executable, "tools/check_test_registration.py", "--json"],
            cwd=REPO, capture_output=True, text=True, check=False)
        cls.rows = rows_of(cls.proc)

    def test_census_scope_is_exactly_the_curated_table(self):
        tool = load_tool_module()
        self.assertEqual(sorted(self.rows),
                         sorted(tool.KNOWN_MANUAL_TESTS),
                         "default census scope drifted from the curated table")

    def test_legacy_twelve_stay_registered_and_ci_covered(self):
        for rel in LEGACY_REGISTERED:
            row = self.rows[rel]
            self.assertEqual(row["status"], "REGISTERED", rel)
            self.assertTrue(row["targets"], "%s: no registering target" % rel)
            self.assertTrue(row["ci_covered"],
                            "%s: registered lane lost its CI invocation" % rel)
            self.assertNotIn("command", row,
                             "%s: fallback must be withheld while registered" % rel)

    def test_wave37_manual_candidates_report_actual_gaps(self):
        """Expected manual status: MANUAL_ONLY with the owner's command is the
        honest state — the census reports the registration gap (exit 2) and
        never counts a manual command as coverage. The w39-registered suite is
        excluded on purpose; no coverage is claimed for these three."""
        tool = load_tool_module()
        self.assertEqual(self.proc.returncode, 2,
                         "the three documented manual-only suites are real "
                         "registration gaps; a green exit would be a fake pass")
        for rel, evidence in WAVE37_MANUAL.items():
            row = self.rows[rel]
            self.assertEqual(row["status"], "MANUAL_ONLY", rel)
            self.assertFalse(row["ci_covered"], rel)
            self.assertEqual(row["evidence"], evidence, rel)
            self.assertEqual(row["command"], tool.KNOWN_MANUAL_TESTS[rel]["command"],
                             "%s: command drifted from the curated table" % rel)
            self.assertTrue(row["provenance"], rel)
        statuses = [r["status"] for r in self.rows.values()]
        self.assertEqual(statuses.count("REGISTERED"),
                         len(LEGACY_REGISTERED) + len(W39_REGISTERED)
                         + len(W40_REGISTERED))
        self.assertEqual(statuses.count("MANUAL_ONLY"), len(WAVE37_MANUAL))
        self.assertNotIn("UNREGISTERED", statuses)
        self.assertNotIn("MISSING", statuses)
        self.assertEqual(json.loads(self.proc.stdout)["gap_count"],
                         len(WAVE37_MANUAL))

    def test_w39_cine_callers_suite_registered_and_ci_covered(self):
        """The wave-32 cine-metadata callers suite is invoked directly by
        ci.yml's Synthetic Python suites step (w39-caller-ci wiring), so the
        curated manual entry is superseded: REGISTERED via the synthetic
        ci-direct target, CI-covered, fallback command withheld. Re-pin
        deliberately if the CI wiring changes."""
        rel = W39_REGISTERED[0]
        tool = load_tool_module()
        self.assertIn(rel, tool.KNOWN_MANUAL_TESTS,
                      "registration supersedes a curated entry; the curated "
                      "path must still exist in the tool's table")
        row = self.rows[rel]
        self.assertEqual(row["status"], "REGISTERED", rel)
        self.assertEqual(row["targets"], ["ci-direct"],
                         "%s: expected the synthetic ci-direct registration"
                         % rel)
        self.assertTrue(row["ci_covered"],
                        "%s: the direct ci.yml invocation is the coverage" % rel)
        self.assertNotIn("command", row,
                         "%s: fallback must be withheld while registered" % rel)
        self.assertNotIn("command_note", row, rel)

    def test_wave40_curated_entries_registered_via_their_lanes(self):
        """The two wave-40 curated entries (wave-38 cooperative-exit gate and
        cine surface owner suite) stay REGISTERED via their landed make
        lanes, CI-covered, with the curated fallback commands withheld while
        registered."""
        for rel, lanes in W40_LANES.items():
            row = self.rows[rel]
            self.assertEqual(row["status"], "REGISTERED", rel)
            self.assertEqual(set(row["targets"]), lanes,
                             "%s: lane set drifted from the pinned wave-40 "
                             "lanes" % rel)
            self.assertTrue(row["ci_covered"],
                            "%s: census pins ci=yes; if the CI wiring "
                            "changed, re-pin deliberately" % rel)
            self.assertNotIn("command", row,
                             "%s: fallback must be withheld while registered"
                             % rel)

    def test_frame_lane_fixtures_pinned_to_their_lanes(self):
        proc = subprocess.run(
            [sys.executable, "tools/check_test_registration.py",
             *FRAME_LANES, "--json"],
            cwd=REPO, capture_output=True, text=True, check=False)
        rows = rows_of(proc)
        for rel, lanes in FRAME_LANES.items():
            row = rows[rel]
            self.assertEqual(row["status"], "REGISTERED", rel)
            self.assertEqual(set(row["targets"]), lanes,
                             "%s: lane set drifted from the pinned wave-36 "
                             "frame lanes" % rel)
            self.assertTrue(row["ci_covered"],
                            "%s: census pinned ci=yes (w38-frame-ci wiring); "
                            "if the CI step changed, re-pin this census "
                            "deliberately" % rel)


class SyntheticDrift(unittest.TestCase):
    """Missing target / wrong link set, on existing checker semantics only."""

    def setUp(self):
        self.fixtures = []

    def tearDown(self):
        for fix in self.fixtures:
            fix.dispose()

    def make_fixture(self):
        fix = FixtureTree()
        self.fixtures.append(fix)
        return fix

    def test_linked_candidate_is_registered_via_its_lane(self):
        fix = self.make_fixture()
        before = fix.digest("Makefile")
        proc = fix.run(CANDIDATE_REL, "--json")
        row = rows_of(proc)[CANDIDATE_REL]
        self.assertEqual(proc.returncode, 0)
        self.assertEqual(row["status"], "REGISTERED")
        self.assertEqual(row["targets"], ["test-linked-lane"])
        self.assertEqual(fix.digest("Makefile"), before)  # read-only proof

    def test_missing_lane_target_flips_to_unregistered_gap(self):
        """Deleting the phony lane (artifact rule left behind) must report a
        gap: an $(VAR)-form artifact rule registers nothing by itself."""
        fix = self.make_fixture()
        proc = fix.run(CANDIDATE_REL, "--json")
        self.assertEqual(rows_of(proc)[CANDIDATE_REL]["status"], "REGISTERED")
        fix.write("Makefile", "\n".join(
            line for line in MAKEFILE.splitlines()
            if not line.startswith("test-linked-lane")) + "\n")
        proc = fix.run(CANDIDATE_REL, "--json")
        row = rows_of(proc)[CANDIDATE_REL]
        self.assertEqual(proc.returncode, 2)
        self.assertEqual(row["status"], "UNREGISTERED")
        self.assertNotIn("command", row)  # never invents a runnable command

    def test_wrong_link_set_flips_to_unregistered_gap(self):
        """Dropping the candidate from the rule's link-set variable — lane
        kept, wrong links — must report a gap."""
        fix = self.make_fixture()
        proc = fix.run(CANDIDATE_REL, "--json")
        self.assertEqual(rows_of(proc)[CANDIDATE_REL]["status"], "REGISTERED")
        fix.write("Makefile", MAKEFILE.replace(
            "FRAME_TEST_SRC := tests/reg/linked_test.c platform/host/helper.c",
            "FRAME_TEST_SRC := platform/host/helper.c"))
        proc = fix.run(CANDIDATE_REL, "--json")
        row = rows_of(proc)[CANDIDATE_REL]
        self.assertEqual(proc.returncode, 2)
        self.assertEqual(row["status"], "UNREGISTERED")
        self.assertFalse(row["ci_covered"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
