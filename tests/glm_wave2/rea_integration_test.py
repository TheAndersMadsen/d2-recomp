#!/usr/bin/env python3
"""Thin self-test for the REA integration scout lane (wave 44, bench #30).

REA (github.com/morluto/rea, MIT; npm `rea-agents`) is vendored UNTRACKED at
build/ext/rea — third-party code, never committed. This test checks only:

  1. The vendored clone exists and its identity files parse (README, MIT
     LICENSE, package.json name/version) — SKIPs when the clone is absent.
  2. The lane's probe evidence under build/glm2-rea-integration/out/ parses
     as JSON and matches the documented shapes (as-shipped provider
     rejection carrying an architecture check; post-patch doctor
     scope_checks) — SKIPs per artifact when absent.
  3. The one-line host-allowlist patch recipe is reproducible against the
     installed dist file when both backup and patched file are present
     (patched must contain the arm64 linux admission; backup must not).

SKIP-not-fail everywhere: the fleet must stay green on hosts without the
clone or after evidence pruning (hashes in docs are the provenance).

Run:  python3 tests/glm_wave2/rea_integration_test.py
"""
from __future__ import annotations

import json
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
REA_CLONE = ROOT / "build" / "ext" / "rea"
LANE = ROOT / "build" / "glm2-rea-integration"
OUT = LANE / "out"
DIST = (LANE / "npm-prefix" / "node_modules" / "rea-agents" / "dist" /
        "ghidra" / "GhidraInstallation.js")


class TestVendoredClone(unittest.TestCase):
    def setUp(self):
        if not REA_CLONE.is_dir():
            self.skipTest("vendored REA clone absent (build/ext/rea)")

    def test_identity_files_parse(self):
        readme = (REA_CLONE / "README.md").read_text(encoding="utf-8")
        self.assertIn("Reverse Engineer Anything", readme)
        license_text = (REA_CLONE / "LICENSE").read_text(encoding="utf-8")
        self.assertIn("MIT", license_text)
        pkg = json.loads(
            (REA_CLONE / "package.json").read_text(encoding="utf-8"))
        self.assertEqual(pkg.get("name"), "rea-agents")
        self.assertIsInstance(pkg.get("version"), str)

    def test_ghidra_provider_source_present(self):
        src = REA_CLONE / "src" / "ghidra" / "GhidraInstallation.ts"
        self.assertTrue(src.is_file(), "provider installation check missing")
        text = src.read_text(encoding="utf-8")
        # The upstream support boundary that blocks linux/arm64 hosts.
        self.assertIn("Use x64 on Linux or Windows", text)


class TestProbeEvidence(unittest.TestCase):
    def test_ashipped_rejection_parses(self):
        path = OUT / "probe_ashipped_analyze.json"
        if not path.is_file():
            self.skipTest("as-shipped probe artifact absent")
        data = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(data.get("code"), "provider_unavailable")
        rejections = data["details"]["rejections"]
        ghidra = next(r for r in rejections
                      if r["provider_id"] == "ghidra")
        self.assertEqual(ghidra["code"], "unsupported_host")
        checks = {c["name"]: c for c in ghidra["diagnostics"]["checks"]}
        self.assertFalse(checks["architecture"]["ok"])
        self.assertEqual(checks["architecture"]["detail"], "arm64")

    def test_doctor_shapes_parse(self):
        for name in ("doctor_ashipped.json", "doctor_patched.json"):
            path = OUT / name
            if not path.is_file():
                continue
            data = json.loads(path.read_text(encoding="utf-8"))
            self.assertIsInstance(data.get("healthy"), bool)
            for check in data["scope_checks"]:
                self.assertIn("name", check)
                self.assertIn("ok", check)
        if not (OUT / "doctor_patched.json").is_file():
            self.skipTest("patched doctor artifact absent")
        patched = json.loads(
            (OUT / "doctor_patched.json").read_text(encoding="utf-8"))
        self.assertTrue(patched["healthy"],
                        "post-patch doctor must report healthy")
        by_name = {c["name"]: c for c in patched["scope_checks"]}
        self.assertTrue(by_name["ghidra-architecture"]["ok"])

    def test_probe_timing_recorded(self):
        path = OUT / "probe_analyze.timing"
        if not path.is_file():
            self.skipTest("probe timing artifact absent")
        text = path.read_text(encoding="utf-8").strip()
        self.assertRegex(text, r"rc=\d+ wall=\d+s")


class TestAllowlistPatchRecipe(unittest.TestCase):
    def test_patch_present_when_dist_exists(self):
        if not DIST.is_file():
            self.skipTest("local prefix dist absent (npm install not run)")
        backup = DIST.with_suffix(".js.fleet-arm64-backup")
        if not backup.is_file():
            self.skipTest("patch backup absent")
        patched = DIST.read_text(encoding="utf-8")
        original = backup.read_text(encoding="utf-8")
        self.assertNotIn('platform === "linux" && architecture === "arm64"',
                         original)
        self.assertIn('platform === "linux" && architecture === "arm64"',
                      patched)


if __name__ == "__main__":
    unittest.main()
