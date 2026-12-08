#!/usr/bin/env bash
# Private snapshots also isolate legacy Python tests with hard-coded build/ paths.
set -euo pipefail
repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
exec nice -n 10 python3 - "$repo_root" "$@" <<'PY'
import argparse
import datetime as dt
import fnmatch
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import time

root = Path(sys.argv[1]).resolve()
ap = argparse.ArgumentParser(description='Isolated gcc/clang fleet suite; failures never stop subsequent targets.')
ap.add_argument('--cc', action='append', help='Compiler (repeatable); default gcc and clang')
ap.add_argument('--target', action='append', help='Make target (repeatable); default full synthetic suite')
ap.add_argument('--jobs', type=int, choices=(1, 2, 3), default=3)
ap.add_argument('--timeout', type=int, default=900, help='Seconds per target, including compilation')
ap.add_argument('--cmake', default=os.environ.get('CMAKE', 'cmake'), help='CMake executable; ctest must be adjacent or on PATH')
ap.add_argument('--baseline', default=None, metavar='DIR',
                help='Earlier run directory for source/fixture hash-drift report '
                     '(default: newest other run under the output parent)')
ap.add_argument('--out-parent', default='build/build-steward-wave11', metavar='DIR',
                help='Directory that receives this run (default: %(default)s)')
ap.add_argument('--no-sanitize', action='store_true')
ap.add_argument('--probe', action='store_true', help='Also run private entry probe against boot-lead library')
ap.add_argument('--list', action='store_true', help='List default targets without building')
args = ap.parse_args(sys.argv[2:])
if args.timeout <= 0:
    ap.error('--timeout must be positive')
make_text = (root / 'Makefile').read_text() + '\n' + (root / 'platform/host/host.mk').read_text()
# Include every public synthetic Make test; external oracle/data targets are
# explicit opt-ins. test-apple-primary-library-build (wave-71 Apple primary
# host library build, docs/fleet/W71_APPLE_LIBRARY_BUILD.md) joins them as an
# explicit opt-in on purpose: it is Linux-only (GNU ld wraps), needs CMake
# >= 3.24 plus system SDL3/zlib/bzip2 dev packages, and runs the heaviest
# registered CMake matrix (two compilers, four configure/build graphs plus
# the authored consumer) — never a --list default, still single-passed when
# explicitly requested (Makefile wave-75 block).
external = {'test-shift', 'test-integer-flags', 'test-integer-flags-unicorn',
            'test-kernel32-sync-tsan', 'test-cine-real-sanitize',
            'test-apple-primary-library-build'}
public = sorted(set(re.findall(r'^(test-[\w-]+):', make_text, re.M)) - external)
# These already execute inside the core aggregates; avoid rerunning their work.
covered = set(re.search(r'^RUNTIME_EXTRA_TARGETS := (.+)$', make_text, re.M).group(1).split())
covered.update(('test-boot-tools', 'test-host-input', 'test-gdi-host-bridge', 'test-user32-host-input', 'test-cine', 'test-x87'))
# Self-matrixing targets compile and execute every supported compiler inside
# one invocation — the wave-38 cooperative-exit gate freezes its source
# closure and internally builds and runs its probe plus both legacy lanes
# under gcc AND clang, the accepted wave-62 recipes (test-primary-host,
# test-apple-resource-transfer) likewise run their own gcc+clang (+ASan/UBSan)
# matrix serially inside one invocation and deliberately ignore CC (Makefile
# wave-66 block), and the accepted wave-71 recipes (test-excel-preflight,
# test-apple-primary-library-build) do the same — excel preflight with its
# gcc+clang each plus ASan+UBSan compile/run lanes, the Apple library build
# with its two-compiler CMake library graph (Makefile wave-75 block). The
# default run executes each exactly once (first CC pass) so an internal
# two-compiler aggregate is never duplicated; explicit --target runs follow
# the same rule.
single_pass = {'test-cooperative-exit', 'test-primary-host',
               'test-apple-resource-transfer', 'test-excel-preflight',
               'test-apple-primary-library-build'}
defaults = ['poc', 'test', 'runtime', 'host', 'cine'] + [t for t in public if t not in covered]
if not args.no_sanitize:
    defaults.append('runtime-sanitize')
else:
    defaults = [t for t in defaults if not t.endswith('-sanitize')]
