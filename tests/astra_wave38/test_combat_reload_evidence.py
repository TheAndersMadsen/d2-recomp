"""Read-only integrity reference for the sealed w36 combat-reload evidence.

Root's accepted one-kill/reload proof (docs/fleet/status/w36-combat-reload.md)
lives under gitignored build/w33-combat-observation/ and build/w36-combat-reload/
paths, and its helper verifier build/w36-combat-reload/verify.py is ignored too,
so a fresh checkout could neither re-read nor re-check the recorded values.
This module is the tracked, portable counterpart: it re-verifies the recorded
manifests/logs against the actual sealed bytes -- both artifact seals, the
frozen closure manifest, live XP33 observations, the seven pixel-exact
captures, the save records and the recorded parser logs -- hashing everything
in place and writing nothing. It never regenerates a seal, never re-runs the
game, and never copies private bytes anywhere.

Two limits hold wherever these results are quoted:
- This is manifest integrity, not parser behavioural verification. The parser
  behaviour remains the recorded w36 GCC/Clang runs (12/12 full parses and
  byte-exact roundtrips each); this checker only re-reads those logs, it does
  not re-execute the parser.
- Scope is the single sealed SaveHero kill/reload/resave session. No campaign,
  persistence, audio, cine or general acceptance claim follows from it.

The evidence is ignored build/ output: when absent (fresh checkout, cleaned
build/), every test skips with an explicit reason and no PASS is printed.
Pass --require to turn missing evidence into a failure instead.

Run: python3 tests/astra_wave38/test_combat_reload_evidence.py [--require]
"""
import collections
import csv
import hashlib
import io
import json
import os
import pathlib
import re
import struct
import sys
import unittest
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
PRE = ROOT / 'build/w33-combat-observation/observe-0xvelqfy'
W36 = ROOT / 'build/w36-combat-reload'

# Recorded facts from the accepted w36 run (status + verify-final.log).
RELOAD_SEAL_ROWS = 620
MANIFEST_ROWS = 389
OBSERVER_CHANGED = ['platform/host/boot_probe.c']
CANONICAL_LIBGAME = ('7fcfcedf741c1ac26b278a61d83b9517713ce12e7cb77abda3'
                     'bdb7428dd0e495')
RECOVERY_OVERLAYS = 7
STATE_FILES = 8
REGISTRY_LINES = 9
CAPTURES = 7
PARSES_PER_COMPILER = 12
XP_PRESENTS = ('762', '822', '843')
XP_LABELS = ('loaded-world', 'reload-stable', 'pause')
XP_UNIT = '7e1c2500'
XP_TILE = ('4873', '4228')
SAVE_BYTES = 985
SAVE_BEFORE_SHA = ('588353d19ab0ab74460694bc1e05b5630f5afa9070f855c808aea76'
                   '0f63564a5')
SAVE_AFTER_SHA = ('a35130b153e49ae07c9d4cce31a35133fc45d186980cdb76180012df'
                  '5e92320b')
SAVE_XP_STAT = '13'
SAVE_XP_VALUE = 33

REQUIRE = False
_HASHES = {}


def sha256_of(path):
    """sha256 of one file, memoised per real path (several checks overlap)."""
    key = os.path.realpath(path)
    if key not in _HASHES:
        h = hashlib.sha256()
        with open(path, 'rb') as f:
            for chunk in iter(lambda: f.read(1 << 20), b''):
                h.update(chunk)
        _HASHES[key] = h.hexdigest()
    return _HASHES[key]


def rebase(recorded, local_dir, dir_name):
    """Map a recorded absolute path (evidence lived under another root,
    e.g. /srv/dev/...) onto this checkout's local evidence directory."""
    marker = '/' + dir_name + '/'
    assert marker in recorded, 'recorded path lacks %s: %s' % (dir_name,
                                                               recorded)
    return local_dir / recorded[recorded.rindex(marker) + len(marker):]


def hash_listing(folder):
    """Sorted relpath+sha256 listing, the shape of input-state.json."""
    return [{'path': str(p.relative_to(folder)), 'sha256': sha256_of(p)}
            for p in sorted(folder.rglob('*')) if p.is_file()]


def say(msg):
    print(msg, flush=True)


