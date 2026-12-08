"""Public consistency checks; binary export proof requires the private verifier."""
import copy
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
CATALOGUE = ROOT / 'metadata/abi/game_audio_imports_verified.json'


def validate(record):
    evidence = record['dll_export_evidence']
    assert evidence['scope'] == 'exact_bundled_artifacts_only'
    assert evidence['reference_loaded_dll_verified'] is False
    assert evidence['reference_loaded_dll'] is None
    assert record['production_activation_ready'] is False
    artifacts = evidence['artifacts']
    assert len(artifacts) == 2
    hashes = {a['sha256'] for a in artifacts}
    assert len(hashes) == 2
    expected = {
        '4.9.0.904': ('DirectX.cab', 17),
        '5.3.1.904': ('dxnt.cab', 16),
    }
    assert {a['file_version'] for a in artifacts} == set(expected)
    for artifact in artifacts:
        version = artifact['file_version']
        cab, languages = expected[version]
        assert artifact['product_version'] == version
        assert artifact['version_resource_language_count'] == languages
        assert artifact['machine'] == 'i386/PE32'
        assert artifact['member'] == 'dsound.dll'
        for key in ('sha256', 'cab_sha256'):
            digest = artifact[key]
            assert len(digest) == 64 and all(c in '0123456789abcdef' for c in digest)
        assert set(artifact['cab_paths']) == {
            f'{distribution}/DirectX/{cab}' for distribution in (
                'Diablo.II.v1.14b', 'Diablo.II.Lord.Of.Destruction.v1.14b')
        }
        assert len(artifact['cab_paths']) == 2
        assert len(artifact['exports']) == 2
        exports = {e['ordinal']: e for e in artifact['exports']}
        assert set(exports) == {1, 2}
        for ordinal, name in ((1, 'DirectSoundCreate'), (2, 'DirectSoundEnumerateA')):
            export = exports[ordinal]
            assert export['name'] == name
            assert export['forwarder'] is False and int(export['rva'], 16) > 0
    assert len(record['imports']) == 2
    imports = {i['ordinal']: i for i in record['imports']}
    assert set(imports) == {1, 2}
    for ordinal, name, argc in ((1, 'DirectSoundCreate', 3), (2, 'DirectSoundEnumerateA', 2)):
        row = imports[ordinal]
        assert row['dll'].lower() == 'dsound.dll' and row['imported_by_name'] is False
        assert row['intended_symbol'] == name
        assert row['guest_mapping_verified'] is True
        assert row['dll_export_mapping_verified'] is True
        assert row['dll_export_mapping_scope'] == evidence['scope']
        assert len(row['dll_export_artifact_sha256']) == 2
        assert set(row['dll_export_artifact_sha256']) == hashes
        assert (row['calling_convention'], row['argument_count'], row['stack_bytes']) == ('stdcall', argc, 4 * argc)
    callback = record['callback']
    assert (callback['calling_convention'], callback['argument_count'], callback['stack_bytes']) == ('stdcall', 4, 16)


class AudioExportCatalogueTest(unittest.TestCase):
    def setUp(self):
        self.record = json.loads(CATALOGUE.read_text())

    def test_catalogue_consistency(self):
        validate(self.record)

    def test_rejects_unsupported_or_inconsistent_evidence(self):
        mutations = [
            lambda r: r['dll_export_evidence'].update(reference_loaded_dll_verified=True),
            lambda r: r['dll_export_evidence'].update(reference_loaded_dll={'sha256': '0' * 64}),
            lambda r: r['imports'][0].update(dll_export_artifact_sha256=['0' * 64]),
            lambda r: r['imports'][0].update(argument_count=2, stack_bytes=8),
            lambda r: r['dll_export_evidence']['artifacts'][0].update(product_version='5.3.1.904'),
            lambda r: r['dll_export_evidence']['artifacts'][0]['exports'][1].update(name='DirectSoundEnumerateW'),
            lambda r: r['dll_export_evidence']['artifacts'][0]['exports'][0].update(forwarder=True),
            lambda r: r['dll_export_evidence']['artifacts'][1].update(cab_paths=[]),
        ]
        for index, mutate in enumerate(mutations):
            with self.subTest(mutation=index):
                broken = copy.deepcopy(self.record)
                mutate(broken)
                with self.assertRaises(AssertionError):
                    validate(broken)


if __name__ == '__main__':
    unittest.main()