targets = args.target or defaults
if args.list:
    print('\n'.join(targets))
    print('External/data-dependent opt-ins: ' + ', '.join(sorted(external)))
    raise SystemExit(0)
for target in targets:
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]*', target):
        ap.error('targets must be public names, not paths/options: ' + target)
parent = root / args.out_parent
parent.mkdir(parents=True, exist_ok=True)
run = Path(tempfile.mkdtemp(prefix=dt.datetime.now(dt.timezone.utc).strftime('%Y%m%dT%H%M%SZ-'), dir=parent))
print('RUN ' + str(run), flush=True)
rows = []
drift = None

# Ownership is read from the current rosters, including brace/glob path
# patterns. Later waves supersede earlier claims on the same path (checked
# per path, newest wave first). Wave 11 rosters use "- **owner** (model):
# paths; ..."; the wave-10 table layout stays supported as a fallback. Waves
# 16+ use "## owner (model)" headings with an "Owned:"/"Owns:" line.
# EXCEPT/except clauses drop their trailing paths from that owner (the
# excluding agent's own entry lists them). Per the fleet protocol every
# rostered agent also owns docs/fleet/{status,outbox}/<agent>.md.
def expand_braces(pattern):
    match = re.search(r'\{([^{}]*)\}', pattern)
    if not match:
        return [pattern]
    return [out for part in match[1].split(',')
            for out in expand_braces(pattern[:match.start()] + part + pattern[match.end():])]

def split_outside_braces(token):
    """Split a raw token on commas that are not inside {...} alternatives."""
    parts, depth, start = [], 0, 0
    for index, char in enumerate(token):
        if char == '{':
            depth += 1
        elif char == '}':
            depth -= 1
        elif char == ',' and depth == 0:
            parts.append(token[start:index])
            start = index + 1
    parts.append(token[start:])
    return [part.strip() for part in parts if part.strip()]

def roster_entries(roster):
    """(owner, owned-text) pairs from one roster file, or []."""
    entries = []
    if roster.name in ('FLEET_WAVE15.md', 'FLEET_WAVE16.md',
                       'FLEET_WAVE17.md', 'FLEET_WAVE18.md',
                       'FLEET_WAVE19.md', 'FLEET_WAVE20.md',
                       'FLEET_WAVE21.md', 'FLEET_WAVE22.md',
                       'FLEET_WAVE23.md', 'FLEET_WAVE24.md',
                       'FLEET_WAVE25.md', 'FLEET_WAVE26.md',
                       'FLEET_WAVE27.md', 'FLEET_WAVE28.md',
                       'FLEET_WAVE29.md', 'FLEET_WAVE30.md',
                       'FLEET_WAVE31.md', 'FLEET_WAVE32.md',
                       'FLEET_WAVE33.md', 'FLEET_WAVE34.md',
                       'FLEET_WAVE35.md', 'FLEET_WAVE36.md',
                       'FLEET_WAVE37.md', 'FLEET_WAVE38.md',
                       'FLEET_WAVE39.md', 'FLEET_WAVE40.md',
                       'FLEET_WAVE41.md', 'FLEET_WAVE42.md',
                       'FLEET_WAVE43.md', 'FLEET_WAVE44.md'):
        owner = None
        for line in roster.read_text().splitlines():
            # Waves 16-29 use "## owner (model)" headings; the wave-24 roster
            # additionally lists successor owners under "### owner (model)".
            heading = re.match(r'^#{2,3} ([\w-]+) \(\w+\)\s*$', line)
            if heading:
                owner = heading[1]
                continue
            owned = re.match(r'^Own(?:ed|s):\s*(.+)$', line)
            if owned and owner:
                entries.append((owner, owned[1]))
    else:
        for line in roster.read_text().splitlines():
            match = re.match(r'^- \*\*([\w-]+)\*\* \(\w+\):\s*(.+)$', line)
            if match:
                entries.append((match.group(1), match.group(2)))
    return entries