class CombatReloadEvidence(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pre = PRE
        cls.rundir = resolve_run()
        needed = [
            cls.pre / 'artifact-seal.json', cls.pre / 'manifest.json',
            cls.pre / 'input.txt', cls.pre / 'combat-observer.c',
            cls.pre / 'frozen/platform/host/boot_probe.c',
            cls.pre / 'frozen/build/state',
            cls.rundir / 'artifact-seal.json', cls.rundir / 'manifest.json',
            cls.rundir / 'input.txt', cls.rundir / 'input-state.json',
            cls.rundir / 'exitcode.txt', cls.rundir / 'xp-observer.c',
            cls.rundir / 'replay-input',
            cls.rundir / 'observe-png/manifest.json',
            cls.rundir / 'save-verification/independent-stats.json',
            cls.rundir / 'save-verification/before.d2s',
            cls.rundir / 'save-verification/after.d2s',
            cls.rundir / 'save-verification/tables/ItemStatCost.txt',
            cls.rundir / 'save-verification/gcc.log',
            cls.rundir / 'save-verification/clang.log',
            cls.rundir / 'frozen/build/observe/report.json',
            cls.rundir / 'frozen/build/observe/entry.stdout.txt',
            cls.rundir / 'frozen/build/game/libgame114b.a',
            cls.rundir / 'frozen/build/state',
        ]
        missing = [str(p.relative_to(ROOT)) for p in needed
                   if not p.exists()]
        if missing:
            msg = ('ignored w36 combat-reload evidence absent in this '
                   'checkout (%s); manifest integrity not claimed, nothing '
                   'regenerated' % ', '.join(missing[:4])
                   + (' and %d more' % (len(missing) - 4)
                      if len(missing) > 4 else ''))
            if REQUIRE:
                raise AssertionError(msg)
            raise unittest.SkipTest(msg)
        cls.frozen = cls.rundir / 'frozen'
        cls.observe = cls.frozen / 'build/observe'

    # -- seals, frozen closure manifest, canonical and observer swap -------

    def test_seal_and_manifest_integrity(self):
        rows = json.loads((self.rundir / 'artifact-seal.json').read_text())
        self.assertEqual(len(rows), RELOAD_SEAL_ROWS)
        for r in rows:
            local = rebase(r['path'], self.rundir, self.rundir.name)
            self.assertEqual(sha256_of(local), r['sha256'], r['path'])
        say('PASS reload immutable seal: %d artifact rows rehashed in place, '
            'every sha256 matches' % len(rows))

        prows = json.loads((self.pre / 'artifact-seal.json').read_text())
        self.assertGreater(len(prows), 0)
        for r in prows:
            local = rebase(r['path'], self.pre, self.pre.name)
            self.assertEqual(sha256_of(local), r['sha256'], r['path'])
        say('PASS predecessor w33 observe seal unchanged: %d artifact rows '
            'rehashed in place' % len(prows))

        a = json.loads((self.pre / 'manifest.json').read_text())
        b = json.loads((self.rundir / 'manifest.json').read_text())
        self.assertEqual(len(a), len(b), 'manifest row counts diverged')
        self.assertEqual(len(b), MANIFEST_ROWS)
        changed = []
        for x, y in zip(a, b):
            self.assertEqual(x['path'], y['path'])
            self.assertEqual(sha256_of(self.frozen / y['path']),
                             y['sha256'], y['path'])
            if x['sha256'] != y['sha256']:
                changed.append(x['path'])
        self.assertEqual(changed, OBSERVER_CHANGED)
        old = (self.pre / 'combat-observer.c').read_text()
        s = (self.pre / 'frozen/platform/host/boot_probe.c').read_text()
        self.assertEqual(s.count(old), 1)
        self.assertEqual(
            s.replace(old, (self.rundir / 'xp-observer.c').read_text()),
            (self.frozen / 'platform/host/boot_probe.c').read_text())
        recovery = [r for r in b if r['path'].endswith('/recovery.json')]
        self.assertEqual(len(recovery), RECOVERY_OVERLAYS)
        self.assertEqual(sha256_of(self.frozen / 'build/game/libgame114b.a'),
                         CANONICAL_LIBGAME)
        say('PASS frozen closure manifest: %d rows, hashes match frozen '
            'bytes; differs from the sealed w33 manifest exactly at %s '
            '(private XP observer swap); %d recovery overlays; canonical '
            'libgame114b.a %s' % (len(b), OBSERVER_CHANGED[0],
                                  len(recovery), CANONICAL_LIBGAME[:8]))
        live = ROOT / 'build/game/libgame114b.a'
        if live.is_file():
            live_sha = sha256_of(live)
            note = ('matches' if live_sha == CANONICAL_LIBGAME
                    else 'drifted to %s (shared build/game is mutable; not '
                         'part of the sealed evidence)' % live_sha[:8])
            say('NOTE live shared canonical %s; sealed frozen copy is the '
                'evidence and %s' % (live_sha[:8], note))

    # -- copied route, state and registry ----------------------------------

    def test_input_route_state_and_registry(self):
        route = (self.pre / 'input.txt').read_text()
        try:
            expected = (route[:route.index('click 700 450')]
                        + 'wait presents 60\nshot reload-stable\n'
                        + route[route.index('key ESCAPE'):])
        except ValueError:
            self.fail('sealed w33 route lost its reconstruction anchors')
        self.assertEqual((self.rundir / 'input.txt').read_text(), expected)
        say('PASS reload route is the sealed w33 route with one idle '
            'reload-stable shot replacing the combat block (no new combat '
            'scripted)')

        state = json.loads((self.rundir / 'input-state.json').read_text())
        for folder in (self.pre / 'frozen/build/state',
                       self.rundir / 'replay-input'):
            self.assertEqual(hash_listing(folder), state)
        self.assertEqual(len(state), STATE_FILES)
        say('PASS full combat output state: %d files copied byte-exact into '
            'the fresh session; sealed w33 source state still identical'
            % len(state))

        reg_in = (self.rundir / 'replay-input/registry.txt').read_bytes()
        reg_frozen = (self.frozen / 'build/state/registry.txt').read_bytes()
        self.assertEqual(reg_in, reg_frozen)
        self.assertEqual(len(reg_in.decode().splitlines()), REGISTRY_LINES)
        say('PASS registry unchanged by the session: %d lines, '
            'replay-input byte-identical to the frozen output state'
            % REGISTRY_LINES)

    # -- run record and exit boundary ---------------------------------------

    def test_run_record_and_exit_boundary(self):
        r = json.loads((self.observe / 'report.json').read_text())
        self.assertEqual(len(r['runs']), 1)
        run = r['runs'][0]
        self.assertEqual(run['rc'], 0)
        self.assertEqual(run['status'], 'guest-exit')
        self.assertFalse(run['timed_out'])
        self.assertFalse(run['parsed']['blocker'])
        self.assertEqual(run['parsed']['stats']['unresolved'], '0')
        self.assertEqual(run['parsed']['exit']['in'], 'KERNEL32!ExitProcess')
        self.assertEqual(run['parsed']['exit']['args'], '00000000')
        self.assertFalse(r['strict']['requested'])
        self.assertFalse(r['strict']['pass'])
        self.assertEqual(r['strict']['reasons'], ['status guest-exit'])
        self.assertTrue(r['provenance']['complete'])
        self.assertTrue(r['tree_stable'])
        self.assertFalse(r['dependency_binding']['unfrozen_dependencies'])
        self.assertFalse(r['dependency_binding']['units_without_depfile'])
        for row in r['provenance']['files']:
            self.assertEqual(sha256_of(self.observe / row['frozen']),
                             row['sha256'], row['frozen'])
        self.assertEqual((self.rundir / 'exitcode.txt').read_text().strip(),
                         '0')
        text = (self.observe / 'entry.stdout.txt').read_text()
        self.assertNotIn('COMBAT_INVALID', text)
        say('PASS one bounded run rc0 ExitProcess(0) '
            '(KERNEL32!ExitProcess args=00000000), unresolved0, complete '
            'stable provenance over %d frozen inputs; strict false solely '
            'guest-exit; no COMBAT_INVALID' % len(r['provenance']['files']))

    # -- live XP33 observations ---------------------------------------------

    def test_live_xp33_observations(self):
        rows = {k: [] for k in ('WORLD', 'AREA', 'XP', 'HEALTH_META')}
        for line in (self.observe / 'entry.stdout.txt').read_text().splitlines():
            key = line.split(' ', 1)[0]
            if key in rows and 'unavailable' not in line:
                rows[key].append(dict(re.findall(r'(\w+)=([^ ]+)', line)))
        self.assertEqual(len(rows['XP']), 3)
        first = None
        for x in rows['XP']:
            self.assertIn(x['label'], XP_LABELS)
            self.assertEqual(x['raw'], '33')
            self.assertEqual(x['found'], '1')
            self.assertEqual(x['type'], '0')
            self.assertEqual(x['class'], '4')
            self.assertEqual(x['id'], '1')
            self.assertEqual(x['unit'], x['owner'])
            self.assertEqual(x['unit'], x['statowner'])
            self.assertEqual(x['count'], '21')
            if first is None:
                first = x
            for k in ('unit', 'path', 'statlist', 'statowner'):
                self.assertEqual(x[k], first[k],
                                 'player identity drifted at %s' % x['label'])
            w = next(w for w in rows['WORLD']
                     if w['label'] == x['label'])
            self.assertEqual(w['unit'], x['unit'])
            self.assertEqual(w['path'], x['path'])
            self.assertEqual((w['x_tile'], w['y_tile']), XP_TILE)
            area = next(a for a in rows['AREA'] if a['label'] == x['label'])
            self.assertEqual(area['id'], '1')
            meta = next(m for m in rows['HEALTH_META']
                        if m['label'] == x['label'] and m['stat'] == '13')
            self.assertEqual((meta['shift'], meta['min']), ('0', '0'))
        self.assertEqual([x['presents'] for x in rows['XP']],
                         list(XP_PRESENTS))
        self.assertEqual({x['unit'] for x in rows['XP']}, {XP_UNIT})
        say('PASS live XP33 at presents %s: unit%s class4/id1 level1, tile '
            '%s,%s, owner/stat-owner identity constant, count21, stat13 '
            'shift0/min0' % ('/'.join(XP_PRESENTS), XP_UNIT, *XP_TILE))
        self.assertIn('WORLD label=save-exit unavailable unit=00000000',
                      (self.observe / 'entry.stdout.txt').read_text())
        say('PASS post-save world observation cleared (unit=00000000); no '
            'exit-result shot exists and none is claimed')

    # -- seven pixel-exact captures -----------------------------------------

    def test_pixel_exact_captures(self):
        rows = json.loads(
            (self.rundir / 'observe-png/manifest.json').read_text())
        self.assertEqual(len(rows), CAPTURES)
        for row in rows:
            self.assertTrue(row['pixel_exact'])
            ppm = rebase(row['source'], self.rundir, self.rundir.name)
            png_path = rebase(row['png'], self.rundir, self.rundir.name)
            self.assertEqual(sha256_of(ppm), row['source_sha256'])
            self.assertEqual(sha256_of(png_path), row['png_sha256'])
            magic, dims, mx, rgb = ppm.read_bytes().split(b'\n', 3)
            w, h = map(int, dims.split())
            self.assertEqual(magic, b'P6')
            self.assertEqual(mx, b'255')
            data = png_path.read_bytes()
            self.assertEqual(data[:8], b'\x89PNG\r\n\x1a\n')
            off, ids = 8, b''
            while off < len(data):
                n = struct.unpack_from('>I', data, off)[0]
                typ = data[off + 4:off + 8]
                chunk = data[off + 8:off + 8 + n]
                self.assertEqual(zlib.crc32(typ + chunk) & 0xffffffff,
                                 struct.unpack_from('>I', data,
                                                    off + 8 + n)[0])
                if typ == b'IDAT':
                    ids += chunk
                off += n + 12
            raw = zlib.decompress(ids)
            self.assertEqual(len(raw), h * (w * 3 + 1))
            for y in range(h):
                self.assertEqual(raw[y * (w * 3 + 1)], 0,
                                 'nonzero PNG filter row in %s'
                                 % png_path.name)
            self.assertEqual(
                b''.join(raw[y * (w * 3 + 1) + 1:(y + 1) * (w * 3 + 1)]
                         for y in range(h)), rgb)
        say('PASS %d actual captures pixel-exact (PPM/PNG hashes, chunk '
            'CRCs, filter bytes and raster equality re-verified): '
            '00-main-menu, 01-saved-character-list, 02-loaded-world, '
            '03-reload-stable, 04-pause, 05-save-exit, entry.frame'
            % len(rows))

    # -- save bytes and recorded stats ---------------------------------------

    def test_save_integrity_and_recorded_stats(self):
        s = self.rundir / 'save-verification'
        stats = json.loads((s / 'independent-stats.json').read_text())
        widths = {int(r['ID']): int(r['CSvBits'] or 0)
                  for r in csv.DictReader(
                      io.StringIO((s / 'tables/ItemStatCost.txt').read_text()),
                      delimiter='\t') if r['ID'].isdigit()}
        for tag, folder in (('before', self.rundir / 'replay-input'),
                            ('after', self.frozen / 'build/state')):
            data = (s / (tag + '.d2s')).read_bytes()
            self.assertEqual(
                data, next(folder.rglob('SaveHero.d2s')).read_bytes(),
                '%s.d2s diverges from the %s save in the sealed state'
                % (tag, 'replay input' if tag == 'before' else 'output'))
            self.assertEqual(len(data), SAVE_BYTES)
            self.assertEqual(sha256_of(s / (tag + '.d2s')),
                             SAVE_BEFORE_SHA if tag == 'before'
                             else SAVE_AFTER_SHA)
            cs = 0
            for i, v in enumerate(data):
                cs = (((cs << 1) | (cs >> 31))
                      + (0 if 12 <= i < 16 else v)) & 0xffffffff
            self.assertEqual(cs, stats[tag]['checksum'])
            self.assertEqual(struct.unpack_from('<4I', data),
                             (0xaa55aa55, 96, len(data), cs))
            self.assertEqual(data[20:36].split(b'\0')[0], b'SaveHero')
            self.assertEqual(data[765:767], b'gf')
            decoded = {}
            bit = 767 * 8

            def take(n, bit=[bit]):
                assert bit[0] + n <= len(data) * 8
                val = sum(((data[(bit[0] + i) // 8] >> ((bit[0] + i) % 8))
                           & 1) << i for i in range(n))
                bit[0] += n
                return val

            while True:
                sid = take(9)
                if sid == 511:
                    break
                self.assertNotIn(str(sid), decoded)
                self.assertGreater(widths[sid], 0)
                decoded[str(sid)] = take(widths[sid])
            self.assertEqual(decoded, stats[tag]['stats'])
            self.assertEqual(decoded[SAVE_XP_STAT], SAVE_XP_VALUE)
        self.assertEqual(stats['before']['stats'], stats['after']['stats'])
        before = (s / 'before.d2s').read_bytes()
        after = (s / 'after.d2s').read_bytes()
        self.assertNotEqual(before, after)
        diffs = [i for i, (x, y) in enumerate(zip(before, after)) if x != y]
        say('PASS SaveHero save: 985 bytes in/out, both checksum-valid, '
            'XP33 preserved (stat13=33), all %d saved stats unchanged; '
            'input/output not byte-identical (%d differing offsets, first '
            'at %s), each independently full-parses' % (
                len(stats['before']['stats']), len(diffs), diffs[:3]))

    # -- recorded parser logs (behaviour NOT re-executed) --------------------

    def test_recorded_parser_logs_consistent(self):
        for cc in ('gcc', 'clang'):
            log = (self.rundir / 'save-verification' / (cc + '.log')).read_text()
            self.assertEqual(
                log.count('RESULT rc=0 (ok) name=SaveHero class=4 level=1'),
                PARSES_PER_COMPILER, cc)
            self.assertEqual(log.count('equal=1'), PARSES_PER_COMPILER, cc)
            self.assertNotIn('PARTIAL', log, cc)
        say('PASS recorded parser behavioural evidence consistent: gcc and '
            'clang logs each hold %d full parses with byte-exact roundtrips '
            'of SaveHero class4 level1, no partial parsing' %
            PARSES_PER_COMPILER)
        say('NOTE manifest integrity vs parser behaviour: this checker '
            're-reads the sealed bytes and the recorded logs only; the '
            '12/12 GCC/Clang parses/roundtrips were executed by the frozen '
            'parser during the accepted w36 run and are NOT re-executed '
            'here. Scope stays this one SaveHero kill/reload/resave '
            'session, not a campaign or persistence claim.')


def resolve_run():
    """The sealed run dir: active.txt names it; fall back to the single
    candidate holding an artifact seal. Unresolvable (typically a fresh
    checkout without the ignored evidence) returns a sentinel path so the
    caller reports the evidence as absent instead of crashing."""
    active = W36 / 'active.txt'
    if active.exists():
        return W36 / pathlib.PurePosixPath(
            active.read_text().strip().rstrip('/')).name
    if W36.is_dir():
        candidates = [d for d in W36.iterdir()
                      if d.is_dir() and (d / 'artifact-seal.json').is_file()]
        if len(candidates) == 1:
            return candidates[0]
        if len(candidates) > 1:
            raise FileNotFoundError(
                'cannot identify the sealed w36 run under %s: %d sealed '
                'candidates' % (W36, len(candidates)))
    return W36 / 'run-unresolved'


if __name__ == '__main__':
    if '--require' in sys.argv:
        REQUIRE = True
        sys.argv.remove('--require')
    unittest.main(verbosity=2)
