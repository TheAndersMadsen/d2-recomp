"""Validate the explicitly selected wave29 package; hashes are not acceptance.

Default: synthetic contract tests plus the checked-in report's manifest schema.
--verify-root DIR: verify every frozen byte, including excluded decoder baseline.
--check-current DIR: verify accepted inputs; report excluded decoder drift separately.
"""
import argparse
import copy
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
REPORT = ROOT / 'docs/fleet/CURRENT_RUNTIME_ACCEPTANCE.md'
SOURCES = {
    'memory': ['tests/astra_wave26/memory_admission_integration_test.c'] +
              ['runtime/src/' + n + '.c' for n in ('address_space', 'cpu', 'seh_activation')],
    'bink': ['tests/astra_wave23/bink_lifecycle_test.c', 'platform/host/cine_binding.c'] +
            ['runtime/src/' + n + '.c' for n in ('audio_stub_adapters', 'winshim', 'address_space')],
    'audio': ['tests/astra_wave26/game_audio_binding_test.c', 'platform/host/game_audio_binding.c',
              'platform/host/sdl_audio.c'] + ['runtime/src/' + n + '.c' for n in
              ('dsound_adapters', 'mixer', 'winshim', 'dispatch', 'cpu', 'pe_image', 'address_space')],
    'input': ['tests/astra_wave26/game_input_path_test.c', 'platform/host/user32_host_input.c',
              'platform/host/sdl_input.c', 'runtime/src/user32shim.c', 'runtime/src/address_space.c'],
}
EXCLUDED = ['platform/host/cine.h', 'platform/host/cine_ffmpeg.c']
HEADERS = ['runtime/include/d2r/' + n + '.h' for n in
           ('address_space', 'cpu', 'seh_activation', 'audio_stub_adapters', 'winshim',
            'dsound_adapters', 'mixer', 'dispatch', 'pe_image', 'user32shim')] + [
           'platform/host/' + n + '.h' for n in
           ('cine_binding', 'game_audio_binding', 'sdl_audio', 'user32_host_input', 'host_input')]


def read_manifest(path=REPORT):
    blocks = re.findall(r'<!-- runtime-acceptance-manifest -->\s*```json\n(.*?)\n```',
                        path.read_text(), re.S)
    if len(blocks) != 1:
        raise ValueError('require exactly one explicit manifest')
    return json.loads(blocks[0])


def validate(manifest):
    if manifest.get('schema') != 1 or manifest.get('lanes') != SOURCES:
        raise ValueError('unexpected schema or selected source closure')
    if manifest.get('excluded_from_execution') != EXCLUDED:
        raise ValueError('decoder exclusion changed')
    files = manifest['files']
    required = set(sum(SOURCES.values(), []) + HEADERS + EXCLUDED)
    if not required.issubset(files):
        raise ValueError('incomplete source/header closure')
    for name, record in files.items():
        p = PurePosixPath(name)
        if p.is_absolute() or '..' in p.parts or str(p) != name or '\\' in name:
            raise ValueError('unsafe path')
        if not re.fullmatch(r'[0-9a-f]{64}', record['sha256']):
            raise ValueError('invalid sha256')
        expected = 'reviewed-baseline' if name in EXCLUDED else 'current-freeze'
        if record['origin'] != expected:
            raise ValueError('unaccepted baseline origin')
    return manifest


def audit(manifest, root, current=False):
    validate(manifest)
    failures, excluded_drift = [], []
    root = root.resolve()
    for name, record in manifest['files'].items():
        path = root / name
        # Reject symlink escapes as well as textual traversal.
        safe = path.resolve().is_relative_to(root)
        digest = hashlib.sha256(path.read_bytes()).hexdigest() if safe and path.is_file() else None
        if digest != record['sha256']:
            (excluded_drift if current and name in EXCLUDED else failures).append(name)
    return failures, excluded_drift


class ManifestTests(unittest.TestCase):
    def setUp(self):
        self.manifest = {'schema': 1, 'lanes': copy.deepcopy(SOURCES),
                         'excluded_from_execution': EXCLUDED[:], 'files': {}}
        for name in set(sum(SOURCES.values(), []) + HEADERS + EXCLUDED):
            self.manifest['files'][name] = {
                'sha256': hashlib.sha256(name.encode()).hexdigest(),
                'origin': 'reviewed-baseline' if name in EXCLUDED else 'current-freeze'}
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        for name in self.manifest['files']:
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(name)

    def test_report_schema(self):
        validate(read_manifest())

    def test_exact_copy(self):
        self.assertEqual(audit(self.manifest, self.root), ([], []))

    def test_source_mutation(self):
        name = SOURCES['memory'][1]
        (self.root / name).write_text('changed')
        self.assertEqual(audit(self.manifest, self.root, True), ([name], []))

    def test_missing_header(self):
        (self.root / HEADERS[0]).unlink()
        self.assertEqual(audit(self.manifest, self.root)[0], [HEADERS[0]])

    def test_omitted_lane(self):
        del self.manifest['lanes']['bink']
        with self.assertRaises(ValueError):
            validate(self.manifest)

    def test_omitted_shared_input(self):
        del self.manifest['files'][HEADERS[0]]
        with self.assertRaises(ValueError):
            validate(self.manifest)

    def test_active_decoder_not_accepted(self):
        name = EXCLUDED[0]
        (self.root / name).write_text('new query')
        self.assertEqual(audit(self.manifest, self.root), ([name], []))
        self.assertEqual(audit(self.manifest, self.root, True), ([], [name]))

    def test_exclusion_cannot_hide_runtime_drift(self):
        self.manifest['excluded_from_execution'].append(SOURCES['memory'][1])
        with self.assertRaises(ValueError):
            validate(self.manifest)

    def test_origin_cannot_admit_active_decoder(self):
        self.manifest['files'][EXCLUDED[0]]['origin'] = 'current-freeze'
        with self.assertRaises(ValueError):
            validate(self.manifest)

    def test_path_escape(self):
        self.manifest['files']['../outside'] = self.manifest['files'][HEADERS[0]]
        with self.assertRaises(ValueError):
            validate(self.manifest)

    def test_bad_hash(self):
        self.manifest['files'][HEADERS[0]]['sha256'] = 'not-a-hash'
        with self.assertRaises(ValueError):
            validate(self.manifest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--verify-root', type=Path)
    mode.add_argument('--check-current', type=Path)
    args = parser.parse_args()
    if args.verify_root or args.check_current:
        failures, excluded = audit(read_manifest(), args.verify_root or args.check_current,
                                   current=args.check_current is not None)
        print(json.dumps({'accepted_input_mismatches': failures,
                          'excluded_decoder_drift': excluded}, sort_keys=True))
        raise SystemExit(bool(failures))
    unittest.main(argv=[__file__])