def parse_owned(entries):
    """((pattern, owner) pairs, excepted (owner, pattern) pairs) for one roster."""
    pairs, excluded = [], set()
    for owner, text in entries:
        directory = ''
        for segment in text.split(';'):
            halves = re.split(r'\bEXCEPT\b|\bexcept\b', segment, maxsplit=1)
            for clause, excluded_flag in ((halves[0], False), *zip(halves[1:], [True] * (len(halves) - 1))):
                for match in re.finditer(r'(?:[\w.*{}?,+-]+/)+[\w.*{}?,+-]+|(?<![\w/])[\w*{}?,+-]+\.(?:c|h|py|json|toml|md)\b|(?<![\w/])Makefile', clause):
                    # A token directly followed by '/' in the roster text is a
                    # directory claim ("tools/xcheck/ (only if necessary)").
                    raw = match.group()
                    if match.end() < len(clause) and clause[match.end()] == '/':
                        raw += '/'
                    for part in split_outside_braces(raw.rstrip('.,;')):
                        if '/' in part:
                            directory = part.rsplit('/', 1)[0] + '/'
                        elif part != 'Makefile':
                            part = directory + part
                        else:
                            directory = ''
                        for pattern in expand_braces(part):
                            if excluded_flag:
                                # Concrete paths named after EXCEPT never attribute to
                                # this owner, even via an earlier directory prefix.
                                excluded.add((owner, pattern))
                                continue
                            pairs.append((pattern, owner))
                            # A roster segment mentioning '+ headers' owns the matching
                            # runtime headers for the runtime/src/*.c files it lists.
                            if '+ headers' in clause and pattern.startswith('runtime/src/') and pattern.endswith('.c'):
                                pairs.append(('runtime/include/d2r/' + Path(pattern).stem.removesuffix('_test') + '.h', owner))
    return pairs, excluded

wave_files = ('docs/FLEET_WAVE11.md', 'docs/FLEET_WAVE15.md',
              'docs/FLEET_WAVE16.md', 'docs/FLEET_WAVE17.md',
              'docs/FLEET_WAVE18.md', 'docs/FLEET_WAVE19.md',
              'docs/FLEET_WAVE20.md', 'docs/FLEET_WAVE21.md',
              'docs/FLEET_WAVE22.md', 'docs/FLEET_WAVE23.md',
              'docs/FLEET_WAVE24.md', 'docs/FLEET_WAVE25.md',
              'docs/FLEET_WAVE26.md', 'docs/FLEET_WAVE27.md',
              'docs/FLEET_WAVE28.md', 'docs/FLEET_WAVE29.md',
              'docs/FLEET_WAVE30.md', 'docs/FLEET_WAVE31.md',
              'docs/FLEET_WAVE32.md', 'docs/FLEET_WAVE33.md',
              'docs/FLEET_WAVE34.md', 'docs/FLEET_WAVE35.md',
              'docs/FLEET_WAVE36.md', 'docs/FLEET_WAVE37.md',
              'docs/FLEET_WAVE38.md', 'docs/FLEET_WAVE39.md',
              'docs/FLEET_WAVE40.md', 'docs/FLEET_WAVE41.md',
              'docs/FLEET_WAVE42.md')
ownership = []      # (wave_index, pattern, owner); higher wave_index wins per path
excepted = set()
for wave_index, roster_name in enumerate(wave_files):
    roster = root / roster_name
    if not roster.is_file():
        continue
    pairs, excluded = parse_owned(roster_entries(roster))
    excepted.update(excluded)
    ownership.extend((wave_index, pattern, owner) for pattern, owner in pairs)
if not ownership:
    entries = []
    for line in (root / 'docs/FLEET_WAVE10.md').read_text().splitlines():
        cells = [cell.strip() for cell in line.split('|')]
        if len(cells) >= 6 and cells[1].startswith('**'):
            entries.append((cells[1].strip('*'), cells[3]))
    pairs, excluded = parse_owned(entries)
    excepted.update(excluded)
    ownership.extend((-1, pattern, owner) for pattern, owner in pairs)
# Fleet protocol: each rostered agent owns its own status/outbox files.
for agent in sorted({owner for _, _, owner in ownership}):
    for kind in ('status', 'outbox'):
        ownership.append((len(wave_files), 'docs/fleet/%s/%s.md' % (kind, agent), agent))
wave_count = len(wave_files) + 1

def owners_for(path):
    for wave_index in range(wave_count - 1, -1, -1):
        found = {owner for w, pattern, owner in ownership
                 if w == wave_index and
                 (fnmatch.fnmatchcase(path, pattern) or
                  (pattern.endswith('/') and path.startswith(pattern)))}
        found -= {owner for owner, pattern in excepted
                  if fnmatch.fnmatchcase(path, pattern)}
        if found:
            return sorted(found)
    return ['orchestrator/unassigned']

