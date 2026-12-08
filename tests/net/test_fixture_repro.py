"""Fixture reproducibility regression: synthetic generator vs frozen parser.

Pins the byte identity of tests/net/make_synthetic.py output and of its
dissection by tools/net/dissect.py (tests/net/fixture_manifest.json). All
traffic here is invented synthetic data with a synthetic identity Huffman
table: parser-fixture evidence only, not a game session and not game
Host/Join evidence. Pins are maintained by w15-protocol-fixtures; see
docs/fleet/PROTOCOL_FIXTURE_MANIFEST.md.
"""
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
GENERATOR = HERE / "make_synthetic.py"
PINS = json.loads((HERE / "fixture_manifest.json").read_text())
FIXTURE_FILES = ("synthetic.pcap", "synthetic.cs", "synthetic.sc",
                 "synthetic-lengths.json")

SPEC = importlib.util.spec_from_file_location("dissect", ROOT / "tools/net/dissect.py")
net = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(net)

DRIFT_HELP = ("fixture drifted from tests/net/fixture_manifest.json; if "
              "make_synthetic.py, tools/net/dissect.py or metadata/net/** "
              "changed intentionally, regenerate the pins (owner: "
              "w15-protocol-fixtures, docs/fleet/PROTOCOL_FIXTURE_MANIFEST.md)")


class FixtureReproTests(unittest.TestCase):
    def generate(self):
        temporary = tempfile.TemporaryDirectory(prefix="net-fixture-repro-")
        self.addCleanup(temporary.cleanup)
        out = Path(temporary.name)
        result = subprocess.run([sys.executable, str(GENERATOR), str(out)],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        for name in FIXTURE_FILES:
            self.assertTrue((out / name).is_file(), f"missing {name}")
        return out

    def sha256(self, data):
        return hashlib.sha256(data).hexdigest()

    def dissect(self, out):
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            status = net.main([str(out / "synthetic.pcap"), "--format", "pcap",
                               "--code-lengths",
                               str(out / "synthetic-lengths.json")])
        return status, stdout.getvalue(), stderr.getvalue()

    def test_generation_is_byte_identical_across_runs(self):
        first, second = self.generate(), self.generate()
        for name in FIXTURE_FILES:
            self.assertEqual((first / name).read_bytes(), (second / name).read_bytes(),
                             f"{name} differs between two independent generations")

    def test_fixture_files_match_frozen_pins(self):
        out = self.generate()
        for name, expected in PINS["files"].items():
            self.assertEqual(self.sha256((out / name).read_bytes()), expected,
                             f"{name}: {DRIFT_HELP}")

    def test_dissection_is_reproducible_and_pinned(self):
        first, second = self.generate(), self.generate()
        status_a, out_a, err_a = self.dissect(first)
        status_b, out_b, err_b = self.dissect(second)
        self.assertEqual((status_a, err_a), (0, ""))
        self.assertEqual((status_b, err_b), (0, ""))
        self.assertEqual(out_a, out_b,
                         "dissection of two identical fixtures differs")
        records = [json.loads(line) for line in out_a.splitlines()]
        self.assertEqual(len(records), PINS["dissection"]["records"])
        summary = [[record.get(key) for key in
                    ("direction", "kind", "opcode", "size", "decoded",
                     "game_version")] for record in records]
        self.assertEqual(summary, PINS["dissection"]["summary"])
        self.assertEqual(self.sha256(out_a.encode()),
                         PINS["dissection"]["jsonl_sha256"],
                         f"dissection JSONL: {DRIFT_HELP}")


if __name__ == "__main__":
    unittest.main()
