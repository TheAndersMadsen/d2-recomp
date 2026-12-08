#!/usr/bin/env python3
"""Focused Make wiring checks for the accepted wave-62 lanes; text/probe only.

Default mode freezes the build rules and the accepted lane files into a unique
private snapshot under build/w66-focused-registration and proves, with a
harmless command probe (no compiler, no fixture execution):

- both focused targets are .PHONY with exactly the authored fixture
  prerequisites and the exact `$(PYTHON) -B <recipe>` command line;
- the recipe invocation receives exactly the recipe path and a failing probe
  propagates its exit status through make (Error 23, exit 2);
- the registration census classifies all four authored files REGISTERED to
  exactly their targets, not CI-covered;
- `make test` default wiring references neither lane (no aggregate pass);
- the fleet runner classifies both lanes single_pass with fixture-source
  representatives (the W70 build-metadata convention): still auto-discovered
  `--list` defaults, never external/covered, executed exactly once per
  default run;
- the accepted bytes still match the W63/W65 review-sealed SHA256s and the
  landing commits 119e6cc / 5e26aa0 (read-only `git show`, live drift fails).

--execute additionally runs the real recipes' GCC/Clang/ASan+UBSan matrices
serially (each lane self-matrixes; not exercised by this registration task —
root already recorded those matrix passes at these exact bytes).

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
import runpy
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LANES = {
    'test-primary-host': ('tests/astra_wave62/primary_host_recipe.py',
                          'tests/astra_wave62/primary_host_test.c'),
    'test-apple-resource-transfer': (
        'tests/astra_wave62/resource_transfer_recipe.py',
        'tests/astra_wave62/resource_transfer_test.c'),
}
# Accepted bytes: landing commit + review-sealed SHA256 (W65 primary stop
# origin; W63 Apple resource transfer). A lane that drifts from these bytes is
# no longer running the accepted closure and must fail here.
ACCEPTED = {
    'tests/astra_wave62/primary_host_recipe.py': (
        None,
        '4db5d989acf491acb1a682bffca2672d5866f42e1e8418feb36ba4909247c143'),
    'tests/astra_wave62/primary_host_test.c': (
        '5e26aa0',
        'ae6af12af74af2ea4f87ecbdc3f840d9ff0c66b4cf424890781a9b927fe80c2f'),
    'tests/astra_wave62/resource_transfer_recipe.py': (
        '119e6cc',
        '33cd8911dd6399150578f76209153355ffe2eaf6f1728ba8a0a0bf3dcbe0b138'),
    'tests/astra_wave62/resource_transfer_test.c': (
        None,
        'ddcefc7f1af9853b2ce996a4a843aea07462d91c3cc571639eccc4f9890f49ea'),
}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--execute', action='store_true',
                        help='run the real GCC/Clang/sanitizer matrices serially')
    args = parser.parse_args()
    base = ROOT / 'build/w66-focused-registration'
    base.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix='verify-', dir=base))
    snapshot = out / 'source'
    print('RUN=' + str(out), flush=True)
    paths = {'Makefile', 'platform/host/host.mk',
             'tools/check_test_registration.py', 'tools/check_all.sh',
             '.github/workflows/ci.yml', 'tests/glm_wave66/registration_test.py'}
    paths.update(ACCEPTED)
    if args.execute:
        # Import only declarations; the accepted recipes guard main().
        for recipe, _ in LANES.values():
            module = runpy.run_path(str(ROOT / recipe))
            paths.update(map(str, module.get('SOURCES', ())))
            paths.update(map(str, module.get('INPUTS', ())))
        paths.update(('docs/fleet/W62_PRIMARY_HOST.md',
                      'docs/fleet/W63_PRIMARY_HOST_REVIEW.md',
                      'docs/fleet/W65_PRIMARY_ORIGIN_REVIEW.md',
                      'docs/fleet/W62_APPLE_RESOURCE_TRANSFER.md',
                      'docs/fleet/W63_RESOURCE_TRANSFER_REVIEW.md',
                      'tests/astra_wave62/resource_transfer_test.c'))
        for directory in ('runtime/include', 'platform/host', 'platform/apple'):
            paths.update(str(p.relative_to(ROOT))
                         for p in (ROOT / directory).rglob('*.h'))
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
        # Exact rule text: authored fixture prerequisites, exact command line.
        for target, (recipe, test) in LANES.items():
            assert target in phony, target
            assert len(re.findall(r'^%s:(.*)$' % target, text, re.M)) == 1
            rule = re.search(r'^%s:((?:[^\n]*\\\n)*[^\n]*)$' % target,
                             text, re.M).group(1)
            prereqs = sorted(rule.replace('\\', ' ').split())
            assert prereqs == sorted((test, recipe)), (target, prereqs)
            match = re.search(r'^%s:(?:[^\n]*\\\n)*[^\n]*\n' % target,
                              text, re.M)
            body = ''
            for line in text[match.end():].splitlines(keepends=True):
                if not line.startswith('\t'):
                    break
                body += line
            assert body == '\t$(PYTHON) -B %s\n' % recipe, (target, body)
            # Focused opt-in only: the name appears exactly twice in the whole
            # file (.PHONY + its own rule), never in all:/test:/rosters.
            assert text.count(target) == 2, (target, text.count(target))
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
        for target, (recipe, _) in LANES.items():
            output = run(target + '-invoke', [*make, target, python])
            expect = 'PROBE=' + json.dumps(['-B', recipe])
            assert output.count('PROBE=') == 1 and expect in output, output
            run(target + '-failure', [*make, target, python], expected=2,
                extra_env={'PROBE_EXIT': '23'})
            assert 'Error 23' in (out / (target + '-failure.log')).read_text()
            # make -n prints the fully expanded command; nothing executes.
            dry = run(target + '-dry-run', [*make, '-n', target, python])
            assert dry == python_value + ' -B %s\n' % recipe, repr(dry)
        # Census: every authored file REGISTERED to exactly its own target.
        census = run('census', [sys.executable, '-B',
                                'tools/check_test_registration.py', '--json',
                                *[f for _, pair in sorted(LANES.items())
                                  for f in pair]])
        rows = {row['path']: row for row in json.loads(census)['candidates']}
        for target, (recipe, test) in LANES.items():
            for rel in (recipe, test):
                assert rows[rel]['status'] == 'REGISTERED', rows[rel]
                assert rows[rel]['targets'] == [target], rows[rel]
                assert rows[rel]['ci_covered'] is False, rows[rel]
        # Default curated census (live tree, read-only): stays bounded to its
        # published table — the new lanes are registration-derived, not
        # curated entries. The snapshot copy lacks the curated files, so this
        # one check runs against the live root.
        default = run('census-default', [sys.executable, '-B',
                                         'tools/check_test_registration.py',
                                         '--json'], expected=None, cwd=ROOT)
        payload = json.loads(default)
        default_paths = {c['path'] for c in payload['candidates']}
        assert not default_paths & set(rows), default_paths & set(rows)
        print('CENSUS_DEFAULT candidates=%d gaps=%d %s'
              % (len(payload['candidates']), payload['gap_count'],
                 [c['path'] for c in payload['candidates']
                  if c['status'] != 'REGISTERED']), flush=True)
        # Ordinary defaults: `make test` wiring must not reference the lanes.
        ordinary = run('ordinary-test-wiring',
                       [*make, '-n', 'test', python, 'MAKE=true'])
        assert all(recipe not in ordinary for recipe, _ in LANES.values())
        assert all(target not in ordinary for target in LANES)
        # Fleet runner parity (text + probe): since W70 build metadata the
        # runner itself classifies both self-matrixing lanes as single_pass
        # and attributes each summary row to the roster owner of its fixture
        # source (representatives). The lanes stay auto-discovered public
        # targets (--list defaults), never external/covered, and the
        # single_pass rule means a default run executes each lane exactly
        # once (first CC pass) — the lane's internal gcc+clang(+ASan/UBSan)
        # matrix still runs serially inside that one invocation (Makefile
        # wave-66 block, "CC is deliberately ignored").
        runner = (snapshot / 'tools/check_all.sh').read_text()
        public = set(re.findall(r'^(test-[\w-]+):', text, re.M))
        assert set(LANES) <= public, public
        assert re.search(r'^[ \t]+pass_targets = targets if index == 0 else '
                         r'\[t for t in targets if t not in single_pass\]$',
                         runner, re.M), 'single-pass skip rule drifted'
        assert digest(snapshot / 'tools/check_all.sh') == \
            digest(ROOT / 'tools/check_all.sh'), 'runner drifted mid-run'
        # --list on the frozen runner copy: read-only, exits before the
        # runner snapshots anything. Defaults must still auto-discover both
        # lanes; the external opt-ins line must not name them.
        listing = run('runner-list', ['bash', 'tools/check_all.sh', '--list'],
                      cwd=snapshot).splitlines()
        external_line = [line for line in listing
                         if line.startswith('External/data-dependent '
                                            'opt-ins:')]
        assert len(external_line) == 1, external_line
        assert all(target in listing for target in LANES), listing
        assert all(target not in external_line[0] for target in LANES)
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
        assert not set(LANES) & namespace['external'], \
            sorted(namespace['external'])
        assert not set(LANES) & namespace['covered'], \
            sorted(namespace['covered'])
        assert set(LANES) <= set(namespace['defaults']), namespace['defaults']
        for target, (_, fixture) in LANES.items():
            assert namespace['representatives'][target] == fixture, \
                (target, namespace['representatives'][target])
        # Execution count over the runner's default CC passes (gcc, clang),
        # using its own pass_targets rule (asserted verbatim above): each
        # self-matrixing lane is scheduled exactly once per default run.
        executions = []
        for index in range(2):
            pass_targets = namespace['targets'] if index == 0 else \
                [t for t in namespace['targets'] if t not in single_pass]
            executions += pass_targets
        assert all(executions.count(target) == 1 for target in LANES), \
            {target: executions.count(target) for target in LANES}
        print('RUNNER_PARITY %s: single_pass + representatives(fixture '
              'source), not external/covered, in --list defaults, scheduled '
              'exactly once per default run' % sorted(LANES), flush=True)
        if args.execute:
            for target in LANES:
                run(target + '-matrix', [*make, target,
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