# Representative files establish the lead owner; logs additionally attribute diagnostics.
representatives = {
    'poc': 'tools/recomp/pcodelift.py', 'test': 'Makefile',
    'runtime': 'Makefile', 'runtime-sanitize': 'Makefile',
    'host': 'platform/host/host_main.c', 'cine': 'platform/host/cine_ffmpeg.c',
    'test-recomp': 'tools/recomp/pcodelift.py', 'test-x87': 'tools/recomp/pcodelift.py',
    'test-threads': 'runtime/src/winshim.c', 'test-fp80': 'runtime/src/fp80.c',
    'test-sockets': 'runtime/src/socket_stub_adapters.c',
    'test-winsock': 'runtime/src/winsock_adapters.c',
    'test-network-policy': 'platform/apple/apple_network_policy.c',
    'test-retail-time': 'platform/apple/apple_retail_time.c',
    'test-translated-module': 'runtime/src/translated_module.c',
    'test-trust-env': 'runtime/src/trust_env_adapters.c',
    'test-audio-stubs': 'runtime/src/audio_stub_adapters.c',
    # The audio lane compiles dsound/mixer/winshim cores; wave-11 coordination
    # for its known GCC diagnostic belongs to media-maintenance (mixer.c).
    'test-audio-adapters': 'runtime/src/mixer.c',
    'test-audio-adapters-sdl': 'platform/host/sdl_audio.c',
    'test-boot-tools': 'tools/recomp/run_boot.py',
    'test-dispatch-contracts': 'runtime/src/dispatch.c',
    'test-gdi32': 'runtime/src/gdi32_adapters.c',
    'test-gdi-host-bridge': 'platform/host/gdi_host_bridge.c',
    'test-gdi-host-bridge-sdl': 'platform/host/gdi_host_bridge.c',
    'test-user32-host-input': 'platform/host/user32_host_input.c',
    'test-host-bridge': 'platform/host/gdi_host_bridge.c',
    'test-cine': 'platform/host/cine_ffmpeg.c',
    'test-menu-native': 'platform/host/asset_view.c',
    'test-asset-io': 'runtime/src/asset_io.c',
    'test-seh-contract': 'runtime/src/seh.c',
    'test-storm-harness': 'platform/host/storm_harness.c',
    'test-memory-access': 'runtime/src/address_space.c',
    'test-save-header': 'tests/astra_wave15/save_header_test.py',
    'test-drlg-harness': 'tests/drlg_harness_test.py',
    'test-doc-links': 'tests/test_doc_links.py',
    'test-mapview': 'tests/test_mapview.py',
    'test-net': 'tools/net/dissect.py', 'test-xcheck': 'tools/xcheck/abyss_xcheck.c',
    'test-portability': 'tools/portability/check.py', 'portability-audit': 'tools/portability/check.py',
    'apple-core': 'platform/apple/CMakeLists.txt', 'boot-probe': 'tools/recomp/run_boot.py',
}
for name in ('winshim-layout', 'winshim-semantics', 'virtualalloc-reserve', 'memory-lifecycle',
             'advapi', 'owned-adapters', 'adapter-contracts'):
    representatives['test-' + name] = 'runtime/src/winshim.c'
for name in ('text', 'boot', 'sync', 'files'):
    representatives['test-kernel32-' + name] = 'runtime/src/kernel32_' + name + '_adapters.c'
representatives['test-file-access'] = 'runtime/src/kernel32_files_adapters.c'
representatives['test-async-preflight'] = 'runtime/src/winshim.c'
representatives['test-async-source'] = 'runtime/src/winshim.c'
representatives['test-seh-activation'] = 'runtime/src/seh_activation.c'
representatives['test-seh-recovery'] = 'runtime/src/seh_activation.c'
representatives['test-apple-identity'] = 'tests/test_apple_game_identity.py'
# Wave-24/25/26/28 registrations (build owner w29-build-register): attribute
# each lane to the current-roster owner of its fixture/driver source.
representatives['test-d2s-initial'] = 'runtime/src/d2s_initial.c'
representatives['test-save-itemdb'] = 'tests/astra_wave20/save_itemdb_verify.py'
representatives['test-d2s-bundle'] = 'tests/test_d2s_bundle.py'
representatives['test-dispatch-integration'] = \
    'tests/astra_wave25/dispatch_integration_test.c'
