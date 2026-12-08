#!/usr/bin/env python3
"""Run existing generator/certificate regressions in a private frozen tree.

Use nice -n 10. Compilers and suites run strictly serially. No game inputs.
"""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PARENT = ROOT / 'build/w78-excel-routing'
SUITES = ['tools/recomp/test_build_game.py',
          'tests/astra_wave41/test_cooperative_certificates.py',
          'tests/astra_wave42/test_certificate_review.py']


def main():
    PARENT.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='existing-', dir=PARENT))
    files = (list((ROOT/'tools/recomp').glob('*.py')) +
             list((ROOT/'runtime/include/d2r').glob('*.h')) +
             [ROOT/'runtime/src'/n for n in ('cpu.c', 'address_space.c',
                                           'dispatch.c', 'pe_image.c')] +
             [ROOT/'metadata/win32-import-contracts.json'] +
             [ROOT/s for s in SUITES])
    manifest = {}
    for source in files:
        relative = source.relative_to(ROOT)
        dest = run/relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        data = source.read_bytes()
        dest.write_bytes(data)
        manifest[str(relative)] = hashlib.sha256(data).hexdigest()
    (run/'manifest.json').write_text(json.dumps(manifest, indent=2, sort_keys=True)+'\n')
    (run/'tmp').mkdir()
    env = {**os.environ, 'PYTHONDONTWRITEBYTECODE': '1', 'TMPDIR': str(run/'tmp')}
    print('Evidence: '+str(run.relative_to(ROOT)), flush=True)
    for cc in ('gcc', 'clang'):
        if not shutil.which(cc):
            raise RuntimeError('required compiler missing: '+cc)
        for suite in SUITES:
            log = run/(cc+'-'+Path(suite).stem+'.log')
            with log.open('w') as stream:
                result = subprocess.run(['python3', '-B', str(run/suite)],
                    cwd=run, env={**env, 'CC': cc}, stdout=stream,
                    stderr=subprocess.STDOUT, timeout=180)
            text = log.read_text()
            summary = [line for line in text.splitlines()
                       if line.startswith('Ran ') or line == 'OK']
            print(f'{cc} {suite}: rc={result.returncode}; '+ '; '.join(summary), flush=True)
            if result.returncode:
                print(text[-6000:])
                return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
