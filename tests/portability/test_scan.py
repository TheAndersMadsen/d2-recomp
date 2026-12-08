"""Synthetic scanner regressions; no proprietary fixtures."""
import importlib.util
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('portability_scan', ROOT / 'tools/portability/scan.py')
scan = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scan)


class ScannerTest(unittest.TestCase):
    def test_comments_and_guest_exec_are_not_host_exec(self):
        text = '/* PROT_EXEC\n MAP_FIXED */\nint p = D2R_PROT_EXEC; // fork()\n'
        self.assertEqual(scan.scan_text(text, 'x.c'), [])

    def test_multiline_narrow_and_location(self):
        hits = scan.scan_text('/* comment */\nx = (uint32_t)\n (uintptr_t)p;\n', 'x.c')
        self.assertEqual([(h['rule'], h['line']) for h in hits], [('pointer-narrow', 2)])

    def test_host_execution_and_thread(self):
        hits = scan.scan_text('mmap(0, n, PROT_EXEC, MAP_FIXED, -1, 0);\npthread_create(&t, NULL, f, p);', 'x.c')
        self.assertEqual({h['rule'] for h in hits}, {'executable-memory', 'fixed-address', 'vm-reservation', 'native-thread-stack'})

    def test_python_emit_strings_survive(self):
        hits = scan.scan_text('# long double\nparts.append("long double x;")\n', 'emit.py')
        self.assertEqual([(h['rule'], h['line']) for h in hits], [('host-long-double', 2)])

    def test_no_source_text_in_report(self):
        with tempfile.TemporaryDirectory() as folder:
            p = Path(folder) / 'synthetic.c'
            p.write_text('system("PRIVATE-SOURCE-TEXT");\n')
            report = scan.report([p], Path(folder))
            self.assertNotIn('PRIVATE-SOURCE-TEXT', str(report))
            self.assertEqual(len(report['files'][0]['sha256']), 64)

    def test_strings_do_not_break_comment_lexing(self):
        hits = scan.scan_text('const char *x = "https://example.invalid";\nPROT_EXEC; /* fork(); */', 'x.c')
        self.assertEqual([h['rule'] for h in hits], ['executable-memory'])

    def test_sample_is_even_and_bounded(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'build/game/src').mkdir(parents=True)
            for n in range(5):
                (root / f'build/game/src/game_{n:03}.c').touch()
            self.assertEqual([p.stem for p in scan.generated_sample(root)], ['game_000', 'game_002', 'game_004'])
            self.assertEqual(scan.generated_sample(root, 0), [])

    def test_output_parents_accept_owner_dirs_only(self):
        self.assertTrue(scan.valid_output(scan.ROOT / 'build/w12-portability/run-x'))
        self.assertTrue(scan.valid_output(scan.ROOT / 'build/ios-portability/run-x'))
        self.assertFalse(scan.valid_output(scan.ROOT / 'build/elsewhere/run-x'))
        self.assertFalse(scan.valid_output(scan.ROOT / 'docs/w12-portability'))


if __name__ == '__main__':
    unittest.main()
