#!/usr/bin/env python3
"""Independent w18 rerun of the w16-network-memory socket memory regressions.

Focused localhost verification only; no game Host/Join or Winsock runtime edits.

  1. Fixed-path rerun: freezes the current socket test closure (winsock_test,
     socket_stub_test, socket_adapter_test) into a unique private snapshot and
     builds/runs all three suites under one compiler, normal and ASan+UBSan.
  2. Pre-fix dynamic proof: the w16 handoff stated the vulnerable-version
     receive failure was only inspected in source, never reproduced. This
     runner compiles the current regressions against the frozen predecessor
     adapter (published w15 hash, no d2r_mem_can_access WRITE preflights) and
     requires the run to FAIL after loopback passed, at a guarded store into a
     write-protected guest page. Two pairings:
       proofA: full predecessor closure + current winsock_test.c
       proofB: current closure with only winsock_adapters.c swapped to the
               predecessor bytes
     controlA builds the untouched predecessor closure with its own test and
     must pass, proving the closure itself is healthy.

Exit codes: 0 all green; 1 fixed regression failed; 2 predecessor snapshot
missing/hash mismatch (proof NOT performed); 3 proof ran but was NOT detected
or the control failed.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
OUT_ROOT = 'build/w18-network-check'
CORE = ('socket_stub_adapters', 'dispatch', 'cpu', 'pe_image', 'winshim',
        'address_space')
SUITES = (('winsock_test', 'tests/astra_wave10/winsock_test.c',
           ['runtime/src/winsock_adapters.c']),
          ('socket_stub_test', 'tests/claude_wave4/socket_stub_test.c', []),
          ('socket_adapter_test', 'tests/glm_wave1/socket_adapter_test.c', []))
EXPECTED_PREFIX_SHA = ('2f6809bdf05003f30421be5aadc2ec430667552cb92b0ca1eea'
                       '56329095df83f')
FLAGS = ['-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
         '-fno-strict-aliasing', '-Iruntime/include']
MARK_HOST = 'host process exchanged bytes'
MARK_CLIENT = 'join process exchanged bytes'
MARK_PASS = 'all checks passed'
MARK_STORE = 'store to read-only page'


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def compile_bin(cc, sanitize, sources, out, cwd, log):
    flags = list(FLAGS)
    if sanitize:
        flags += ['-fno-omit-frame-pointer', '-fsanitize=address,undefined',
                  '-fno-sanitize-recover=all']
    env = dict(os.environ, D2R_WINSOCK_MODE='offline',
               ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
               UBSAN_OPTIONS='halt_on_error=1')
    command = ['nice', '-n', '10', cc, *flags, *sources, '-pthread', '-lm',
               '-o', str(out)]
    with open(log, 'w') as handle:
        subprocess.run(command, cwd=cwd, env=env, stdout=handle,
                       stderr=subprocess.STDOUT, check=True, timeout=300)


def run_suite(binary, cwd, log, unbuffered):
    env = dict(os.environ, D2R_WINSOCK_MODE='offline',
               ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
               UBSAN_OPTIONS='halt_on_error=1')
    with open(log, 'a') as handle:
        try:
            try:
                # stdbuf keeps the abort path's earlier markers visible, but
                # its LD_PRELOAD breaks ASan library ordering under sanitizers.
                command = ['stdbuf', '-o0', str(binary)] if unbuffered \
                    else [str(binary)]
                result = subprocess.run(command, cwd=cwd, env=env,
                                        stdout=handle,
                                        stderr=subprocess.STDOUT, timeout=150)
            except FileNotFoundError:
                result = subprocess.run([str(binary)], cwd=cwd, env=env,
                                        stdout=handle,
                                        stderr=subprocess.STDOUT, timeout=150)
        except subprocess.TimeoutExpired:
            handle.write('network_memory_verify: run timed out\n')
            return 124, Path(log).read_text(errors='replace')
    return result.returncode, Path(log).read_text(errors='replace')


def fixed_rerun(cc, sanitize, out):
    """Freeze the current closure, then build/run the three focused suites."""
    paths = {p.relative_to(ROOT).as_posix()
             for p in (ROOT / 'runtime/include').rglob('*.h')}
    paths |= {f'runtime/src/{name}.c' for name in CORE}
    paths |= {'runtime/src/winsock_adapters.c'}
    for _, src, extra in SUITES:
        paths |= {src, *extra}
    snapshot = Path(tempfile.mkdtemp(prefix='snapshot-', dir=out))
    hashes = {}
    for rel in sorted(paths):
        data = (ROOT / rel).read_bytes()
        target = snapshot / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        hashes[rel] = sha256(data)
    (out / 'inputs.json').write_text(json.dumps(hashes, indent=2) + '\n')
    summary = {'snapshot': snapshot.name, 'cc': cc, 'sanitize': sanitize,
               'suites': {}}
    for name, src, extra in SUITES:
        compile_bin(cc, sanitize,
                    [src, *extra, *(f'runtime/src/{c}.c' for c in CORE)],
                    out / name, snapshot, out / f'{name}.build.log')
        code, text = run_suite(out / name, snapshot, out / f'{name}.run.log',
                               unbuffered=not sanitize)
        passed = code == 0 and MARK_PASS in text
        summary['suites'][name] = {'exit': code, 'pass': passed}
        print(text, end='')
        if not passed:
            raise SystemExit(f'network_memory_verify: {name} FAILED '
                             f'(exit {code}) cc={cc} sanitize={sanitize}; '
                             f'logs: {out}')
    drift = [p for p, digest in hashes.items()
             if not (ROOT / p).exists()
             or sha256((ROOT / p).read_bytes()) != digest]
    (out / 'drift.json').write_text(json.dumps(drift, indent=2) + '\n')
    print('network_memory_verify: source hash drift: '
          + (', '.join(drift) if drift else 'none'))
    return summary, snapshot


def classify_proof(text, code):
    """A detected proof fails only after loopback passed, at a guarded store."""
    loopback = MARK_HOST in text and MARK_CLIENT in text
    if code != 0 and loopback and MARK_STORE in text:
        return 'detected', ('loopback passed, then guarded-store abort '
                            'writing a write-protected guest page')
    if code == 0 and MARK_PASS in text:
        return 'not-detected', 'vulnerable adapter passed the regressions'
    if not loopback:
        return 'inconclusive', 'failed before loopback completed'
    return 'inconclusive', f'unexpected failure (exit {code}) without the store trap'


def load_predecessor(path):
    """Hash-check the frozen predecessor adapter, then lift its closure."""
    adapter = path / 'runtime/src/winsock_adapters.c'
    if not adapter.is_file():
        return None, f'missing {adapter}'
    digest = sha256(adapter.read_bytes())
    if digest != EXPECTED_PREFIX_SHA:
        return None, f'adapter sha256 {digest} != published {EXPECTED_PREFIX_SHA}'
    files = {}
    for rel in sorted(path.rglob('*')):
        keep = rel.is_file() and (
            'runtime' in rel.parts
            or rel.relative_to(path).as_posix()
            == 'tests/astra_wave10/winsock_test.c')
        if keep:
            files[rel.relative_to(path).as_posix()] = rel.read_bytes()
    return {'adapter_sha256': digest, 'files': files}, None


def prepare_proof(proot, predecessor, swap_adapter, current_test, snapshot):
    """Materialize one proof tree; only winsock_test is built from it."""
    proot.mkdir(parents=True)
    if predecessor is not None:
        for rel, data in predecessor['files'].items():
            dest = proot / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
    else:
        for rel in snapshot.rglob('*'):
            if rel.is_file():
                dest = proot / rel.relative_to(snapshot)
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(rel.read_bytes())
    if swap_adapter is not None:
        (proot / 'runtime/src/winsock_adapters.c').write_bytes(swap_adapter)
    if current_test is not None:
        target = proot / 'tests/astra_wave10/winsock_test.c'
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(current_test)


def run_proof(cc, sanitize, proot, label, expect_pass):
    compile_bin(cc, sanitize,
                ['tests/astra_wave10/winsock_test.c',
                 'runtime/src/winsock_adapters.c',
                 *(f'runtime/src/{c}.c' for c in CORE)],
                proot / 'winsock_test', proot, proot / 'winsock_test.build.log')
    code, text = run_suite(proot / 'winsock_test', proot,
                           proot / 'winsock_test.run.log', unbuffered=True)
    print(text, end='')
    record = {'exit': code, 'log': proot.name}
    if expect_pass:
        ok = code == 0 and MARK_PASS in text
        record['result'] = 'pass' if ok else 'unexpected'
        print(f'network_memory_verify: {label}: {record["result"]}'
              + ('' if ok else f' (exit {code}, required PASS)'))
        return record
    kind, why = classify_proof(text, code)
    record['result'], record['why'] = kind, why
    print(f'network_memory_verify: {label}: {kind} — {why}')
    return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', choices=('gcc', 'clang'), default='gcc')
    parser.add_argument('--sanitize', action='store_true')
    parser.add_argument('--prefix-snapshot', type=Path,
                        default=ROOT / 'build/w15-network/snapshot-wxm0tgc1')
    parser.add_argument('--no-proof', action='store_true',
                        help='skip the pre-fix differential and control runs')
    args = parser.parse_args()
    (ROOT / OUT_ROOT).mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(
        prefix=f"{args.cc}{'-san' if args.sanitize else ''}-",
        dir=ROOT / OUT_ROOT))
    print(f'network_memory_verify: outputs: {out}')
    try:
        version = subprocess.run([args.cc, '--version'], capture_output=True,
                                 text=True, timeout=30).stdout
        print('network_memory_verify: cc: ' + version.splitlines()[0])
    except (OSError, subprocess.TimeoutExpired):
        print('network_memory_verify: cc version unavailable')
    fixed, snapshot = fixed_rerun(args.cc, args.sanitize, out)
    results = {'tool': 'w18-network-check', 'outputs': out.name,
               'fixed': fixed, 'proofs': {}}
    if args.no_proof:
        print('network_memory_verify: pre-fix proof skipped by request; '
              'do not claim a dynamic vulnerable-version reproduction')
    elif args.sanitize:
        print('network_memory_verify: pre-fix proof runs are non-sanitized '
              'only in this config; no sanitized vulnerable-version '
              'reproduction is claimed')
    else:
        predecessor, problem = load_predecessor(args.prefix_snapshot)
        if predecessor is None:
            print('network_memory_verify: pre-fix proof UNAVAILABLE: '
                  + problem)
            print('network_memory_verify: the missing pre-fix dynamic proof '
                  'remains missing in this run')
            (out / 'summary.json').write_text(
                json.dumps(results, indent=2) + '\n')
            raise SystemExit(2)
        adapter = (args.prefix_snapshot
                   / 'runtime/src/winsock_adapters.c').read_bytes()
        current_test = (ROOT
                        / 'tests/astra_wave10/winsock_test.c').read_bytes()
        results['proofs']['predecessor_adapter_sha256'] = \
            predecessor['adapter_sha256']
        specs = (
            ('proofA-predecessor-closure-current-regressions',
             predecessor['files'], None, current_test, False),
            ('proofB-current-closure-predecessor-adapter', None, adapter,
             current_test, False),
            ('controlA-predecessor-closure-own-test',
             predecessor['files'], None, None, True),
        )
        for label, files, swap, test, expect_pass in specs:
            proot = out / label
            prepare_proof(proot, ({'files': files} if files else None),
                          swap, test, snapshot)
            results['proofs'][label] = run_proof(
                args.cc, args.sanitize, proot, label, expect_pass)
    (out / 'summary.json').write_text(json.dumps(results, indent=2) + '\n')
    bad = [k for k, v in results['proofs'].items()
           if isinstance(v, dict) and v['result'] not in ('detected', 'pass')]
    if bad:
        raise SystemExit(3)


if __name__ == '__main__':
    main()
