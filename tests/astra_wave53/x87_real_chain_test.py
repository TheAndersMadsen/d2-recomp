#!/usr/bin/env python3
"""Authored, read-only evidence checks for a private three-body x87 lift.

No game bytes or generated implementation are embedded. Supply the private
run directory; this test never substitutes callee returns or relaxes comparison.
"""
import copy
import hashlib
import json
from pathlib import Path
import sys
import struct
from types import SimpleNamespace
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/recomp/difftest'))
import compare


def read_result(path):
    data = json.loads(path.read_text())
    data['dirty'] = {int(k): v for k, v in data['dirty'].items()}
    return SimpleNamespace(**data)


class RealChainEvidenceTest(unittest.TestCase):
    def test_inputs_unchanged(self):
        before = json.loads((EVIDENCE / 'before.json').read_text())
        self.assertEqual(before, json.loads((EVIDENCE / 'after.json').read_text()))
        for name, digest in before.items():
            self.assertEqual(hashlib.sha256((ROOT / name).read_bytes()).hexdigest(), digest, name)

    def test_all_eight_full_state_comparisons(self):
        summary = json.loads((EVIDENCE / 'summary.json').read_text())
        self.assertNotIn('exception', summary)
        self.assertTrue(summary['inputs_stable'])
        self.assertEqual(summary['oracle_w50_objects_equal'], 4)
        self.assertEqual(summary['oracle_final_tags'], '0xffff')
        self.assertEqual(summary['oracle_stack_fault_bits'], 0)
        for compiler in ('gcc', 'clang'):
            row = summary['compilers'][compiler]
            self.assertTrue(row['compiled'])
            self.assertEqual(row['run_error'], '')
            self.assertEqual(len(row['cases']), 4)
            for case in row['cases']:
                number = case['case']
                er = read_result(EVIDENCE / f'oracle-{number}.json')
                lr = read_result(EVIDENCE / compiler / f'lifted-{number}.json')
                self.assertEqual((er.status, lr.status), ('ok', 'ok'))
                self.assertEqual(compare.classify(er, lr), ('pass', ''))
                self.assertEqual(er.calls, [])  # no external stub calls
                self.assertEqual(lr.calls, [])
                for result in (er, lr):
                    self.assertEqual(sum(pc in (0x40b330, 0x40b350)
                                         for pc, _ in result.trace), 184)
                self.assertEqual(case['different_pairs'], 0)

    def test_objects_match_grounded_w50_fixtures(self):
        for number in range(1, 5):
            fixture = json.loads((ROOT / 'build/w50-x87-chain/original-5k_uwzrl' /
                                  f'case-{number}.json').read_text())
            initial = bytearray(b'\xa5' * 4096)
            struct.pack_into('<II', initial, 0, *fixture['summary']['xy'])
            struct.pack_into('<I', initial, 0x3c, 14)
            struct.pack_into('<I', initial, 0x34, 0)
            expected = bytearray(initial)
            for offset, size, value in fixture['stores']:
                # W50 enters via the wrapper; its flag store is outside this closure.
                if offset != 0x34:
                    expected[offset:offset + size] = (value & ((1 << (8 * size)) - 1)).to_bytes(size, 'little')
            for compiler in ('gcc', 'clang'):
                lr = read_result(EVIDENCE / compiler / f'lifted-{number}.json')
                actual = bytearray(initial)
                for address, value in lr.dirty.items():
                    if 0x2000000 <= address < 0x2001000:
                        actual[address - 0x2000000] = value
                self.assertEqual(actual, expected)
                self.assertEqual(struct.unpack_from('<I', actual, 0x28)[0], 77)

    def test_comparator_rejects_output_and_cleanup_corruption(self):
        er = read_result(EVIDENCE / 'oracle-1.json')
        lr = read_result(EVIDENCE / 'gcc/lifted-1.json')
        for kind in ('output', 'cleanup', 'missing_return'):
            bad = copy.deepcopy(lr)
            if kind == 'output':
                bad.dirty[0x200009c] ^= 1
            elif kind == 'cleanup':
                bad.regs['ESP'] -= 4
            else:
                bad.status = 'limit'
            self.assertEqual(compare.classify(er, bad)[0], 'fail', kind)

    def test_original_fail_preserved(self):
        path = ROOT / 'build/w45-difftest_recovery/run-m2y3ytu7/frozen-final/build/default/report.json'
        rows = json.loads(path.read_text())['functions']
        target = [r for r in rows if str(r.get('entry', r.get('addr'))) in
                  ('0x0067a140', '0x67a140', str(0x67a140))]
        self.assertEqual(len(target), 1)
        self.assertEqual(target[0]['verdict'], 'fail')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('usage: x87_real_chain_test.py build/w53-x87-real-lift/run-...')
    EVIDENCE = (ROOT / sys.argv.pop()).resolve()
    EVIDENCE.relative_to((ROOT / 'build/w53-x87-real-lift').resolve())
    unittest.main()
