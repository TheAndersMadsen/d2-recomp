#!/usr/bin/env python3
"""Independent codec-entry regression, ensuring normal initialization is retained."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True  # Keep imported reference/tool caches out of shared paths.

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/xcheck"))
import abyss_stages  # noqa: E402


class Stages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        abyss_stages.BUILD.mkdir(parents=True, exist_ok=True)
        cls.out = Path(tempfile.mkdtemp(prefix="stage-synthetic-", dir=abyss_stages.BUILD))
        cls.binary = abyss_stages.build_stages(cls.out, os.environ.get("CC", "gcc"))

    def check(self, data, mask, size, field):
        path = self.out / (self.id().split(".")[-1] + ".bin")
        path.write_bytes(data)
        p = subprocess.run([str(self.binary), str(path), str(mask), str(size)],
                           capture_output=True, text=True, timeout=15)
        self.assertEqual(p.returncode, 0, p.stderr)
        result = json.loads(p.stdout)
        self.assertEqual(result[field], 1)
        self.assertEqual(result["bytes"], size)

    def test_pkware_tables_initialized(self):
        self.check(bytes.fromhex("00 04 82 24 25 8f 80 7f"), 8, 13, "pkware")

    def test_adpcm_mono(self):
        self.check(bytes([0, 3, 0, 0, 0, 0]), 0x40, 6, "adpcm")

    def test_adpcm_stereo(self):
        self.check(bytes([0, 3, 0, 0, 0, 0, 0, 0]), 0x80, 8, "adpcm")


if __name__ == "__main__":
    unittest.main(verbosity=2)
