"""Authored metadata evidence model, NOT a production parser or decoder.

Synthetic bytes contain no encoded video. Optional private replay verifies
exact binary identities/ranges and the separately recorded complete decode.
Run: python3 tests/astra_wave27/test_cine_metadata_evidence.py [--private DIR]
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[2]
PRIVATE = None
EXACT_TOTAL_FRAMES = 1
HEADER_MODE_VERIFIED = 2
UNKNOWN_MODE = 0xFFFFFFFF
MAX_BYTES = 64 * 1024 * 1024
MAX_FRAMES = 1_000_000
MODES = {0: (1, 1), 1: (1, 2), 2: (1, 2), 3: (2, 1),
         4: (2, 2), 5: (2, 2)}


def inspect_metadata(data):
    """Conservative evidence-stage acceptance policy; not vendor validation.

    EXACT means an explicitly encoded, structurally checked advertised total,
    not a promise that every compressed frame will decode. For this bounded
    profile require the vendor's separate index-count field to equal total.
    """
    result = dict(valid=0, total_frames=0, header_dimension_mode=UNKNOWN_MODE,
                  width=0, height=0, extent=0, reason='short_header')

    def reject(reason):
        result['reason'] = reason
        return result

    if len(data) < 44:
        return result
    if data[:4] not in (b'BIKf', b'BIKg', b'BIKh', b'BIKi'):
        return reject('unsupported_version')
    (_, size_minus_8, frames, largest, index_count, width, height,
     fps_num, fps_den, flags, tracks) = struct.unpack_from('<11I', data)
    extent = size_minus_8 + 8  # widened arithmetic; no uint32 wrap
    if extent > 0xFFFFFFFF or extent > MAX_BYTES or extent > len(data) or extent < 44:
        return reject('extent')
    if not 0 < frames <= MAX_FRAMES:
        return reject('count')
    if index_count != frames:
        return reject('index_count_profile')
    if not (0 < width <= 0x7FFFFFFF and 0 < height <= 0x7FFFFFFF):
        return reject('dimensions')
    if not fps_num or not fps_den:
        return reject('rate')
    if tracks > 256:
        return reject('tracks_profile')
    if not 0 < largest <= extent:
        return reject('largest_frame')
    index_start = 44 + 12 * tracks
    index_end = index_start + 4 * (index_count + 1)
    if index_end > extent:
        return reject('index_extent')
    offsets = [struct.unpack_from('<I', data, index_start + 4 * i)[0] & ~1
               for i in range(index_count + 1)]
    if offsets[0] < index_end or offsets[-1] != extent:
        return reject('index_endpoints')
    if any(not 0 < end - start <= largest
           for start, end in zip(offsets, offsets[1:])):
        return reject('index_order_or_size')
    result.update(valid=EXACT_TOTAL_FRAMES, total_frames=frames,
                  width=width, height=height, extent=extent, reason='unknown_mode')
    mode = (flags & 0x70000000) >> 28
    if mode not in MODES:
        return result
    sx, sy = MODES[mode]
    if width * sx > 0x7FFFFFFF or height * sy > 0x7FFFFFFF:
        result['reason'] = 'effective_dimensions_overflow'
        return result
    result.update(valid=EXACT_TOTAL_FRAMES | HEADER_MODE_VERIFIED,
                  header_dimension_mode=mode << 28, reason='ok')
    return result


def authored(version=b'BIKi', mode=0, tracks=0, frames=3):
    """A structural envelope filled with authored zeros, not real media."""
    first = 44 + 12 * tracks + 4 * (frames + 1)
    extent = first + 8 * frames
    data = bytearray(extent)
    struct.pack_into('<11I', data, 0, int.from_bytes(version, 'little'),
                     extent - 8, frames, 8, frames, 320, 200, 12, 1,
                     mode << 28, tracks)
    for i in range(frames + 1):
        struct.pack_into('<I', data, 44 + 12 * tracks + 4 * i,
                         first + 8 * i + (1 if i == 0 else 0))
    return data


def changed(data, offset, value):
    copy = bytearray(data)
    struct.pack_into('<I', copy, offset, value)
    return copy


class MetadataEvidence(unittest.TestCase):
    def assert_unknown(self, data, reason=None):
        got = inspect_metadata(data)
        self.assertEqual((got['valid'], got['total_frames'], got['header_dimension_mode']),
                         (0, 0, UNKNOWN_MODE))
        if reason:
            self.assertEqual(got['reason'], reason)

    def test_supported_versions_and_tracks(self):
        for version in (b'BIKf', b'BIKg', b'BIKh', b'BIKi'):
            for tracks in (0, 1, 2, 256):
                with self.subTest(version=version, tracks=tracks):
                    got = inspect_metadata(authored(version=version, tracks=tracks))
                    self.assertEqual((got['valid'], got['total_frames'], got['header_dimension_mode']), (3, 3, 0))

    def test_every_truncated_prefix(self):
        data = authored(tracks=1)
        for size in range(len(data)):
            with self.subTest(size=size):
                self.assert_unknown(data[:size])

    def test_rebased_extent_still_rejects_short_index(self):
        data = authored(tracks=1)[:60]
        self.assert_unknown(changed(data, 4, 52), 'index_extent')

    def test_version_not_general_bink_support(self):
        for version in (b'BIKb', b'BIKk', b'BIKj', b'KB2i', b'SMUS', b'SMK2', b'junk'):
            self.assert_unknown(authored(version=version), 'unsupported_version')

    def test_zero_oversized_and_wrapping_counts(self):
        for count in (0, MAX_FRAMES + 1, 0x40000000, 0xFFFFFFFF):
            self.assert_unknown(changed(authored(), 8, count), 'count')
        self.assert_unknown(changed(authored(), 16, 0xFFFFFFFF), 'index_count_profile')
        self.assert_unknown(changed(authored(), 16, 2), 'index_count_profile')

    def test_extent_overflow_bounds_and_suffix(self):
        for size in (0, 35, MAX_BYTES, 0xFFFFFFF8, 0xFFFFFFFF):
            self.assert_unknown(changed(authored(), 4, size), 'extent')
        data = authored()
        got = inspect_metadata(data + b'authored archive suffix')
        self.assertEqual((got['valid'], got['extent']), (3, len(data)))
        self.assert_unknown(b'ARCHIVE' + data, 'unsupported_version')
        self.assertEqual(inspect_metadata((b'ARCHIVE' + data)[7:])['valid'], 3)

    def test_dimensions_rate_tracks_and_largest(self):
        for offset, value, reason in ((20, 0, 'dimensions'), (24, 0x80000000, 'dimensions'),
                                      (28, 0, 'rate'), (32, 0, 'rate'),
                                      (40, 257, 'tracks_profile'),
                                      (40, 0xFFFFFFFF, 'tracks_profile'),
                                      (12, 0, 'largest_frame'), (12, 9999, 'largest_frame')):
            self.assert_unknown(changed(authored(), offset, value), reason)

    def test_index_endpoints(self):
        for off, value in ((44, 44), (56, 78), (56, 82)):
            self.assert_unknown(changed(authored(), off, value), 'index_endpoints')

    def test_index_order_and_packet_size(self):
        for off, value in ((48, 60), (48, 58), (48, 82)):
            self.assert_unknown(changed(authored(), off, value), 'index_order_or_size')
        self.assert_unknown(changed(authored(), 12, 7), 'index_order_or_size')

    def test_keyframe_bits_are_not_offsets(self):
        data = authored()
        for off in (44, 48, 52, 56):
            struct.pack_into('<I', data, off, struct.unpack_from('<I', data, off)[0] | 1)
        self.assertEqual(inspect_metadata(data)['valid'], 3)

    def test_each_known_mode_and_unrelated_bits(self):
        for mode in MODES:
            flags = (mode << 28) | 0x80120000
            got = inspect_metadata(changed(authored(), 36, flags))
            self.assertEqual((got['valid'], got['header_dimension_mode']), (3, mode << 28))
        self.assertEqual([MODES[i] for i in range(6)],
                         [(1, 1), (1, 2), (1, 2), (2, 1), (2, 2), (2, 2)])

    def test_unknown_mode_retains_only_independent_count(self):
        for mode in (6, 7):
            got = inspect_metadata(authored(mode=mode))
            self.assertEqual((got['valid'], got['total_frames'], got['header_dimension_mode']),
                             (EXACT_TOTAL_FRAMES, 3, UNKNOWN_MODE))
            self.assertEqual(got['reason'], 'unknown_mode')

    def test_mode_overflow_is_not_zero_mode(self):
        got = inspect_metadata(changed(authored(mode=4), 20, 0x40000000))
        self.assertEqual((got['valid'], got['header_dimension_mode'], got['reason']),
                         (EXACT_TOTAL_FRAMES, UNKNOWN_MODE, 'effective_dimensions_overflow'))

    def test_no_stale_state_after_success(self):
        self.assertEqual(inspect_metadata(authored())['valid'], 3)
        self.assert_unknown(b'')

    def test_private_binary_ranges_and_complete_decode(self):
        if PRIVATE is None:
            self.skipTest('private binary/media evidence not requested')
        facts = json.loads((ROOT / 'metadata/abi/cine_metadata_verified.json').read_text())
        frozen = PRIVATE / 'frozen'
        hashes = json.loads((PRIVATE / 'hashes.json').read_text())
        for name, digest in hashes.items():
            self.assertEqual(hashlib.sha256((frozen / name).read_bytes()).hexdigest(), digest, name)
        evidence = facts['decoder_evidence']
        self.assertEqual(hashes['platform/host/cine_ffmpeg.c'], evidence['source_sha256'])
        self.assertEqual(hashes['platform/host/cine.h'], evidence['header_sha256'])
        for name, digest in evidence['artifacts'].items():
            self.assertEqual(hashlib.sha256((PRIVATE / name).read_bytes()).hexdigest(), digest, name)
        data = (frozen / facts['vendor']['path']).read_bytes()
        self.assertEqual(hashlib.sha256(data).hexdigest(), facts['vendor']['sha256'])
        pe = struct.unpack_from('<I', data, 0x3C)[0]
        sections = pe + 24 + struct.unpack_from('<H', data, pe + 20)[0]
        base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
        def raw(va):
            for i in range(struct.unpack_from('<H', data, pe + 6)[0]):
                _, rva, size, pos = struct.unpack_from('<4I', data, sections + 40 * i + 8)
                if rva <= va - base < rva + size:
                    return pos + va - base - rva
            raise AssertionError('unmapped VA')
        for span in facts['vendor']['ranges']:
            lo, hi = int(span['start'], 16), int(span['end_exclusive'], 16)
            self.assertEqual(hashlib.sha256(data[raw(lo):raw(hi-1)+1]).hexdigest(), span['sha256'])
        sample = (frozen / 'build/dbg_bliz.bik').read_bytes()
        self.assertEqual(hashlib.sha256(sample).hexdigest(), facts['real_stream']['sha256'])
        got = inspect_metadata(sample)
        self.assertEqual((got['valid'], got['total_frames'], got['header_dimension_mode']), (3, 184, 0))
        self.assertEqual(got['extent'], len(sample))
        results = json.loads((PRIVATE / 'decode-results.json').read_text())
        self.assertEqual(set(results), {'gcc', 'clang', 'clang-san'})
        for result in results.values():
            self.assertTrue(result['pass'])
            self.assertTrue(result['eof'])
            self.assertEqual(result['advertised'], got['total_frames'])
            self.assertEqual(result['video_events'], got['total_frames'])
            self.assertEqual(result['ffmpeg_errors'], 0)
            self.assertEqual((result['width'], result['height']), (got['width'], got['height']))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--private', type=Path)
    args, rest = parser.parse_known_args()
    PRIVATE = args.private
    unittest.main(argv=[__file__] + rest)
