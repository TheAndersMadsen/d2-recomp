#!/usr/bin/env python3
"""Small, stdlib-only guards for indirect-entry context cache identity."""
import os
from pathlib import Path
import tempfile
import unittest

import context


class ContextCacheTests(unittest.TestCase):
    def setUp(self):
        parent = Path(__file__).resolve().parents[3] / "build/test-context"
        parent.mkdir(parents=True, exist_ok=True)
        tmp = tempfile.TemporaryDirectory(dir=parent)
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.lifter = self.root / "lifter.py"
        self.lifter.write_text("# synthetic lifter\n")
        self.export = self.root / "export.jsonl"
        self.export.write_text('{"alt_seeds": [4096]}\n')
        self.supplement = self.root / "supplement.jsonl"
        self.supplement.write_text('{"alt_seeds": [8192]}\n')

    def key(self):
        return context.key(str(self.lifter), str(self.export),
                           [str(self.supplement)])

    def test_unchanged_inputs_reuse_key(self):
        self.assertEqual(self.key(), self.key())

    def test_restored_mtime_edit_invalidates_export_and_supplement(self):
        for path in (self.export, self.supplement):
            with self.subTest(path=path.name):
                before, st = self.key(), path.stat()
                path.write_text(path.read_text().replace("4096", "4097").replace("8192", "8193"))
                os.utime(path, ns=(st.st_atime_ns, st.st_mtime_ns))
                self.assertEqual(path.stat().st_size, st.st_size)
                self.assertEqual(path.stat().st_mtime_ns, st.st_mtime_ns)
                self.assertNotEqual(before, self.key())

    def test_same_size_replacement_invalidates_export_and_supplement(self):
        for path in (self.export, self.supplement):
            with self.subTest(path=path.name):
                before, st = self.key(), path.stat()
                replacement = self.root / "replacement"
                replacement.write_text(path.read_text().replace("4096", "4097").replace("8192", "8193"))
                os.utime(replacement, ns=(st.st_atime_ns, st.st_mtime_ns))
                replacement.replace(path)
                self.assertNotEqual(before, self.key())


if __name__ == "__main__":
    unittest.main()
