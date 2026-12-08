"""Synthetic fixture-classification regressions; no proprietary fixtures."""
import importlib.util
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / 'tools/portability'
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))


def _load(name):
    spec = importlib.util.spec_from_file_location(name, TOOLS / f'{name}.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


check = _load('check')


def deny(*packages):
    return False


class FixtureStatusTest(unittest.TestCase):
    def test_empty_root_reports_missing_fixtures(self):
        with __import__('tempfile').TemporaryDirectory() as folder:
            status = check.fixture_status(Path(folder), pkg_probe=deny)
            self.assertEqual(status['generated_samples'], 0)
            self.assertFalse(status['sdl3'])
            self.assertFalse(status['ffmpeg'])
            self.assertFalse(status['abi_handoff'])

    def test_present_fixtures_are_counted(self):
        with __import__('tempfile').TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'build/game/src').mkdir(parents=True)
            for n in range(5):
                (root / f'build/game/src/game_{n:03}.c').touch()
            handoff = root / check.ABI_HANDOFF
            handoff.parent.mkdir(parents=True)
            handoff.write_text('{}\n')
            status = check.fixture_status(root, pkg_probe=lambda *p: True)
            self.assertEqual(status['generated_samples'], 5)
            self.assertTrue(status['sdl3'])
            self.assertTrue(status['ffmpeg'])
            self.assertTrue(status['abi_handoff'])

    def test_line_classifies_missing_samples_as_missing(self):
        status = dict(generated_samples=0, sdl3=True, ffmpeg=False, abi_handoff=True)
        line = check.fixture_line(status, requested_samples=3)
        self.assertIn('generated-samples:MISSING', line)
        self.assertIn('sdl3:ok', line)
        self.assertIn('ffmpeg:MISSING', line)
        self.assertIn('abi_handoff:ok', line)

    def test_line_reports_counts_when_samples_covered(self):
        status = dict(generated_samples=69, sdl3=True, ffmpeg=True, abi_handoff=True)
        self.assertIn('generated-samples:69', check.fixture_line(status, requested_samples=3))
        # A samples=0 native-only rerun is complete by request, not missing.
        self.assertIn('generated-samples:69', check.fixture_line(status, requested_samples=0))


if __name__ == '__main__':
    unittest.main()
