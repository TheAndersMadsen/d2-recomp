"""Authored counter fixtures: no private game or runtime required."""
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

MODULE = Path(__file__).resolve().parents[2] / 'tools/recomp/profile_boot_report.py'
spec = importlib.util.spec_from_file_location('profile_boot_report', MODULE)
profile = importlib.util.module_from_spec(spec)
spec.loader.exec_module(profile)


def run(counts=None, total='10', last=None):
    return {'status': 'blocked', 'rc': 4, 'timeout_s': 65, 'parsed': {
        'counts': counts if counts is not None else {'TEST!Clock': 7, 'GDI32!StretchBlt': 3},
        'stats': {} if total is None else {'import_calls': total},
        'last': last or [], 'blocker': {'kind': 'timeout'},
        'input': ['INPUT-STATS steps=2 executed=1']}}


def call(seq, name='TEST!Clock', address='001234AB'):
    return {'seq': seq, 'import': name,
            'line': f'{seq} {name} ret={address} args= ret_eax=00000001'}


class ProfileTest(unittest.TestCase):
    def test_exact_accounting_and_no_rates(self):
        result = profile.profile_run(run())
        self.assertTrue(result['counts_match_total'])
        self.assertEqual(result['unaccounted_calls'], 0)
        self.assertEqual(result['ranked_counts'][0]['share_of_recorded_counts'], .7)
        self.assertEqual(result['presentation']['stretchblt_calls'], 3)
        self.assertEqual(result['input_steps'], {'steps': 2, 'executed': 1})
        self.assertFalse(any(key in result for key in ('fps', 'calls_per_frame', 'cpu_time')))

    def test_missing_denominator_and_zero(self):
        result = profile.profile_run(run({}, None))
        self.assertIsNone(result['counts_match_total'])
        self.assertIsNone(result['presentation']['stretchblt_calls'])
        self.assertTrue(result['warnings'])
        result = profile.profile_run(run({'TEST!Clock': 0}, '0'))
        self.assertTrue(result['counts_match_total'])
        self.assertIsNone(result['ranked_counts'][0]['share_of_recorded_counts'])

    def test_partial_and_overcount_are_not_normalized_away(self):
        for total, delta in [('12', 2), ('9', -1)]:
            result = profile.profile_run(run(total=total))
            self.assertEqual(result['unaccounted_calls'], delta)
            self.assertFalse(result['counts_match_total'])
            self.assertTrue(result['warnings'])

    def test_tail_sites_are_separate_and_gaps_visible(self):
        result = profile.profile_run(run(last=[call(6), call(8), call(9, 'TEST!Other')]))
        self.assertFalse(result['tail']['contiguous'])
        self.assertEqual(result['tail']['sites'][0]['retained_calls'], 2)
        self.assertEqual(result['tail']['sites'][0]['return_address'], '001234ab')
        self.assertEqual(result['ranked_counts'][0]['calls'], 7)

    def test_bad_tail_and_duplicate(self):
        result = profile.profile_run(run(last=[{'line': 'bad'}, call(11)]))
        self.assertEqual(result['tail']['malformed_records'], 1)
        self.assertEqual(len(result['warnings']), 2)
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            profile.profile_run(run(last=[call(1), call(1)]))

    def test_invalid_counts(self):
        for bad in (-1, True, 2.5, 'oops'):
            with self.assertRaises(ValueError):
                profile.profile_run(run({'TEST!Clock': bad}))

    def test_readonly_multirun_hash_and_no_path_following(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'report.json'
            fixture = {'runs': [run(), run({}, '0')]}
            fixture['runs'][0]['trace'] = '/definitely/not/a/report/dependency'
            raw = json.dumps(fixture).encode()
            path.write_bytes(raw)
            result = profile.profile_report(path)
            self.assertEqual(len(result['runs']), 2)
            self.assertEqual(result['report_sha256'], profile.hashlib.sha256(raw).hexdigest())
            self.assertEqual(path.read_bytes(), raw)
            self.assertEqual(list(Path(tmp).iterdir()), [path])
            with patch.object(profile, 'MAX_REPORT_BYTES', len(raw) - 1):
                with self.assertRaisesRegex(ValueError, 'byte limit'):
                    profile.profile_report(path)

    def test_cli_error_and_schema(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'bad.json'
            for content in ('{', '{}', '{"runs": []}', '{"runs": [null]}'):
                path.write_text(content)
                with contextlib.redirect_stderr(io.StringIO()):
                    self.assertEqual(profile.main([str(path)]), 2)


if __name__ == '__main__':
    unittest.main()
