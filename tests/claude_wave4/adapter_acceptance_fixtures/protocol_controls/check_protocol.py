#!/usr/bin/env python3
"""Source-free regression controls; can also be run against an old auditor.

D2R_CONTROL_AUDITOR selects the Python source; D2R_CONTROL_RUNTIME selects a
frozen repository's core sources (headers use this fixture's repository).
All output uses the auditor's
D2R_ADAPTER_ACCEPTANCE_OUT (inside the current repository build directory).
"""
import contextlib
import io
import json
import importlib.util
import os
from pathlib import Path
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[4]
SOURCE = Path(os.environ.get('D2R_CONTROL_AUDITOR', ROOT / 'tools/recomp/test_adapter_contracts.py'))
spec = importlib.util.spec_from_file_location('auditor_under_test', SOURCE)
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)
# Importing an old frozen source must not silently select the repaired C harness.
fixture_root = SOURCE.parents[2] / 'tests/claude_wave4/adapter_acceptance_fixtures'
a.ROOT = ROOT
runtime = Path(os.environ.get('D2R_CONTROL_RUNTIME', ROOT))
a.HARNESS_C = fixture_root / 'harness/acceptance_harness.c'
a.FIXTURES = fixture_root
core = [runtime / 'runtime/src' / name for name in a.CORE_SOURCES]
CONTROL = Path(__file__).resolve().parent


class CompletedEvidence(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.h = a.Harness(a.OUT_ROOT / 'controls_harness', a.CAT, a.find_cc(), core,
                          [CONTROL / 'replay.c'], a.discover([CONTROL / 'replay.c']))
        if not cls.h.build():
            raise RuntimeError(cls.h.build_log)
        cls.good = a.Harness(a.OUT_ROOT / 'controls_layout', a.CAT, a.find_cc(), core,
                             list((fixture_root / 'good').glob('*.c')),
                             a.discover([fixture_root / 'good']))
        if not cls.good.build():
            raise RuntimeError(cls.good.build_log)

    def check_mode(self, mode, expected):
        with patch.dict(os.environ, {'D2R_CONTROL_MODE': mode}):
            report = {}
            defects = a.codes(a.audit_harness(self.h, report))
        self.assertEqual(set(defects), set(expected), (mode, defects))
        return report

    def test_valid_replay_baseline(self):
        report = self.check_mode('stable', [])
        self.assertEqual(len(report['registrations']), 1)
        self.assertEqual(report['probe'][0][:3], ['OK', 'KERNEL32.dll', 'Sleep'])

    def test_successful_early_exit(self):
        self.check_mode('exit', ['HARNESS_PROTOCOL'])

    def test_successful_exit_during_replay(self):
        self.check_mode('exit_second', ['HARNESS_PROTOCOL'])

    def test_empty_second_pass(self):
        self.check_mode('empty_second', ['LANE_EMPTY', 'REG_UNSTABLE'])

    def test_same_count_different_body(self):
        self.check_mode('swap_body', ['REG_UNSTABLE'])

    def damage(self, mode, mutate, harness=None):
        h = harness or self.h
        run = h.run
        def changed(which, *args, **kwargs):
            rc, rows, err = run(which, *args, **kwargs)
            return rc, mutate(rows) if which == mode else rows, err
        with patch.object(h, 'run', changed):
            defects = a.codes(a.audit_harness(h, {}))
        self.assertIn('HARNESS_PROTOCOL', defects)

    def test_strict_cli_early_exit_all_twelve_lanes(self):
        out = a.OUT_ROOT / 'early_cli'
        with patch.object(a, 'default_runtime_sources', lambda: core), contextlib.redirect_stdout(io.StringIO()):
            rc = a.main(['audit', '--strict-pending', '--source-root', str(CONTROL / 'early'),
                         '--outdir', str(out)])
        report = json.loads((out / 'report.json').read_text())
        self.assertEqual(rc, 1)
        self.assertEqual(report['summary']['lanes_fail'], 12)
        self.assertEqual(report['summary']['lanes_pass'], 0)

    def test_valid_absent_modules_remain_pending_nonzero(self):
        out = a.OUT_ROOT / 'pending_cli'
        with patch.object(a, 'default_runtime_sources', lambda: core), contextlib.redirect_stdout(io.StringIO()):
            rc = a.main(['audit', '--strict-pending', '--source-root', str(CONTROL / 'replay.c'),
                         '--outdir', str(out)])
        report = json.loads((out / 'report.json').read_text())
        self.assertEqual(rc, 1)
        self.assertEqual(report['lanes']['misc']['status'], 'PASS')
        self.assertEqual(report['summary']['lanes_pending'], 11)

    def test_record_zero_rows(self):
        self.damage('record', lambda rows: [])

    def test_missing_registration_with_completion(self):
        self.damage('record', lambda rows: [r for r in rows if r[0] != 'REG'])

    def test_truncated_registration(self):
        self.damage('record', lambda rows: [r[:6] if r[0] == 'REG' else r for r in rows])

    def test_missing_lane_completion(self):
        self.damage('record', lambda rows: [r for r in rows if not (r[0] == 'LANE' and r[1] == '1')])

    def test_missing_probe(self):
        self.damage('probe', lambda rows: [r for r in rows if r[0] != 'PROBE'])

    def test_truncated_probe(self):
        self.damage('probe', lambda rows: [r[:3] if r[0] == 'PROBE' else r for r in rows])

    def test_duplicate_probe(self):
        self.damage('probe', lambda rows: [r for row in rows for r in ([row, row] if row[0] == 'PROBE' else [row])])

    def test_unknown_probe_status(self):
        self.damage('probe', lambda rows: [[r[0], 'MAYBE', *r[2:]] if r[0] == 'PROBE' else r for r in rows])

    def test_missing_concurrent(self):
        self.damage('probe', lambda rows: [r for r in rows if r[0] != 'CONCURRENT'])

    def test_wrong_concurrent_call_count(self):
        self.damage('probe', lambda rows: [r[:3] + ['0'] + r[4:] if r[0] == 'CONCURRENT' else r for r in rows])

    def test_missing_layout_result(self):
        self.damage('outcases', lambda rows: [r for r in rows if r[0] != 'CASE'], self.good)

    def test_missing_completion_marker(self):
        self.damage('probe', lambda rows: [r for r in rows if r[0] != 'DONE'])

    def test_replay_order_multiplicity_and_identity(self):
        first = [a.R('misc', 'KERNEL32.dll', 'Sleep', 1),
                 a.R('misc', 'KERNEL32.dll', 'GetCurrentThread', 0)]
        second = [dict(r, **{'pass': 1}) for r in first]
        self.assertNotIn('REG_UNSTABLE', a.codes(a.analyze_registrations(first + second, a.CAT)))
        for changed in [second[::-1], second + second[:1],
                        [dict(second[0], fn='other_body'), second[1]]]:
            with self.subTest(changed=changed):
                self.assertIn('REG_UNSTABLE', a.codes(a.analyze_registrations(first + changed, a.CAT)))


if __name__ == '__main__':
    unittest.main(verbosity=2)
