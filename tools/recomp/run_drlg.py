#!/usr/bin/env python3
"""Compare a bounded native DRLG capture with a local libd2 ABI-5 oracle.

This does not build or boot the game. Private captures/libraries stay ignored.
A cross-version observation is never reported as accepted game equivalence.
"""
import argparse
import array
import collections
import ctypes as C
import hashlib
import json
from pathlib import Path
import sys


class Room(C.Structure):
    _fields_ = [(k, C.c_int32) for k in
                ('x', 'y', 'w', 'h', 'n_type', 'n_preset_type', 'picked_file')]


def sha256(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def read_capture(path, levels):
    records = collections.defaultdict(lambda: collections.defaultdict(list))
    done = False
    with Path(path).open() as stream:
        for line in stream:
            if not line.startswith('DRLG '):
                continue
            row = json.loads(line[5:])
            if row.get('kind') == 'done' and row.get('mode') == 'act':
                done = True
            if row.get('level') in levels:
                records[row['level']][row['kind']].append(row)
    if not done:
        raise ValueError('capture has no completed act marker')
    for level in levels:
        rows = records[level]
        if len(rows['level']) != 1 or len(rows['generated']) != 1:
            raise ValueError(f'level {level}: missing or duplicate metadata/completion')
        if not rows['room'] or not rows['collision']:
            raise ValueError(f'level {level}: missing rooms/collision')
    return records


def composite(rows, ox, oy, width, height):
    """OR overlapping room cells; distinguish genuine FFFF from unseen cells."""
    if not 0 < width * height <= 4_000_000 or width <= 0 or height <= 0:
        raise ValueError('invalid grid dimensions')
    cells = array.array('H', [65535]) * (width * height)
    seen = bytearray(width * height)
    conflicts = set()
    for row in rows:
        w, h = row['w'], row['h']
        if w <= 0 or h <= 0 or w * h > 1_000_000:
            raise ValueError('invalid room dimensions')
        raw = array.array('H')
        raw.frombytes(bytes.fromhex(row['cells_le16']))
        if sys.byteorder != 'little':
            raw.byteswap()
        if len(raw) != w * h:
            raise ValueError('room cell count does not match dimensions')
        x, y = row['x'] - ox * 5, row['y'] - oy * 5
        for sy in range(max(0, -y), min(h, height - y)):
            for sx in range(max(0, -x), min(w, width - x)):
                dest = (y + sy) * width + x + sx
                value = raw[sy * w + sx]
                if seen[dest]:
                    if cells[dest] != value:
                        conflicts.add(dest)
                    cells[dest] |= value
                else:
                    cells[dest] = value
                    seen[dest] = 1
    return cells, len(conflicts)


def mismatch_trace(rows, oracle_rooms, ox, oy, width, diffs):
    """Locate the first residual in the original room records, without guessing IDs.

    Room/collision lists can have different orders. Join by coordinates only;
    retain every covering contributor, including overlaps and boundary cells.
    This traces a captured value, not the guest instruction that wrote it.
    """
    if not diffs:
        return None
    index, native, oracle = diffs[0]
    x, y = index % width, index // width
    wx, wy = ox * 5 + x, oy * 5 + y
    contributors = []
    for ordinal, row in enumerate(rows['collision']):
        sx, sy = wx - row['x'], wy - row['y']
        if not (0 <= sx < row['w'] and 0 <= sy < row['h']):
            continue
        raw = bytes.fromhex(row['cells_le16'])
        if len(raw) != row['w'] * row['h'] * 2:
            raise ValueError('room cell count does not match dimensions')
        offset = (sy * row['w'] + sx) * 2
        contributors.append({
            'capture_collision_ordinal': ordinal,
            'world_rect': [row[k] for k in ('x', 'y', 'w', 'h')],
            'room_local_subtile': [sx, sy], 'payload_byte_offset': offset,
            'value': int.from_bytes(raw[offset:offset + 2], 'little'),
        })
    fields = [k for k, _ in Room._fields_]

    def covering_rooms(records):
        return [{k: r[k] for k in fields} for r in records
                if r['x'] * 5 <= wx < (r['x'] + r['w']) * 5
                and r['y'] * 5 <= wy < (r['y'] + r['h']) * 5]

    xs = [n % width for n, _, _ in diffs]
    ys = [n // width for n, _, _ in diffs]
    return {
        'scope': 'captured collision provenance; not a first-write instruction trace',
        'local_subtile': [x, y], 'world_subtile': [wx, wy],
        'level_local_tile': [x // 5, y // 5],
        'native': native, 'oracle': oracle, 'xor': native ^ oracle,
        'mismatch_bounds_inclusive': [min(xs), min(ys), max(xs), max(ys)],
        'native_contributors': contributors,
        'native_covering_rooms': covering_rooms(rows['room']),
        'oracle_covering_rooms': covering_rooms(oracle_rooms),
        'preset_alignment': {
            'status': 'unresolved',
            'reason': 'room type and picked-file index do not identify the DS1 preset',
            'native_phase': 'collision after room activation; room metadata before activation',
            'oracle_phase': 'materialized tile collision; filtered presets collected separately',
        },
    }


class Oracle:
    def __init__(self, path):
        self.lib = C.CDLL(str(Path(path).resolve()))
        p, i = C.c_void_p, C.c_int32
        ip = C.POINTER(i)
        self.bind('abi_version', [], C.c_uint32)
        if self.abi_version() != 5:
            raise ValueError('requires libd2 DRLG ABI 5')
        self.bind('ctx_create', [], p)
        self.bind('ctx_destroy', [p], None)
        self.bind('gen_act', [p, C.c_uint32, i, i], p)
        self.bind('act_free', [p], None)
        self.bind('act_level_count', [p], i)
        self.bind('act_level_id', [p, i], i)
        self.bind('act_level_origin', [p, i, ip, ip], i)
        self.bind('act_level_size', [p, i, ip, ip], i)
        self.bind('act_rooms', [p, i, C.POINTER(Room), i], i)
        self.bind('act_level_collision', [p, i, C.POINTER(C.c_uint16), i, ip, ip], i)

    def bind(self, name, args, result):
        fn = getattr(self.lib, 'd2drlg_' + name)
        fn.argtypes, fn.restype = args, result
        setattr(self, name, fn)

    def compare(self, records, levels, seed, difficulty):
        ctx = self.ctx_create()
        if not ctx:
            raise ValueError('oracle context failed')
        act = None
        try:
            act = self.gen_act(ctx, seed, difficulty, 0)
            if not act:
                raise ValueError('oracle act generation failed')
            indices = {self.act_level_id(act, n): n
                       for n in range(self.act_level_count(act))}
            results = []
            for level in levels:
                idx, rows = indices[level], records[level]
                meta = rows['level'][0]
                if (meta['seed'], meta['difficulty']) != (seed, difficulty):
                    raise ValueError(f'level {level}: seed/difficulty mismatch')
                ox, oy, tw, th = (C.c_int32() for _ in range(4))
                if self.act_level_origin(act, idx, C.byref(ox), C.byref(oy)) < 0:
                    raise ValueError('oracle origin failed')
                if self.act_level_size(act, idx, C.byref(tw), C.byref(th)) < 0:
                    raise ValueError('oracle size failed')
                rect = (ox.value, oy.value, tw.value, th.value)
                if tuple(meta[k] for k in ('x', 'y', 'w', 'h')) != rect:
                    raise ValueError(f'level {level}: level rectangle mismatch')
                w, h = C.c_int32(), C.c_int32()
                count = self.act_level_collision(act, idx, None, 0, C.byref(w), C.byref(h))
                if count != tw.value * th.value * 25 or count <= 0 or count > 4_000_000:
                    raise ValueError('oracle collision size failed')
                cells = (C.c_uint16 * count)()
                if self.act_level_collision(act, idx, cells, count, C.byref(w), C.byref(h)) != count:
                    raise ValueError('oracle collision copy failed')
                if (w.value, h.value) != (tw.value * 5, th.value * 5):
                    raise ValueError('oracle collision dimensions failed')
                native, conflicts = composite(rows['collision'], *rect[:2], w.value, h.value)
                diffs = [(n, a, b) for n, (a, b) in enumerate(zip(native, cells)) if a != b]
                rc = self.act_rooms(act, idx, None, 0)
                if not 0 < rc <= 10000:
                    raise ValueError('oracle room count failed')
                rooms = (Room * rc)()
                if self.act_rooms(act, idx, rooms, rc) != rc:
                    raise ValueError('oracle room copy failed')
                fields = [k for k, _ in Room._fields_]
                nr = collections.Counter(tuple(r[k] for k in fields) for r in rows['room'])
                ref = collections.Counter(tuple(getattr(r, k) for k in fields) for r in rooms)
                results.append({
                    'level': level, 'cells': count, 'cells_differ': len(diffs),
                    'mismatch_trace': mismatch_trace(
                        rows, [{k: getattr(r, k) for k in fields} for r in rooms],
                        ox.value, oy.value, w.value, diffs),
                    'overlap_conflict_cells': conflicts, 'rooms_equal': nr == ref,
                    'room_geometry_equal': collections.Counter(tuple(r[k] for k in fields[:4]) for r in rows['room']) ==
                        collections.Counter(tuple(getattr(r, k) for k in fields[:4]) for r in rooms),
                    'bit_pairs': dict(collections.Counter(f'{a:04x}->{b:04x}' for _, a, b in diffs)),
                    'first_cells': [[n % w.value, n // w.value, a, b] for n, a, b in diffs[:8]],
                    'presets_status': 'not comparable: native activated chain vs filtered DBM identifiers',
                })
            return results
        finally:
            if act:
                self.act_free(act)
            self.ctx_destroy(ctx)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native-log', type=Path, required=True)
    parser.add_argument('--oracle', type=Path, required=True)
    parser.add_argument('--levels', type=int, nargs='+', default=[26, 28, 30])
    parser.add_argument('--seed', type=int, default=1)
    parser.add_argument('--difficulty', type=int, choices=range(3), default=1)
    parser.add_argument('--activation', required=True, choices=['held', 'sequential'])
    args = parser.parse_args()
    if len(set(args.levels)) != len(args.levels) or not 1 <= len(args.levels) <= 3 or any(not 1 <= n <= 39 for n in args.levels):
        parser.error('select one to three distinct Act I levels')
    if not 0 <= args.seed <= 0xffffffff:
        parser.error('seed must fit uint32')
    before = {str(p): sha256(p) for p in (args.native_log, args.oracle)}
    try:
        rows = read_capture(args.native_log, args.levels)
        results = Oracle(args.oracle).compare(rows, args.levels, args.seed, args.difficulty)
        drift = [p for p, digest in before.items() if sha256(p) != digest]
        report = {'status': 'blocked' if drift else 'observation_only',
                  'native_version': '1.14b (capture contract)', 'oracle_version': '1.14d (ABI-5 contract)',
                  'activation': args.activation, 'sha256': before, 'hash_drift': drift,
                  'acceptance_blocker': 'cross-version assets and preset phase/identifier semantics not aligned',
                  'results': results}
        print(json.dumps(report, indent=2))
        return 2 if drift else 0
    except (ValueError, OSError, KeyError, AttributeError) as exc:
        print(f'DRLG comparison failed: {exc}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())