representatives['test-game-input-path'] = \
    'tests/astra_wave26/game_input_path_test.c'
# Wave-31 media registrations (build owner w34-build-media-lanes): attribute
# each lane to the current-roster owner of its fixture source.
representatives['test-cine-rate'] = 'tests/astra_wave31/cine_rate_test.c'
representatives['test-audio-async'] = \
    'tests/astra_wave31/audio_async_lifecycle_test.c'
# Wave-36 cine-frame registrations (build owner w36-build-frame-lanes):
# attribute each lane to the current-roster owner of its fixture source.
representatives['test-cine-frame-copy'] = \
    'tests/astra_wave28/cine_frame_copy_test.c'
representatives['test-cine-frame-session'] = \
    'tests/astra_wave29/cine_frame_session_test.c'
# Wave-38 runtime registrations (build owner w38-runtime-build): attribute
# each lane to the current-roster owner of its fixture source.
representatives['test-game-runtime-prepare'] = \
    'tests/astra_wave33/game_runtime_prepare_test.c'
representatives['test-runtime-retirement-review'] = \
    'tests/astra_wave38/runtime_retirement_review.c'
# Wave-40 registrations (build owner w40-focused-registration, succeeding
# terminal w38-runtime-build): attribute each lane to the current-roster
# owner of its fixture/driver source.
representatives['test-cooperative-exit'] = \
    'tests/astra_wave38/test_cooperative_exit.py'
representatives['test-cine-surface-owner'] = \
    'tests/astra_wave38/cine_surface_owner_test.c'
# Wave-42 registration (build owner w42-build-integration, succeeding
# terminal w40-focused-registration): the deferred w40 USER32 fixture lane
# attributes to the current-roster owner of its fixture source.
representatives['test-user32-cooperative-exit'] = \
    'tests/astra_wave40/user32_cooperative_exit_test.c'
# Wave-62 accepted registrations (build owner w66-focused-registration):
# attribute each lane to the current-roster owner of its fixture source
# instead of falling back to the Makefile owner.
representatives['test-primary-host'] = \
    'tests/astra_wave62/primary_host_test.c'
representatives['test-apple-resource-transfer'] = \
    'tests/astra_wave62/resource_transfer_test.c'
# Wave-71 accepted registrations (build owner w75-preflight-build-registration):
# attribute each lane to the current-roster owner of its fixture/driver source.
representatives['test-excel-preflight'] = \
    'tests/astra_wave71/preflight_test.c'
representatives['test-apple-primary-library-build'] = \
    'tests/astra_wave71/apple_library_build_test.py'

def save():
    payload = {'run': str(run), 'results': rows}
    if drift is not None:
        payload['hash_drift'] = drift
    (run / 'results.json').write_text(json.dumps(payload, indent=2) + '\n')
    with (run / 'summary.tsv').open('w') as f:
        f.write('compiler\ttarget\tstatus\texit\tseconds\towners\tlog\n')
        for row in rows:
            f.write('\t'.join(str(row[k]) if k != 'owners' else ','.join(row[k])
                              for k in ('compiler', 'target', 'status', 'exit', 'seconds', 'owners', 'log')) + '\n')

