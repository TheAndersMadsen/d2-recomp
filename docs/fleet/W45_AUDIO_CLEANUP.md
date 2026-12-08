# Wave45 audio cleanup repair

2026-10-08. Explicit succession of the terminal production owners, following
`W45_RUNTIME_REVIEW.md`. Only the assigned audio production files, new regression,
this report and own status/outbox were edited. Inherited edits were preserved.
No coordinator stage-machine change, game boot, global aggregate, install,
git write, schedule or nested agent. **No in-game audio claim.**

## Implementation

`d2r_dsound_try_shutdown()` returns 1 only after every recorded object/PCM
VirtualFree and the fixed-page unmap succeeds; 0 means cleanup is pending.
A native allocation ledger is reserved before each guest allocation, so even
failed frees during ordinary COM Release or buffer-creation rollback remain
reachable after the native object is discarded. Shared PCM has one ledger entry.
Native mixer/PCM/object state is retired after output close/join; failed guest
allocations retain their addresses and arena owner. Each shutdown attempt walks
the ledger once, removing only successful releases. The fixed page is attempted
only after the ledger is empty. This avoids declaring full adapter cleanup while
an object or PCM allocation is still pending.

After output close/join, retirement rejects new init/output/COM admission and
makes render return silence. Closing callbacks retain the established final-PCM
behavior until joined; live objects are not dropped before that barrier.
The output close/join occurs outside the adapter mutex, exactly once per attached
stream. External lifecycle serialization and guest quiescence remain required.

`d2r_game_audio_try_close()` returns 1 on completed/NULL close, 0 on pending cleanup,
and -1 for a foreign handle. On 0 it retains both the process owner and caller's
binding handle, rejects register/attach/init, and permits cleanup retries. Output
and the binding-owned SDL reference are detached once. Both legacy void wrappers
preserve retry authority; callers must check completion before destroying arenas.
Direct lifecycle ownership and binding ownership must not be mixed.

A terminal arena backend failure may never recover: checked cleanup then remains
incomplete, retaining ownership rather than falsely reporting success. There is
no new abandon-after-arena-destruction API. The ledger covers allocations returned
successfully to this adapter; allocator-internal rollback remains allocator scope.

## New regression

`tests/astra_wave45/audio_cleanup_retry_test.c` is separate from the unchanged
historical GAP diagnostic. It links the real runtime/session/worker/audio closure,
using an authored inert PE (never executed) and authored PCM. Link wrappers inject
native thread launch failure, selected unmap failure, and native PCM malloc failure;
no lifecycle implementation is substituted.

- Worker rollback INCOMPLETE twice retains runtime/config/dispatch/audio/arena.
- A media FAILED then PENDING retains the composed owner and binding. Recovery
  completes granular audio cleanup before resource cleanup and same-arena reinit.
- Device, buffer-object and shared PCM unmaps fail both during shutdown and during
  ordinary COM Release. Repeated checked/legacy closes retain pending ownership.
  A subsequent fixed-page failure remains pending after object/PCM recovery.
- Authored output renders known nonzero PCM on a real pthread, waits inside the
  callback lifetime, and renders again during close before join returns. Binding
  and direct-adapter shutdown both join once. Open failure and start failure
  (with a live callback to join) exercise output ownership alongside cleanup faults.
- Native PCM allocation failure plus two failed guest frees during buffer creation
  retains both rollback allocations; shutdown later releases them successfully.
- Render remains silent while retiring even if unpaused; output and init admission
  are blocked. Repeated successful close is idempotent; same-arena init succeeds.

This validates native fixture output, not a hardware backend or actual guest
in-game audio. The composed worker case uses failed launch, not running-child
stop propagation. SDL reference behavior is implemented but this new fault matrix
uses custom output hooks, not an SDL callback device.

## Verification

Executed `python3 build/w45-audio-cleanup-repair/verify.py` (exit 0).
The full portable runner is below: no ignored helper is needed to reproduce it.
One nice-10 compiler at a time: GCC, Clang, Clang ASan/UBSan with leak detection;
C11, `-Wall -Wextra -Werror`, 180-second compile bound, 25-second process bound,
20-second test alarm. SDL3 3.4.16. Sources and headers frozen before compilation;
commands, logs, binaries, inputs and outputs hashed. Successful final matrix:
`build/w45-audio-cleanup-repair/freeze-v8gqpz50/`.

Input manifest SHA256: `0b60669bf1fe510cb409fee7d3a8de279ee9c05b9fd0578a914310eb03381b83`

Output manifest SHA256: `40fe71b9fa91371dc5082b8d5828587eb5735494feb4c884b20cc9440b0d6bca`

Test SHA256: `f9402232ae9f3e63413b8496802ebddbde06354314065a2cf67543c043548368`

Live input drift: `[]`. Manifest HEAD differences include the four edited
production files, the new test, and inherited/concurrent `excel_compile.h` and
`kernel32_rsrc_adapters.h` captured by the broad header freeze. Those headers
were not changed by this task.

