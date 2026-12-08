"""Synthetic capture/compositing regressions; no game files required."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('run_drlg', Path(__file__).resolve().parents[1] / 'tools/recomp/run_drlg.py')
drlg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(drlg)


def room(values, x=0, y=0):
    return {'w': len(values), 'h': 1, 'x': x, 'y': y,
            'cells_le16': b''.join(n.to_bytes(2, 'little') for n in values).hex()}


class CompositeTests(unittest.TestCase):
    def test_overlap_or(self):
        cells, conflicts = drlg.composite([room([1, 2]), room([4], 1)], 0, 0, 3, 1)
        self.assertEqual(list(cells), [1, 6, 65535])
        self.assertEqual(conflicts, 1)

    def test_ffff_is_not_an_unseen_sentinel(self):
        for rows in ([room([65535]), room([1])], [room([1]), room([65535])]):
            self.assertEqual(list(drlg.composite(rows, 0, 0, 1, 1)[0]), [65535])

    def test_clipping_and_world_origin(self):
        self.assertEqual(list(drlg.composite([room([2, 3, 4], 9, 15)], 2, 3, 2, 1)[0]), [3, 4])

    def test_bad_payload(self):
        row = room([1]); row['w'] = 2
        with self.assertRaises(ValueError):
            drlg.composite([row], 0, 0, 2, 1)

    def test_empty_dimensions(self):
        with self.assertRaises(ValueError):
            drlg.composite([], 0, 0, 0, 1)

    def test_capture_completion(self):
        rows = [{'kind': k, 'level': 30} for k in ('level', 'room', 'collision', 'generated')]
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / 'capture'
            p.write_text(''.join('DRLG ' + json.dumps(r) + '\n' for r in rows))
            with self.assertRaises(ValueError):
                drlg.read_capture(p, [30])
            with p.open('a') as f:
                f.write('DRLG {"kind":"done","mode":"act"}\n')
            self.assertIn(30, drlg.read_capture(p, [30]))
            with self.assertRaises(ValueError):
                drlg.read_capture(p, [26])


class TraceTests(unittest.TestCase):
    def test_world_origin_overlap_and_room_order(self):
        metadata = dict(x=10, y=20, w=1, h=1, n_type=0,
                        n_preset_type=2, picked_file=0)
        other = dict(metadata, x=11)
        rows = {'collision': [room([1, 1], 50, 100), room([4], 51, 100)],
                'room': [other, metadata]}
        trace = drlg.mismatch_trace(rows, [metadata, other], 10, 20, 10,
                                    [(1, 5, 1), (2, 5, 1)])
        self.assertEqual(trace['world_subtile'], [51, 100])
        self.assertEqual(trace['mismatch_bounds_inclusive'], [1, 0, 2, 0])
        self.assertEqual(trace['xor'], 4)
        self.assertEqual([c['value'] for c in trace['native_contributors']], [1, 4])
        self.assertEqual(trace['native_contributors'][0]['payload_byte_offset'], 2)
        self.assertEqual(trace['native_covering_rooms'], [metadata])
        self.assertEqual(trace['oracle_covering_rooms'], [metadata])
        self.assertEqual(trace['preset_alignment']['status'], 'unresolved')

    def test_boundary_is_half_open_and_uncovered_is_explicit(self):
        metadata = dict(x=0, y=0, w=1, h=1, n_type=0,
                        n_preset_type=2, picked_file=0)
        rows = {'collision': [room([1] * 5)], 'room': [metadata]}
        trace = drlg.mismatch_trace(rows, [metadata], 0, 0, 10, [(5, 65535, 1)])
        self.assertEqual(trace['native_contributors'], [])
        self.assertEqual(trace['native_covering_rooms'], [])
        self.assertEqual(trace['oracle_covering_rooms'], [])

    def test_matching_capture_has_no_witness(self):
        self.assertIsNone(drlg.mismatch_trace({}, [], 0, 0, 10, []))


if __name__ == '__main__':
    unittest.main()
