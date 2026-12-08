#!/usr/bin/env python3
"""Inventory evidence controls, using real subprocesses and a frozen core.

Run from an isolated repository with committed runtime dependencies. Optional
D2R_CONTROL_AUDITOR selects an older exact tool AND its matching C harness.
The four loss controls retain the authentic global/per-lane completion rows.
"""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[4]
SOURCE = Path(os.environ.get('D2R_CONTROL_AUDITOR', ROOT / 'tools/recomp/test_adapter_contracts.py'))
spec = importlib.util.spec_from_file_location('inventory_auditor', SOURCE)
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)
a.ROOT = ROOT
a.FIXTURES = SOURCE.parents[2] / 'tests/claude_wave4/adapter_acceptance_fixtures'
a.HARNESS_C = a.FIXTURES / 'harness/acceptance_harness.c'
CORE = [ROOT / 'runtime/src' / n for n in a.CORE_SOURCES]
BOOT = ROOT / 'runtime/src/kernel32_boot_adapters.c'
DECLARED = Path(__file__).with_name('declared.c')


class InventoryEvidence(unittest.TestCase):
    def audit(self, label, sources=None, *, catalogue=None):
        return a.audit(sources or [BOOT], a.OUT_ROOT / label,
                       runtime_sources=CORE, catalogue=catalogue,
                       with_coverage=False)

    def damage(self, label, mutate):
        original = a.Harness.run
        def changed(h, mode, *args, **kwargs):
            rc, rows, err = original(h, mode, *args, **kwargs)
            if mode == 'inventory':
                rows = mutate(rows)
            return rc, rows, err
        with patch.object(a.Harness, 'run', changed):
            report = self.audit(label)
        self.assertEqual(report['lanes']['kernel32_boot']['status'], 'FAIL', report)
        self.assertIn('HARNESS_PROTOCOL', a.codes(report['findings']))
        self.assertEqual(report['summary']['lanes_pending'], 11)
        # These modes still execute their real subprocesses after inventory loss.
        self.assertEqual(len(report['registrations']), 14)
        self.assertEqual(len(report['probe']), 14)
        self.assertEqual(report['isolation'][0], 'OK')

    def test_drop_all_declarations(self):
        self.damage('drop_all', lambda rs: [r for r in rs if r[0] != 'DECL'])

    def test_drop_one_declaration(self):
        self.damage('drop_one', lambda rs: rs[1:])

    def test_duplicate_declaration(self):
        self.damage('duplicate', lambda rs: rs[:1] + rs)

    def test_unexpected_owner(self):
        self.damage('owner', lambda rs: [[r[0], 'misc', *r[2:]] if r[0] == 'DECL' else r for r in rs])

    def test_complete_boot_inventory(self):
        report = self.audit('valid_boot')
        self.assertEqual(len(report['lanes']), 12)
        self.assertEqual(report['lanes']['kernel32_boot']['status'], 'PASS')
        self.assertEqual(report['summary']['lanes_pending'], 11)
        self.assertEqual(len(report['registrations']), 14)
        self.assertEqual(report['inventory']['declared'], 14)
        self.assertEqual(len(report['probe']), 14)
        self.assertTrue(all(p[0] == 'OK' for p in report['probe']))
        self.assertFalse(a.codes(report['findings']))

    def test_complete_multilane_inventory(self):
        report = self.audit('multi', [BOOT, DECLARED])
        self.assertEqual(report['inventory']['lanes'], ['kernel32_boot', 'kernel32_files'])
        self.assertEqual(report['inventory']['declared'], 16)
        self.assertEqual(report['summary']['lanes_pass'], 2)
        self.assertFalse(a.codes(report['findings']))

    def test_complete_inventory_disagreement_remains_warning(self):
        with patch.dict(os.environ, {'D2R_INVENTORY_COUNT': '1'}):
            report = self.audit('disagreement', [DECLARED])
        self.assertEqual(report['inventory']['declared'], 1)
        self.assertEqual(report['lanes']['kernel32_files']['status'], 'PASS')
        self.assertFalse(a.codes(report['findings']))
        self.assertIn('REGISTERED_NOT_DECLARED', {f['code'] for f in report['findings']})

    def test_complete_zero_inventory_remains_warning(self):
        with patch.dict(os.environ, {'D2R_INVENTORY_COUNT': '0'}):
            report = self.audit('zero', [BOOT, DECLARED])
        self.assertEqual(report['inventory']['declared'], 14)
        self.assertEqual(report['summary']['lanes_pass'], 2)
        self.assertFalse(a.codes(report['findings']))
        self.assertIn('INVENTORY_EMPTY', {f['code'] for f in report['findings']})

    def test_completion_matrix_and_count(self):
        mutations = {
            'missing': lambda rs: [r for r in rs if r[0] != 'INVENTORY_LANE'],
            'duplicate': lambda rs: [v for r in rs for v in ([r, r] if r[0] == 'INVENTORY_LANE' else [r])],
            'owner': lambda rs: [[r[0], 'misc', r[2]] if r[0] == 'INVENTORY_LANE' else r for r in rs],
            'negative': lambda rs: [r[:2] + ['-1'] if r[0] == 'INVENTORY_LANE' else r for r in rs],
            'count': lambda rs: [r[:2] + ['13'] if r[0] == 'INVENTORY_LANE' else r for r in rs],
            'malformed': lambda rs: [r[:2] + ['nan'] if r[0] == 'INVENTORY_LANE' else r for r in rs],
            'truncated': lambda rs: [r[:2] if r[0] == 'INVENTORY_LANE' else r for r in rs],
            'global_version': lambda rs: rs[:-1] + [['DONE', 'inventory', '999']],
        }
        for label, mutate in mutations.items():
            with self.subTest(label=label):
                self.damage('matrix_' + label, mutate)

    def test_duplicate_even_with_reconciled_count(self):
        def duplicate(rs):
            rows = rs[:1] + rs
            return [r[:2] + ['15'] if r[0] == 'INVENTORY_LANE' else r for r in rows]
        self.damage('reconciled_duplicate', duplicate)

    def test_missing_zero_lane_completion(self):
        original = a.Harness.run
        def changed(h, mode, *args, **kwargs):
            rc, rows, err = original(h, mode, *args, **kwargs)
            if mode == 'inventory':
                rows = [r for r in rows if not (r[0] == 'INVENTORY_LANE' and r[1] == 'kernel32_files')]
            return rc, rows, err
        with patch.dict(os.environ, {'D2R_INVENTORY_COUNT': '0'}), patch.object(a.Harness, 'run', changed):
            report = self.audit('missing_zero', [BOOT, DECLARED])
        self.assertIn('HARNESS_PROTOCOL', a.codes(report['findings']))
        self.assertEqual(report['summary']['lanes_fail'], 2)

    def test_unknown_abi_still_refused(self):
        report = self.audit('unknown', [a.FIXTURES / 'bad_unknown_conv'],
                            catalogue=a._catalogue_with_unknown_dsound1())
        defects = {(f['code'], f['subject']) for f in report['findings'] if f['severity'] == 'defect'}
        self.assertEqual(defects, {('UNBINDABLE_UNKNOWN_CONV', 'DSOUND.dll!#1'),
                                  ('PROBE_TRAP', 'DSOUND.dll!#1')})
        self.assertIn(['OK', 'WS2_32.dll', '#9'], [p[:3] for p in report['probe']])

    def test_partial_strict_pending(self):
        out = a.OUT_ROOT / 'strict'
        with patch.object(a, 'default_runtime_sources', lambda: CORE), contextlib.redirect_stdout(io.StringIO()):
            rc = a.main(['audit', '--strict-pending', '--source-root', str(BOOT), '--outdir', str(out)])
        report = json.loads((out / 'report.json').read_text())
        self.assertEqual(rc, 1)
        self.assertEqual(report['summary']['lanes_pending'], 11)
        self.assertEqual(report['lanes']['kernel32_boot']['status'], 'PASS')


if __name__ == '__main__':
    unittest.main(verbosity=2)