Exact matrix output:

```text
gcc:
PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks
PASS media FAILED: checked and legacy close retain owner and arena
PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup
PASS media recovery: same-arena reinit; output close exactly once
PASS resource PENDING: granular audio cleanup completed before arena release
PASS allocation kind=0 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=0 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=0 output_failure=1: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=0 output_failure=2: retained retries, joined once, same-arena reinit
PASS creation rollback: failed object/PCM frees survive native PCM allocation failure
PASS direct legacy shutdown retains retry authority and joins callback once

clang:
PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks
PASS media FAILED: checked and legacy close retain owner and arena
PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup
PASS media recovery: same-arena reinit; output close exactly once
PASS resource PENDING: granular audio cleanup completed before arena release
PASS allocation kind=0 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=0 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=0 output_failure=1: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=0 output_failure=2: retained retries, joined once, same-arena reinit
PASS creation rollback: failed object/PCM frees survive native PCM allocation failure
PASS direct legacy shutdown retains retry authority and joins callback once

sanitizer:
PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks
PASS media FAILED: checked and legacy close retain owner and arena
PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup
PASS media recovery: same-arena reinit; output close exactly once
PASS resource PENDING: granular audio cleanup completed before arena release
PASS allocation kind=0 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=0 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=0 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=1 output_failure=0: retained retries, joined once, same-arena reinit
PASS allocation kind=2 early_release=0 output_failure=1: retained retries, joined once, same-arena reinit
PASS allocation kind=1 early_release=0 output_failure=2: retained retries, joined once, same-arena reinit
PASS creation rollback: failed object/PCM frees survive native PCM allocation failure
PASS direct legacy shutdown retains retry authority and joins callback once

LIVE_DRIFT=[]
```

Also executed `python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check` exited 0 without output. Global `make poc test runtime` was
not run, following the explicit no-global-aggregate instruction.

During validation, the first compatibility invocation lacked the adapter test's
required WAV output argument (exit 2); the corrected invocation exposed two
final-PCM assertions (exit 1). Retirement was moved after output close/join to
preserve that existing callback contract. The strengthened new test then needed
to distinguish voices already removed by ordinary COM Release (silence); that
intermediate run failed an assertion. The final matrix above includes both fixes.
The first binding compatibility link omitted its two required SDL wrapper flags;
that invocation failed at link time and the runner was corrected. Earlier
failed/intermediate evidence remains under this lane's ignored build path.

## Existing compatibility tests

Executed `python3 build/w45-audio-cleanup-repair/compat.py` (exit 0), one
nice-10 GCC compile at a time, using the final matrix's frozen production sources
and separately frozen historical test inputs. SDL uses the dummy backend.
Run: `build/w45-audio-cleanup-repair/compat-1zlu05vd/`.

```text
audio adapters: PASS (13012 checks, 0 failures)
game audio binding: PASS merge, explicit cached import precedence, SDL failure/retry, PCM, close/reopen, two arena cycles (196 checks)
```

Compatibility input manifest SHA256: `3f608aa8d56d81b1139ff46593be912930ed936711ead2432cfcb6c700b15dbe`

Compatibility output manifest SHA256: `7c3a69282c2396aa225be879e9c76d18864bf0e25345864242d6b8188c4851aa`

Reproduction after the main freeze (set `base` to that run):

```python
import pathlib, json, hashlib, subprocess, tempfile, os
root=pathlib.Path.cwd()
base=root/'build/w45-audio-cleanup-repair/freeze-v8gqpz50'
run=pathlib.Path(tempfile.mkdtemp(prefix='compat-',dir=root/'build/w45-audio-cleanup-repair'))
manifest={}
for test in ['tests/astra_wave10/audio_adapter_test.c','tests/astra_wave26/game_audio_binding_test.c']:
    data=(root/test).read_bytes(); name=pathlib.Path(test).stem
    path=run/pathlib.Path(test).name; path.write_bytes(data)
    manifest[test]=hashlib.sha256(data).hexdigest()
    cmd=json.loads((base/'gcc-command.json').read_text())
    cmd=[str(path) if x=='tests/astra_wave45/audio_cleanup_retry_test.c' else x for x in cmd if not x.startswith('-Wl,--wrap=')]
    cmd[-1]=str(run/name)
    if name=='game_audio_binding_test': cmd.append('-Wl,--wrap=SDL_ResumeAudioStreamDevice,--wrap=SDL_PutAudioStreamData')
    (run/(name+'-command.json')).write_text(json.dumps(cmd,indent=2)+'\n')
    r=subprocess.run(cmd,cwd=base/'source',stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=180)
    (run/(name+'-compile.log')).write_text(r.stdout)
    if r.returncode: print(r.stdout); raise SystemExit(r.returncode)
    r=subprocess.run(['nice','-n','10','timeout','25',str(run/name),*([str(run/'authored.wav')] if name=='audio_adapter_test' else [])],env=dict(os.environ,SDL_AUDIODRIVER='dummy'),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    (run/(name+'.log')).write_text(r.stdout);print(name+':\n'+r.stdout)
    if r.returncode: raise SystemExit(r.returncode)
manifest['frozen_inputs_manifest']=hashlib.sha256((base/'inputs.json').read_bytes()).hexdigest()
(run/'inputs.json').write_text(json.dumps(manifest,indent=2)+'\n')
outputs={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in run.iterdir() if p.is_file()}
(run/'outputs.json').write_text(json.dumps(outputs,indent=2)+'\n')
print('RUN='+str(run))
```

