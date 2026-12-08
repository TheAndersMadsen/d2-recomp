#!/usr/bin/env python3
"""Synthetic seed provenance: no game assets, compiler, or guest execution.

Run: python3 -B tests/astra_waypoint_state/boot_state_provenance_test.py
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/recomp"))
import run_boot as rb


class StateProvenanceTest(unittest.TestCase):
    def setUp(self):
        base = ROOT / "build/save-state-check"
        base.mkdir(parents=True, exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(prefix="provenance-", dir=base)
        self.addCleanup(self.temp.cleanup)
        self.work = Path(self.temp.name)
        self.state = self.work / "state"
        self.files = self.state / "files"
        self.files.mkdir(parents=True)
        self.payloads = {
            "Diablo II/Save/Authored.d2s": b"authored seed\x00\xff",
            "Diablo II/Save/Authored.map": bytes(range(24)),
            "empty.bin": b"",
        }
        for name, data in self.payloads.items():
            p = self.files / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(data)
        self.expected = {
            name: {"size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
            for name, data in self.payloads.items()
        }

    def test_copied_inputs_stay_recorded_after_state_save(self):
        sandbox = self.work / "sandbox"
        sandbox.mkdir()
        (self.files / "skip-link").symlink_to(self.files / "empty.bin")
        installed = rb.install_data(sandbox, None, state=self.state)
        self.assertEqual(installed["state_files"], sorted(self.payloads))
        self.assertEqual(installed["state_files_before"], self.expected)
        for name in self.payloads:
            (sandbox / name).write_bytes(b"guest output")
        saved = rb.save_state(sandbox, self.state, installed, self.work / "absent-log")
        self.assertEqual(saved["files"], sorted(self.payloads))
        for name in self.payloads:
            self.assertEqual((self.files / name).read_bytes(), b"guest output")
        self.assertEqual(installed["state_files_before"], self.expected)

    def test_run_report_captures_before_mock_execution(self):
        sandbox = self.work / "sandbox"
        out = self.work / "out"
        out.mkdir()
        changed = "Diablo II/Save/Authored.d2s"

        def fake_guest(cmd, **kwargs):
            # install_data has run; emulate a guest rewrite before save_state.
            self.assertEqual((sandbox / changed).read_bytes(), self.payloads[changed])
            (sandbox / changed).write_bytes(b"rewritten synthetic output")
            return subprocess.CompletedProcess(cmd, 4, stdout="", stderr="")

        with patch.object(rb.subprocess, "run", side_effect=fake_guest) as run:
            report = rb.run_plan(
                self.work / "unused-probe", self.work / "unused-image", "entry",
                0x400000, [], "", sandbox, 1, out, False, None, state=self.state)
        run.assert_called_once()
        self.assertEqual(report["install"]["state_files_before"], self.expected)
        self.assertEqual(report["install"]["state_files"], sorted(self.payloads))
        self.assertEqual((self.files / changed).read_bytes(), b"rewritten synthetic output")
        self.assertNotEqual(hashlib.sha256((self.files / changed).read_bytes()).hexdigest(),
                            report["install"]["state_files_before"][changed]["sha256"])
        # The additive field survives the report's normal JSON representation.
        self.assertEqual(json.loads(json.dumps(report))["install"]["state_files_before"],
                         self.expected)

    def test_no_state_and_missing_state_have_empty_manifest(self):
        for state in (None, self.work / "missing"):
            with self.subTest(state=state):
                installed = rb.install_data(self.work / "unused-sandbox", None, state=state)
                self.assertEqual(installed["state_files"], [])
                self.assertEqual(installed["state_files_before"], {})


if __name__ == "__main__":
    unittest.main(verbosity=2)
