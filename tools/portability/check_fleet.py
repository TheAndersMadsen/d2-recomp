#!/usr/bin/env python3
"""Run the fleet Make gate in an isolated source copy, without git writes.

Private game data and canonical build/game are deliberately not copied.
Each invocation snapshots current working-tree sources, including uncommitted
owner changes, then runs make poc test runtime at -j3 in that snapshot.
"""
import hashlib
import json
import os
import signal
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ABI_HANDOFF = Path('build/glm-wave1/abi_contracts/verified_contracts.json')


def main():
    # Predecessor snapshots live under build/ios-portability; the wave12 owner
    # writes under build/w12-portability. Both are ignored.
    parent = ROOT / 'build/w12-portability'
    parent.mkdir(parents=True, exist_ok=True)
    dest = Path(tempfile.mkdtemp(prefix='fleet-', dir=parent))
    os.nice(10)
    for name in ('Makefile', 'runtime', 'platform', 'tools', 'tests', 'metadata', 'third_party', 'assets', 'docs'):
        source = ROOT / name
        if source.is_dir():
            shutil.copytree(source, dest / name, ignore=shutil.ignore_patterns('__pycache__', '.git', '*.pyc'))
        else:
            shutil.copy2(source, dest / name)
    # Existing generated ABI facts are public metadata, not game bytes.
    handoff = ABI_HANDOFF
    handoff_present = (ROOT / handoff).is_file()
    if handoff_present:
        (dest / handoff).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / handoff, dest / handoff)
    else:
        # Classify the missing fixture instead of leaving silent skips.
        print('FIXTURES: abi_handoff:MISSING (some generated-contract checks will skip)', flush=True)
    files = sorted(p for p in dest.rglob('*') if p.is_file())
    manifest = {str(p.relative_to(dest)): hashlib.sha256(p.read_bytes()).hexdigest() for p in files}
    (dest / 'source-manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    command = ['make', '-j3', 'poc', 'test', 'runtime']
    print('snapshot:', dest, flush=True)
    with (dest / 'make.log').open('w') as log:
        proc = subprocess.Popen(command, cwd=dest, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            code = proc.wait(timeout=600)
        except subprocess.TimeoutExpired:
            # Only the private session created above, never shared fleet jobs.
            os.killpg(proc.pid, signal.SIGTERM)
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()
            log.write('\nPORTABILITY: isolated Make gate timed out after 600s\n')
            code = 124
    print(f"make -j3 poc test runtime: exit {code}; log {dest / 'make.log'}", flush=True)
    (dest / 'result.json').write_text(json.dumps(dict(
        command=command, returncode=code,
        fixtures=dict(abi_handoff_present=handoff_present, abi_handoff_copied=handoff_present),
        snapshot=str(dest)), indent=2) + '\n')
    return code


if __name__ == '__main__':
    raise SystemExit(main())