def execute(compiler, target, command, cwd, env):
    log = run / (re.sub(r'[^\w.-]', '_', compiler) + '-' + target + '.log')
    started = time.monotonic()
    with log.open('w') as f:
        f.write('cwd: ' + str(cwd) + '\ncommand: ' + shlex.join(command) + '\n')
        f.flush()
        try:
            process = subprocess.Popen(command, cwd=cwd, env=env, stdout=f, stderr=subprocess.STDOUT, start_new_session=True)
            try:
                code = process.wait(timeout=args.timeout)
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait()
                f.write('\nTIMEOUT: entire target process group killed\n')
                code = 124
        except OSError as exc:
            f.write(str(exc) + '\n')
            code = 127
    content = log.read_text(errors='replace')
    diagnostic_paths = sorted(set(re.findall(r'((?:runtime|platform|tests|tools)/[^\s:()]+\.(?:c|h|py)):\d+', content)))
    representative = representatives.get(target.removesuffix('-sanitize'), 'Makefile')
    owners = owners_for(representative)
    skipped = sum(int(n) for n in re.findall(r'^OK \(skipped=(\d+)\)$', content, re.M))
    status = 'FAIL' if code else ('INCOMPLETE' if skipped else 'PASS')
    row = dict(compiler=compiler, target=target, status=status, skipped_cases=skipped,
               exit=code, seconds=round(time.monotonic() - started, 2), owners=owners,
               diagnostics={p: owners_for(p) for p in diagnostic_paths}, log=str(log),
               command=command, cwd=str(cwd))
    if target in ('runtime', 'runtime-sanitize'):
        row['modules'] = [{'module': name, 'status': status,
                           'owners': owners_for('runtime/src/' + name + '.c')}
                          for status, name in re.findall(r'^(PASS|FAIL) runtime/([\w]+)$', content, re.M)]
    if target == 'boot-probe' and (run / 'probe/report.json').is_file():
        probe = json.loads((run / 'probe/report.json').read_text())
        row['probe_report'] = str(run / 'probe/report.json')
        row['probe_status'] = probe.get('status', probe.get('overall'))
        row['first_blocker'] = probe.get('first_blocker')
        if row['first_blocker']:
            row['status'] = 'BLOCKED'
    rows.append(row)
    save()
    print(f"{row['status']} {compiler:8} {target:34} {row['seconds']:7.2f}s owner={','.join(owners)} log={log.name}", flush=True)
    if code or skipped:
        print('\n'.join(content.splitlines()[-12:]), flush=True)
    return code

# Freeze once, then copy independently for each compiler. No source symlinks:
# scripts resolving __file__ must stay inside this run. Do not copy game inputs.
snapshot = run / 'source'
snapshot.mkdir()
for name in ('Makefile', '.gitignore', '.github', 'runtime', 'tools', 'tests', 'metadata', 'platform', 'docs', 'third_party', 'assets'):
    src, dst = root / name, snapshot / name
    if src.is_dir():
        shutil.copytree(src, dst, ignore=shutil.ignore_patterns('__pycache__', '*.pyc'), symlinks=True)
    elif src.is_file():
        shutil.copy2(src, dst)
# Optional local MIT reference source for the synthetic decoder cross-check.
# Copy only source/license, never its .git, assets or build outputs.
reference = Path('reference/prior-art/abyss/AbyssEngine')
if (root / reference / 'src').is_dir():
    (snapshot / reference).mkdir(parents=True)
    shutil.copytree(root / reference / 'src', snapshot / reference / 'src')
    for name in ('LICENSE', 'LICENSE.md', 'LICENSE.txt'):
        if (root / reference / name).is_file():
            shutil.copy2(root / reference / name, snapshot / reference / name)
manifest = {str(p.relative_to(snapshot)): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in snapshot.rglob('*') if p.is_file() and not p.is_symlink()}
(run / 'source-sha256.json').write_text(json.dumps(manifest, indent=2) + '\n')
# Read-only copies of authored fixtures / metadata required by older tests.
# Their absence remains a visible failure or incomplete (skipped) test result.
fixture_names = ('fib.exe', 'fib_pcode.json', 'glm-wave1/abi_contracts/verified_contracts.json')
fixture_dir = run / 'fixtures'
fixture_dir.mkdir()
for name in fixture_names:
    src = root / 'build' / name
    if src.is_file():
        dst = fixture_dir / name
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
(run / 'fixture-sha256.json').write_text(json.dumps({str(p.relative_to(fixture_dir)):
    hashlib.sha256(p.read_bytes()).hexdigest() for p in fixture_dir.rglob('*') if p.is_file()}, indent=2) + '\n')

# Dependency freeze: compare this run's frozen hashes with an earlier snapshot
# so silent drift between runs is visible. Informational only; it never changes
# a target's status, because changed sources are exactly what a new run measures.
def compute_drift(baseline):
    report = {'baseline_run': str(baseline)}
    for kind, name in (('sources', 'source-sha256.json'), ('fixtures', 'fixture-sha256.json')):
        old = baseline / name
        if not old.is_file():
            report[kind] = {'missing': True}
            continue
        old_hashes = json.loads(old.read_text())
        new_hashes = json.loads((run / name).read_text())
        shared = old_hashes.keys() & new_hashes.keys()
        changed = sorted(p for p in shared if old_hashes[p] != new_hashes[p])
        report[kind] = {
            'unchanged': len(shared) - len(changed),
            'changed': changed,
            'added_in_this_run': sorted(new_hashes.keys() - old_hashes.keys()),
            'removed_since_baseline': sorted(old_hashes.keys() - new_hashes.keys()),
        }
    return report

