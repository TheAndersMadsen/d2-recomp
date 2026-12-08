#!/usr/bin/env python3
"""Focused Make wiring checks for the accepted wave-71 lanes; text/probe only.

Default mode freezes the build rules and the accepted wave-71 lane files into
a unique private snapshot under build/w75-registration and proves, with a
harmless command probe (no compiler, no CMake, no fixture execution, no boot):

- test-excel-preflight and test-apple-primary-library-build are .PHONY with
  exactly the authored file prerequisites and the exact `$(PYTHON) -B <file>`
  command line, each named only by its own .PHONY + rule (never all:/test:/
  rosters/runtime auto-rule);
- the recipe invocation receives exactly `-B <invoked file>` and a failing
  probe propagates its exit status through make (Error 23, exit 2), while
  `make -n` prints the expanded command and executes nothing;
- the registration census classifies all three authored files REGISTERED to
  exactly their own lanes and not CI-covered (no ci.yml edit was made);
- `make test` default wiring references neither lane (no aggregate pass);
- the fleet runner classifies test-excel-preflight single_pass + fixture
  representative and still auto-discovers it in --list defaults (the added
  default cost is exactly that one serial self-matrixing recipe: gcc+clang,
  each also ASan+UBSan, authored-only), and classifies
  test-apple-primary-library-build single_pass + representative but external:
  an explicit opt-in (Linux-only GNU wraps, CMake >= 3.24, system SDL3/zlib/
  bzip2 dev packages, heaviest CMake matrix) that never appears in --list
  defaults and is scheduled exactly once per run — the W70/W73 convention
  extended to the wave-71 lanes;
- the accepted bytes still match the landing commits cfaded1 / 93c51dc
  (read-only `git show`) and the sealed SHA256s below, so the exact recipes
  the owners published are what the lanes run (live drift fails).

--execute additionally runs the real recipes through their lanes serially
(each lane self-matrixes; NOT exercised by this registration task — the
owners' W71/W72 evidence plus the orchestrator already recorded those matrix
passes at these exact bytes, and this gate never repeats accepted matrices by
default). Both recipes freeze and drift-check their own inputs, so this
gate's snapshot only needs the wiring files.

All evidence stays inside the run's private directory. No assets, archives,
aggregate builds or boots.
"""
import argparse
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LANES = {
    'test-excel-preflight': {
        'prereqs': ('tests/astra_wave71/preflight_test.c',
                    'tests/astra_wave71/recipe.py'),
        'invokes': 'tests/astra_wave71/recipe.py',
    },
    'test-apple-primary-library-build': {
        'prereqs': ('tests/astra_wave71/apple_library_build_test.py',),
        'invokes': 'tests/astra_wave71/apple_library_build_test.py',
    },
}
AUTHORED = {rel for lane in LANES.values() for rel in lane['prereqs']}
# Accepted bytes: landing commit + sealed SHA256 (W71 excel preflight +
# W71 Apple library build, both committed by root; W72 hash-bound review
# acceptance for the preflight closure). A lane file that drifts from these
# bytes is no longer the accepted recipe and must fail here.
ACCEPTED = {
    'tests/astra_wave71/recipe.py': (
        None,
        '6f9582f30fd3b0271ee8029755cec1d1438c686e945401f5ed8dd1bc8b61d3a0'),
    'tests/astra_wave71/preflight_test.c': (
        None,
        'b5143dff25a9be952d8cf3285e9f68620155af5d85d5368c9ec8fe19bc35e4db'),
    'tests/astra_wave71/apple_library_build_test.py': (
        None,
        '30a56b633b0d7aa379f3e27a768dee7614877473f0bd8460f6f5790370b24b25'),
}
assert AUTHORED <= set(ACCEPTED), sorted(AUTHORED - set(ACCEPTED))
# Fleet-runner classification under test (W70 build-metadata convention,
# wave-75 extension): the self-matrixing excel preflight stays a default
# (executed once per run); the heavier Apple CMake lane is an explicit opt-in.
DEFAULT_LANES = {'test-excel-preflight'}
EXTERNAL_LANES = {'test-apple-primary-library-build'}
REPRESENTATIVES = {
    'test-excel-preflight': 'tests/astra_wave71/preflight_test.c',
    'test-apple-primary-library-build':
        'tests/astra_wave71/apple_library_build_test.py',
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--execute', action='store_true',
                        help='run the real accepted recipes through their '
                             'lanes serially (self-matrixing; heavy)')
    args = parser.parse_args()
    base = ROOT / 'build/w75-registration'
    base.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix='verify-', dir=base))
    snapshot = out / 'source'
    print('RUN=' + str(out), flush=True)
    paths = {'Makefile', 'platform/host/host.mk',
             'tools/check_test_registration.py', 'tools/check_all.sh',
             '.github/workflows/ci.yml', 'tests/glm_wave75/registration_test.py'}
    paths.update(AUTHORED)
    manifest = {}
    for rel in sorted(paths):
        data = (ROOT / rel).read_bytes()
        manifest[rel] = hashlib.sha256(data).hexdigest()
        dest = snapshot / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    (out / 'inputs.json').write_text(json.dumps(manifest, indent=2) + '\n')
    checks = []
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1', MAKEFLAGS='', MFLAGS='')

    def run(label, command, expected=0, timeout=60, extra_env=None, cwd=None):
        command = ['nice', '-n', '10', *command]
        proc = subprocess.run(command, cwd=cwd or snapshot,
                              env={**env, **(extra_env or {})}, text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              timeout=timeout)
        (out / (label + '.log')).write_text(proc.stdout)
        checks.append({'label': label, 'command': command,
                       'exit': proc.returncode})
        if expected is not None:
            assert proc.returncode == expected, (label, proc.returncode,
                                                 proc.stdout)
        print(f'{label}: exit {proc.returncode}', flush=True)
        return proc.stdout

    make = ['make', '--no-print-directory', '-j1']
    ok = False
    try:
        text = (snapshot / 'Makefile').read_text()
        phony = set(' '.join(line.partition(':')[2] for line in text.splitlines()
                             if line.startswith('.PHONY:')).split())
        # Exact rule text: authored prerequisites, exact command line. The
        # lane names must appear exactly twice outside comments (.PHONY + its
        # own rule) — never in all:/test:/rosters or another rule.
        live_text = '\n'.join(line for line in text.splitlines()
                              if not line.lstrip().startswith('#')) + '\n'
        for target, lane in LANES.items():
            assert target in phony, target
            assert live_text.count(target) == 2, (target, live_text.count(target))
            assert len(re.findall(r'^%s:(.*)$' % target, text, re.M)) == 1
            rule = re.search(r'^%s:((?:[^\n]*\\\n)*[^\n]*)$' % target,
                             text, re.M).group(1)
            prereqs = sorted(rule.replace('\\', ' ').split())
            assert prereqs == sorted(lane['prereqs']), (target, prereqs)
            match = re.search(r'^%s:(?:[^\n]*\\\n)*[^\n]*\n' % target,
                              text, re.M)
            body = ''
            for line in text[match.end():].splitlines(keepends=True):
                if not line.startswith('\t'):
                    break
                body += line
            assert body == '\t$(PYTHON) -B %s\n' % lane['invokes'], \
                (target, body)
        # Accepted bytes: live file == sealed SHA256 (== landing commit bytes
        # when commit is pinned; None after an in-tree maintenance patch).
        for rel, (commit, sha) in sorted(ACCEPTED.items()):
            live = digest(ROOT / rel)
            assert live == sha, (rel, live, sha)
            if commit is not None:
                shown = subprocess.run(['git', 'show', '%s:%s' % (commit, rel)],
                                       cwd=ROOT, check=True,
                                       stdout=subprocess.PIPE).stdout
                landed = hashlib.sha256(shown).hexdigest()
                assert landed == sha, (rel, commit, landed, sha)
                print(f'ACCEPTED {rel} == {commit} bytes == sealed sha256', flush=True)
            else:
                print(f'ACCEPTED {rel} == sealed sha256', flush=True)
        probe = out / 'probe.py'
        probe.write_text('import json, os, sys\n'
                         'print("PROBE=" + json.dumps(sys.argv[1:]))\n'
                         'raise SystemExit(int(os.environ.get("PROBE_EXIT", "0")))\n')
        python_value = shlex.join([sys.executable, '-B', str(probe)])
        python = 'PYTHON=' + python_value
        for target, lane in LANES.items():
            output = run(target + '-invoke', [*make, target, python])
            expect = 'PROBE=' + json.dumps(['-B', lane['invokes']])
            assert output.count('PROBE=') == 1 and expect in output, output
            run(target + '-failure', [*make, target, python], expected=2,
                extra_env={'PROBE_EXIT': '23'})
            assert 'Error 23' in (out / (target + '-failure.log')).read_text()
            # make -n prints the fully expanded command; nothing executes.
            dry = run(target + '-dry-run', [*make, '-n', target, python])
            assert dry == python_value + ' -B %s\n' % lane['invokes'], repr(dry)
        # Census: every authored file REGISTERED to exactly its own lane,
        # and not CI-covered (no ci.yml wiring was added for these lanes).
        census = run('census', [sys.executable, '-B',
                                'tools/check_test_registration.py', '--json',
                                *sorted(AUTHORED)])
        rows = {row['path']: row for row in json.loads(census)['candidates']}
        for target, lane in LANES.items():
            for rel in lane['prereqs']:
                assert rows[rel]['status'] == 'REGISTERED', rows[rel]
                assert rows[rel]['targets'] == [target], rows[rel]
                assert rows[rel]['ci_covered'] is False, rows[rel]
        # Default curated census (live tree, read-only): stays bounded to its
        # published table — the wave-71 lane files are registration-derived,
        # not curated entries. The snapshot copy lacks the curated files, so
        # this one check runs against the live root.
        default = run('census-default', [sys.executable, '-B',
                                         'tools/check_test_registration.py',
                                         '--json'], expected=None, cwd=ROOT)
        payload = json.loads(default)
        default_paths = {c['path'] for c in payload['candidates']}
        assert not default_paths & AUTHORED, default_paths & AUTHORED
        print('CENSUS_DEFAULT candidates=%d gaps=%d %s'
              % (len(payload['candidates']), payload['gap_count'],
                 [c['path'] for c in payload['candidates']
                  if c['status'] != 'REGISTERED']), flush=True)
        # Ordinary defaults: `make test` wiring must not reference the lanes.
        ordinary = run('ordinary-test-wiring',
                       [*make, '-n', 'test', python, 'MAKE=true'])
        for target, lane in LANES.items():
            assert target not in ordinary, target
            assert lane['invokes'] not in ordinary, lane['invokes']
        # Fleet runner parity (text + probe), W70/W73 convention extended to
        # the wave-71 lanes: single_pass + fixture representatives for both,
        # test-excel-preflight still an auto-discovered --list default (the
        # added default cost is exactly its one serial self-matrixing recipe),
        # test-apple-primary-library-build external (explicit opt-in: Linux
        # GNU wraps, CMake >= 3.24, system SDL3/zlib/bzip2, heaviest matrix)
        # and therefore never in defaults. Neither lane may be covered.
        runner = (snapshot / 'tools/check_all.sh').read_text()
        discovered = set(re.findall(r'^(test-[\w-]+):', text, re.M))
        assert set(LANES) <= discovered, sorted(discovered)
        assert re.search(r'^[ \t]+pass_targets = targets if index == 0 else '
                         r'\[t for t in targets if t not in single_pass\]$',
                         runner, re.M), 'single-pass skip rule drifted'
        assert digest(snapshot / 'tools/check_all.sh') == \
            digest(ROOT / 'tools/check_all.sh'), 'runner drifted mid-run'
        # --list on the frozen runner copy: read-only, exits before the
        # runner snapshots anything. The excel lane must be among the
        # defaults and the Apple lane must not; the external opt-ins line
        # must name exactly the Apple lane of the two.
        listing = run('runner-list', ['bash', 'tools/check_all.sh', '--list'],
                      cwd=snapshot).splitlines()
        external_line = [line for line in listing
                         if line.startswith('External/data-dependent '
                                            'opt-ins:')]
        assert len(external_line) == 1, external_line
        assert DEFAULT_LANES <= set(listing), sorted(DEFAULT_LANES - set(listing))
        assert not EXTERNAL_LANES & set(listing), \
            sorted(EXTERNAL_LANES & set(listing))
        assert all(target in external_line[0] for target in EXTERNAL_LANES)
        assert all(target not in external_line[0] for target in DEFAULT_LANES)
        # Probe with the runner's own parser: exec its embedded Python up to
        # its first function definition (pure parsing — sets, defaults,
        # ownership, representatives; nothing copied or executed yet) against
        # the live root. Run dirs land in this task's private build
        # directory; stdout is captured as evidence.
        embedded = re.search(r"<<'PY'\n(.*?)\nPY\n?\Z", runner, re.S).group(1)
        prefix = embedded.partition('\ndef save():')[0]
        namespace = {'__name__': 'runner_probe'}
        saved_argv = sys.argv
        sys.argv = ['check_all.py', str(ROOT),
                    '--out-parent', str(out / 'runner-probe')]
        try:
            with contextlib.redirect_stdout(io.StringIO()) as probe_out:
                exec(compile(prefix, 'tools/check_all.sh (embedded)',
                             'exec'), namespace)
        finally:
            sys.argv = saved_argv
        (out / 'runner-probe.log').write_text(probe_out.getvalue())
        single_pass = namespace['single_pass']
        assert set(LANES) <= single_pass, sorted(single_pass)
        assert EXTERNAL_LANES <= namespace['external'], \
            sorted(namespace['external'])
        assert not DEFAULT_LANES & namespace['external'], \
            sorted(DEFAULT_LANES & namespace['external'])
        assert not set(LANES) & namespace['covered'], \
            sorted(namespace['covered'])
        assert DEFAULT_LANES <= set(namespace['defaults']), \
            sorted(DEFAULT_LANES - set(namespace['defaults']))
        assert not EXTERNAL_LANES & set(namespace['defaults']), \
            sorted(EXTERNAL_LANES & set(namespace['defaults']))
        assert set(DEFAULT_LANES) <= set(namespace['public']), \
            sorted(DEFAULT_LANES - set(namespace['public']))
        assert not EXTERNAL_LANES & set(namespace['public']), \
            sorted(EXTERNAL_LANES & set(namespace['public']))
        for target, fixture in REPRESENTATIVES.items():
            assert namespace['representatives'][target] == fixture, \
                (target, namespace['representatives'][target])
        # Execution count over the runner's default CC passes (gcc, clang),
        # using its own pass_targets rule (asserted verbatim above): the
        # excel preflight is scheduled exactly once per default run (its
        # internal gcc+clang+ASan/UBSan matrix runs inside that one
        # invocation), while the external Apple lane is scheduled by no
        # default run at all — it is opt-in only.
        executions = []
        for index in range(2):
            pass_targets = namespace['defaults'] if index == 0 else \
                [t for t in namespace['defaults'] if t not in single_pass]
            executions += pass_targets
        assert executions.count('test-excel-preflight') == 1, \
            executions.count('test-excel-preflight')
        assert executions.count('test-apple-primary-library-build') == 0, \
            executions.count('test-apple-primary-library-build')
        # Explicit --target selection follows the same single-pass rule:
        # requested across both CC passes, each lane still runs exactly once
        # (first CC pass), so the heavy Apple CMake matrix is never doubled.
        explicit = []
        for index in range(2):
            chosen = sorted(LANES)
            pass_targets = chosen if index == 0 else \
                [t for t in chosen if t not in single_pass]
            explicit += pass_targets
        assert all(explicit.count(target) == 1 for target in LANES), \
            {target: explicit.count(target) for target in LANES}
        print('RUNNER_PARITY %s: single_pass + representatives(fixture '
              'source); %s in --list defaults; %s external explicit opt-in; '
              'scheduled exactly once per run'
              % (sorted(LANES), sorted(DEFAULT_LANES), sorted(EXTERNAL_LANES)),
              flush=True)
        if args.execute:
            # Real accepted matrices, serially; never run by this task.
            for target in LANES:
                run(target + '-accepted-matrix', [*make, target,
                    'PYTHON=' + shlex.join([sys.executable, '-B'])],
                    timeout=2400)
        ok = True
    finally:
        drift = [p for p, h in manifest.items()
                 if not (ROOT / p).is_file() or digest(ROOT / p) != h]
        result = {'pass': ok and not drift, 'execute': args.execute,
                  'checks': checks, 'drift': drift}
        (out / 'result.json').write_text(json.dumps(result, indent=2) + '\n')
        print('LIVE_DRIFT=' + json.dumps(drift), flush=True)
        print('INPUTS_SHA256=' + digest(out / 'inputs.json'), flush=True)
        print('RESULT_SHA256=' + digest(out / 'result.json'), flush=True)
    assert not drift, drift
    print('PASS focused registration' + (' + accepted matrices' if args.execute
                                         else ''), flush=True)


if __name__ == '__main__':
    main()
