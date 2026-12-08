# Wave 42: cinematic copy, sequencing, and surface ownership commit closure

Owner: `w42-commit-closure`. Status: **READY TO COMMIT for this bounded group**,
root integration only. This is a dependency-closed source implementation group,
not a whole-tree acceptance or production playback activation claim.

## Proposed commit and exact scope

Suggested title: `feat(cine): add bounded frame copy, sequencing and surface ownership`.

Commit the following 12 implementation/test files plus this report (13 paths).
The eight production files are three cinematic modules and their public headers,
plus the complete inherited address-space source/header pair. The four authored
fixtures verify real implementations rather than source-text shape. No production
file was edited by this worker. Status/outbox and ignored evidence are not part
of this proposed production commit.

```text
runtime/src/address_space.c
runtime/include/d2r/address_space.h
platform/host/cine_frame_copy.c
platform/host/cine_frame_copy.h
platform/host/cine_frame_session.c
platform/host/cine_frame_session.h
platform/host/cine_surface_owner.c
platform/host/cine_surface_owner.h
tests/astra_wave15/memory_access_test.c
tests/astra_wave28/cine_frame_copy_test.c
tests/astra_wave29/cine_frame_session_test.c
tests/astra_wave38/cine_surface_owner_test.c
docs/fleet/COMMIT_CLOSURE_W42.md
```

Required inherited dependency: `d2r_mem_can_access` is absent from HEAD's
address-space source/header. Copy and owner use it for nontrapping permission
preflight. Their owner attach/detach and ordinary map/protect APIs already exist
at HEAD. The inherited pair also contains **all** memory admission/recovery
changes; this proposal does not cherry-pick just permission-query hunks or imply
that the rest of the inherited diff disappears. Those additions introduce no
CPU/SEH runtime dependency. The permission fixture and built-in memory selftest
are included/run; the separate SEH-backed recovery integration suite is outside
this closure and was not run. Opt-in recovery activation remains unclaimed.

The group adds bounded RGBA-to-BGR0/RGB0 copy with rejected-write preservation,
one-based decode/advance sequencing and injected rational timing, and allocation/
lock lifetime ownership with actual mutex-scoped callback use. The owner still
requires **all arena mutation/destruction actors to participate in its external
gate discipline**. The active w42-memory-gate-review audit is not superseded.

No dispatch, winshim, Makefile, CI, decoder, provider, binding, graphics publisher,
packed presenter or video-header edits enter this group. This is deliberately
the standalone foundation for those later groups. No FFmpeg/SDL/private assets
are needed. Existing W28/W29/W38 docs reference additional uncommitted ABI and
integration documents; this report supplies a standalone recipe without pulling
those documentation chains into the commit.

## Base, ownership and snapshot method

Base HEAD: `80c922e556af47c3f89ddbc313fd67c1938c060f`.
Read `docs/FLEET.md`, `docs/fleet/README.md`, `COMMIT_DEPENDENCIES_W38.md`,
current `git status --short` / `git diff --stat`, and `docs/FLEET_WAVE42.md`.
Wave42 dispatch remains exclusively w42-worker-dispatch; the current full-chain,
mutation-gate and header reviews own tests/docs and do not own these production
modules. Makefile/CI/composition/gallery/boot owners were left untouched.

Accepted run: `build/w42-commit-closure/run-r5kbcr1j/`.
Every tracked outside-group file was materialized using `git show <base>:<path>`;
only the 12 named group paths came from the working tree. Untracked non-group
files do not exist in the simulated tree. Every compiler runs with its working
directory inside that tree and only its local runtime/host include paths. There
is no fallback include or source path into the shared working tree.
`manifest.json` records SHA-256 and origin for every simulated file;
`commands.json` contains exact argv/cwd, and per-command logs retain diagnostics.
One nice-10 compiler ran at a time, with unique binaries and a fresh run directory.
The negative omission probe uses separately materialized HEAD address-space files.

## Frozen hashes (SHA-256)