## Proposals outside ownership

The historical `tests/astra_wave45/runtime_integration_test.c` intentionally asserts
the old GAP (`!binding` after failed close). It will now fail that assertion and
was deliberately left unchanged. After independent repair review, its owner should
replace lost-owner/whole-arena-fallback expectations with checked close returning
0 and retaining the handle, then successful retry and same-arena reinit, as in the
new regression. Keep `W45_RUNTIME_REVIEW.md` as dated historical evidence and add
a repair cross-reference rather than rewriting its old results. Register the new
regression in the owning build/test recipe. No coordinator change is proposed.

Hosts needing proof of retirement should adopt checked close, returning media
FAILED/PENDING for any result other than 1, and retain the arena until completion.
Audit callers that unconditionally destroy an arena after the legacy void wrapper.

## Portable final-matrix rerun

Requires installed GCC, Clang, pkg-config and SDL3; absent dependencies are errors.
Run from repository root:

```sh
mkdir -p build/w45-audio-cleanup-repair
python3 - <<'PY_VERIFY'
import ast, hashlib, json, os, pathlib, shlex, subprocess, tempfile
root=pathlib.Path.cwd()
run=pathlib.Path(tempfile.mkdtemp(prefix='freeze-',dir=root/'build/w45-audio-cleanup-repair'))
(run/'source').mkdir()
tree=ast.parse((root/'tests/astra_wave41/test_runtime_session_recipe.py').read_text())
sources=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='SOURCES' for t in n.targets))
test='tests/astra_wave45/audio_cleanup_retry_test.c'
paths=[pathlib.Path(test),*[pathlib.Path(p) for p in sources]]
for d in ['runtime/include','platform/host','platform/apple']:
    paths.extend(pathlib.Path(d).rglob('*.h'))
manifest={}
for p in sorted(set(paths)):
    data=(root/p).read_bytes(); manifest[str(p)]=hashlib.sha256(data).hexdigest()
    out=run/'source'/p; out.parent.mkdir(parents=True,exist_ok=True); out.write_bytes(data)
(run/'inputs.json').write_text(json.dumps(manifest,indent=2)+'\n')
(run/'head.txt').write_bytes(subprocess.check_output(['git','rev-parse','HEAD']))
print('RUN='+str(run),flush=True)
pkg=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','sdl3'],text=True))
for lane,cc,extra in [('gcc','gcc',[]),('clang','clang',[]),('sanitizer','clang',['-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer'])]:
    cmd=['nice','-n','10',cc,'-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-fno-strict-aliasing',*extra,'-Iruntime/include','-Iplatform/host','-Iplatform/apple',test,*sources,*pkg,'-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap,--wrap=malloc','-pthread','-lm','-o',str(run/lane)]
    (run/(lane+'-command.json')).write_text(json.dumps(cmd,indent=2)+'\n')
    result=subprocess.run(cmd,cwd=run/'source',timeout=180,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    (run/(lane+'-compile.log')).write_text(result.stdout)
    if result.returncode: print(result.stdout); raise SystemExit(result.returncode)
    env=dict(os.environ,ASAN_OPTIONS='detect_leaks=1:handle_abort=0')
    result=subprocess.run(['nice','-n','10','timeout','25',str(run/lane)],env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    (run/(lane+'.log')).write_text(result.stdout)
    print(lane+':\n'+result.stdout,flush=True)
    if result.returncode: raise SystemExit(result.returncode)
drift=[p for p,h in manifest.items() if hashlib.sha256((root/p).read_bytes()).hexdigest()!=h]
(run/'drift.json').write_text(json.dumps(drift)+'\n')
head_diff=[]
for p,h in manifest.items():
    r=subprocess.run(['git','show','HEAD:'+p],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
    if r.returncode or hashlib.sha256(r.stdout).hexdigest()!=h: head_diff.append(p)
(run/'head-drift.json').write_text(json.dumps(head_diff,indent=2)+'\n')
print('LIVE_DRIFT='+json.dumps(drift)); print('HEAD_DIFF='+json.dumps(head_diff))
outputs={str(p.relative_to(run)):hashlib.sha256(p.read_bytes()).hexdigest() for p in run.iterdir() if p.is_file()}
(run/'outputs.json').write_text(json.dumps(outputs,indent=2)+'\n')
PY_VERIFY
```