baseline = Path(args.baseline).resolve() if args.baseline else None
if baseline is None:
    previous = []
    for base_dir in (root / 'build/build-steward-wave11', root / 'build/build-steward'):
        if base_dir.is_dir():
            previous.extend(p.parent for p in base_dir.glob('*/source-sha256.json') if p.parent != run)
    if previous:
        baseline = max(previous, key=lambda p: p.stat().st_mtime)
if baseline is not None:
    drift = compute_drift(baseline)
    (run / 'drift.json').write_text(json.dumps(drift, indent=2) + '\n')
    for kind in ('sources', 'fixtures'):
        entry = drift.get(kind, {})
        if entry.get('missing'):
            print(f'DRIFT {kind}: baseline has no hash manifest', flush=True)
        else:
            print(f"DRIFT {kind}: {entry['unchanged']} unchanged, {len(entry['changed'])} changed, "
                  f"{len(entry['added_in_this_run'])} added, {len(entry['removed_since_baseline'])} removed "
                  f"vs {baseline}", flush=True)
            for path in entry['changed']:
                if kind == 'fixtures':
                    print('DRIFT changed dependency: ' + path, flush=True)

base_env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1', SDL_VIDEO_DRIVER='offscreen')
for key in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL', 'GNUMAKEFLAGS', 'MAKEOVERRIDES',
            'BUILD_DIR', 'PYTHONPATH', 'ABYSS_XCHECK_BINARY'):
    base_env.pop(key, None)
for index, compiler in enumerate(args.cc or ['gcc', 'clang']):
    work = run / ('work-' + str(index))
    shutil.copytree(snapshot, work, symlinks=True)
    shutil.copytree(fixture_dir, work / 'build')
    env = dict(base_env, CC=compiler, CFLAGS='-std=c11 -O0 -g -Wall -Wextra -Werror')
    # No network installs; reuse only the pre-existing Python oracle environment.
    oracle_python = root / 'build/venv/bin/python'
    python = str(oracle_python) if oracle_python.exists() else sys.executable
    # Later CC passes skip single-pass targets (see single_pass above).
    pass_targets = targets if index == 0 else [t for t in targets if t not in single_pass]
    for target in pass_targets:
        execute(compiler, target, ['make', '--no-print-directory', '-k', '-j' + str(args.jobs),
                                  'CC=' + compiler, 'CFLAGS=' + env['CFLAGS'], 'BUILD_DIR=build', 'PYTHON=' + python, target], work, env)
    if not args.target:
        command = [args.cmake, '-S', 'platform/apple', '-B', 'build/apple-core',
                   '-DD2R_APPLE_CORE_ONLY=ON', '-DCMAKE_C_COMPILER=' + compiler,
                   '-DCMAKE_C_FLAGS=-Wall -Wextra -Werror']
        # Shell only joins fixed, quoted commands; failed configure/build prevents invalid ctest.
        ctest = str(Path(args.cmake).with_name('ctest')) if '/' in args.cmake else 'ctest'
        script = ' && '.join(shlex.join(cmd) for cmd in (command,
            [args.cmake, '--build', 'build/apple-core', '--parallel', str(args.jobs)],
            [ctest, '--test-dir', 'build/apple-core', '--output-on-failure']))
        execute(compiler, 'apple-core', ['sh', '-c', script], work, env)
execute('python', 'repo-guard', [sys.executable, 'tools/repo_guard.py', 'tree'], root, base_env)
if args.probe:
    execute('native', 'boot-probe', [sys.executable, 'tools/recomp/run_boot.py', '--plan', 'entry',
                                   '--timeout', '120', '--out', str(run / 'probe')], root, base_env)
failed = sum(r['status'] != 'PASS' for r in rows)
print(f"RESULT {len(rows) - failed} passed, {failed} failed/incomplete; {run / 'summary.tsv'}", flush=True)
raise SystemExit(bool(failed))
PY