```sha256
839d0efd7b72aa5624ae922d5733f96c8a9f8168815ac5f5689b8727b06fdfb8  runtime/src/address_space.c
183102d8d86cc73cc12cdb71d03bcd08e764cdfdc9b265ed7fe307400a0a0f1b  runtime/include/d2r/address_space.h
c2cb96484d3315fd0fc297ec0b88e2037115eb0db4f6fd0fabb32c853606ca64  platform/host/cine_frame_copy.c
ecd024eec4ee30430cc7e5de4d913e18ce629da1c0ac21bc42726e59aa5b09ed  platform/host/cine_frame_copy.h
15c79844c396ffd89e20246e66b5355a16e0b256bd45bbb011e855216a49c309  platform/host/cine_frame_session.c
1b072d7c86c0556dcde90a1bb5ef4289e85f782658c11066d3bced75b15408c7  platform/host/cine_frame_session.h
eb707825293b3bda8b252845e141792edc536f55a5676f1c943a1ee77c47ae0b  platform/host/cine_surface_owner.c
1ba0e47c53b1965c7a9bc725b36a6389f67237a923ccf98dcf2a7980cad7e323  platform/host/cine_surface_owner.h
96334dda59838c51d8b10af7c6839ec2dd89dad1196617c62af180c995df6139  tests/astra_wave15/memory_access_test.c
2110838b3de4f9dc467e270a371fe7319615d399c029462735eca3b108fa2619  tests/astra_wave28/cine_frame_copy_test.c
886e8ec7b4c6c7bdc82ddc5ecd328fcace1ca9b76d12ff59d31109c84387f509  tests/astra_wave29/cine_frame_session_test.c
4a391c5a51c4ca0a2ac07845e4ad94981773e6887f077882534208db788ecd9e  tests/astra_wave38/cine_surface_owner_test.c
```

The report's own hash is in `docs/fleet/status/w42-commit-closure.md` to avoid a
self-referential hash. Any group drift or HEAD change requires a new snapshot
and review; these results belong to the frozen inputs only.

## Observed verification

Executed: `python3 build/w42-commit-closure/verify.py` (exit 0).
All three matrices use C11 `-Wall -Wextra -Werror -O1 -g -pthread`; the third
uses Clang ASan+UBSan, leak detection, and no sanitizer recovery. Five lanes per
matrix passed (15 compile/test pairs). The owner test alone adds the actual
unmap-boundary fault-injection linker wrapper.

```text
RUN build/w42-commit-closure/run-r5kbcr1j
gcc-memory-test: memory_access: PASS (214 nontrapping queries)
gcc-selftest-test: runtime address_space: arena suite PASS
runtime address_space: boundary suite PASS
runtime address_space: PASS
gcc-copy-test: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
gcc-session-test: cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
gcc-owner-test: surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
clang-memory-test: memory_access: PASS (214 nontrapping queries)
clang-selftest-test: runtime address_space: arena suite PASS
runtime address_space: boundary suite PASS
runtime address_space: PASS
clang-copy-test: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
clang-session-test: cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
clang-owner-test: surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
clang-san-memory-test: memory_access: PASS (214 nontrapping queries)
clang-san-selftest-test: runtime address_space: arena suite PASS
runtime address_space: boundary suite PASS
runtime address_space: PASS
clang-san-copy-test: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
clang-san-session-test: cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
clang-san-owner-test: surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
negative-head-address-space: expected compile failure: d2r_mem_can_access absent
DRIFT []
HEAD unchanged
```

Executed: `python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The expected omission compilation fails at `cine_frame_copy.c` because
`d2r_mem_can_access` has no declaration in HEAD. This is evidence that the inherited
pair is required, not an unresolved failure in the proposed commit tree.
No aggregate build, game boot/retranslation, real-media decode, macOS/iOS release,
or live cinematic routing claim. Early Linux gameplay remains its separate
accepted frozen closure. This matrix does not certify every unrelated HEAD lane.

## Portable reproduction from tracked source

From repository root, save the following Python block to
`build/w42-commit-closure/verify.py` after `mkdir -p build/w42-commit-closure`,
then run `python3 build/w42-commit-closure/verify.py`. This block is the exact
runner used above; no prior ignored helper is required. It creates a new frozen
run each time. GCC, Clang and standard Linux tools are required; no installs.
The runner hash is `5e9aaf2e58c5405f5ca338bd56afc67be5e7f55248cc51634ce7e25181d17c67`.

```python
import hashlib, json, os, pathlib, subprocess, tempfile
root = pathlib.Path.cwd()
base = root / 'build/w42-commit-closure'
run = pathlib.Path(tempfile.mkdtemp(prefix='run-', dir=base))
tree = run / 'tree'
tree.mkdir()
group = ['runtime/src/address_space.c', 'runtime/include/d2r/address_space.h']
for name in ['cine_frame_copy', 'cine_frame_session', 'cine_surface_owner']:
    group += [f'platform/host/{name}.c', f'platform/host/{name}.h']
group += ['tests/astra_wave15/memory_access_test.c', 'tests/astra_wave28/cine_frame_copy_test.c', 'tests/astra_wave29/cine_frame_session_test.c', 'tests/astra_wave38/cine_surface_owner_test.c']
head = subprocess.check_output(['git','rev-parse','HEAD'], text=True).strip()
sha = lambda b: hashlib.sha256(b).hexdigest()
manifest = {}
tracked = subprocess.check_output(['git','ls-tree','-r','--name-only',head], text=True).splitlines()
for p in sorted(set(tracked) | set(group)):
    data = (root/p).read_bytes() if p in group else subprocess.check_output(['git','show',f'{head}:{p}'])
    target = tree/p
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    manifest[p] = {'sha256':sha(data),'origin':'working-tree' if p in group else head}
(run/'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n')
(run/'group.txt').write_text('\n'.join(group)+'\n')
(run/'group.sha256').write_text(''.join(f'{manifest[p]["sha256"]}  {p}\n' for p in group))
(run/'head.txt').write_text(head+'\n')
print('RUN',run.relative_to(root),flush=True)
commands=[]
def command(args, name, expected=0):
    commands.append({'name':name,'cwd':str(tree),'argv':args})
    (run/'commands.json').write_text(json.dumps(commands,indent=2)+'\n')
    p=subprocess.run(args,cwd=tree,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=60,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=1'})
    (run/(name+'.log')).write_text(p.stdout)
    if p.returncode != expected:
        print(p.stdout,flush=True)
        raise RuntimeError((name,p.returncode,expected))
    if name.endswith('-test'): print(name+': '+p.stdout.strip(),flush=True)
    return p
mem=['runtime/src/address_space.c']
copy=['platform/host/cine_frame_copy.c']+mem
lanes={
 'memory':(['tests/astra_wave15/memory_access_test.c']+mem,[]),
 'selftest':(mem,['-DD2R_SELFTEST']),
 'copy':(['tests/astra_wave28/cine_frame_copy_test.c']+copy,[]),
 'session':(['tests/astra_wave29/cine_frame_session_test.c','platform/host/cine_frame_session.c']+copy,[]),
 'owner':(['tests/astra_wave38/cine_surface_owner_test.c','platform/host/cine_surface_owner.c']+copy,['-Wl,--wrap=d2r_mem_unmap'])}
for compiler,extra in [('gcc',[]),('clang',[]),('clang-san',['-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer'])]:
    for lane,(sources,opts) in lanes.items():
        name=compiler+'-'+lane
        binary=run/name
        args=['nice','-n','10',compiler.split('-')[0],'-std=c11','-Wall','-Wextra','-Werror','-O1','-g','-pthread','-Iruntime/include','-Iplatform/host']+extra+opts+sources+['-o',str(binary)]
        command(args,name+'-compile')
        command(['timeout','30s',str(binary)],name+'-test')
# Omission proof in a separate immutable HEAD include/source directory.
negative=run/'without-address-space'
(negative/'d2r').mkdir(parents=True)
for p in mem+['runtime/include/d2r/address_space.h']:
    dest=negative/('address_space.c' if p.endswith('.c') else 'd2r/address_space.h')
    dest.write_bytes(subprocess.check_output(['git','show',f'{head}:{p}']))
p=command(['nice','-n','10','gcc','-std=c11','-Wall','-Wextra','-Werror','-I'+str(negative),'-Iplatform/host','-c','platform/host/cine_frame_copy.c','-o',str(negative/'copy.o')],'negative-head-address-space',1)
assert 'd2r_mem_can_access' in p.stdout
print('negative-head-address-space: expected compile failure: d2r_mem_can_access absent',flush=True)
drift=[p for p in group if sha((root/p).read_bytes()) != manifest[p]['sha256']]
(run/'drift.json').write_text(json.dumps(drift)+'\n')
assert not drift, drift
assert subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip()==head
print('DRIFT []',flush=True)
print('HEAD unchanged',flush=True)
```

## Root integration commands (not executed by this worker)

First reproduce the matrix and inspect its logs, then check the seal immediately
before staging. This verifies the original evidence rather than silently accepting
a changed input. The explicit path list excludes every other dirty/staged path.
Use the accepted run directory below, or a newly reviewed run if the base changed.

```python
from pathlib import Path
import hashlib, json, subprocess
run = Path("build/w42-commit-closure/run-r5kbcr1j")
assert subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip() == (run / "head.txt").read_text().strip()
manifest = json.loads((run / "manifest.json").read_text())
paths = (run / "group.txt").read_text().splitlines()
for path in paths:
    assert hashlib.sha256(Path(path).read_bytes()).hexdigest() == manifest[path]["sha256"], path
paths.append("docs/fleet/COMMIT_CLOSURE_W42.md")
subprocess.run(["git", "diff", "--check", "--", *paths], check=True)
# Root executes these two mutations only after reviewing this exact group:
subprocess.run(["git", "add", "--", *paths], check=True)
subprocess.run(["git", "commit", "--only", "-m", "feat(cine): add bounded frame copy, sequencing and surface ownership", "--", *paths], check=True)
```

Do not stage directories wholesale. Keep the full inherited address-space pair;
if root wants a permission-only split instead, that is a different candidate and
needs separate post-commit-tree verification. Build registration remains with
w40-focused-registration and CI with w41-exit-ci; standalone commands above make
this group reproducible without committing either active surface.
