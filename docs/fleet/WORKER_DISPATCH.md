# Production worker dispatcher binding

`d2r_dispatch_worker_binding(session, &binding)` fills a winshim stop binding
without enabling it. The host explicitly calls
`d2r_thread_group_begin_stop(arena, &binding, &owner)` before guest execution.
Include both `d2r/dispatch.h` and `d2r/winshim.h`. NULL factory arguments return
-1 without altering the output. No global session is installed.

The production callback validates the admitted arena against dispatch and the
installed arena TEB, allocates a fresh CPU, binds the shared session before any
guest dispatch, initializes ESP/FS, and calls `d2r_call_guest_ex`. RETURNED writes
EAX; STOPPED remains an explicit outcome and never uses EAX to decide whether
execution stopped. The stop query delegates to the atomic
`d2r_guest_exit_code` API. Both ordinary outcomes restore the guest boundary,
unbind and free the CPU, then return to winshim, which restores the TEB and
finishes the worker. Invalid callback context traps; a returning diagnostic hook
gets an invalid outcome, which the winshim trampoline rejects.

The existing legacy thread hook and root's cold-cache lock recheck are unchanged.
Winshim remains separately linkable without dispatch or CPU. No import is
certified by this factory, and CreateThread registration is unchanged.

## Host lifetime requirements

Bind primary CPUs and callbacks to the same session independently. Retain the
session, dispatch code/tables/images and arena through a COMPLETE closed group
barrier and successful group_end. BUSY or INCOMPLETE retains ownership and needs
retry. Stop publication does not wake native-blocked or suspended workers;
resume/close suspended handles and release blocking host work deliberately.
Only then unbind surviving CPUs/TEBs, shut down dispatch and release the arena.

No real game was booted or retranslated. This is an authored-source integration
result; accepted frozen early Linux gameplay is separate. It is not a macOS or
iOS release claim. Root owns host adoption and integration.

## Focused verification

`tests/astra_wave42/worker_dispatch_test.c` uses the production binding and real
CreateThread, CPU, dispatcher and session code with an authored certified target.
Link wrappers observe CPU binding/free, native trampoline return, joins and
injected cleanup/create failure; they do not replace the guest boundary.

Seven modes cover returned value/parameter delivery, host stop with code zero,
child stop with code 0x89abcdef, persistent unmap failure and retry without a
second join, legacy unbound entry, suspended stop, and stop after CPU binding
before dispatch. Assertions check CPU/ESP/FS restoration and free, native fallback
TEB restoration, stack/TEB retention and release, closed-handle membership, and
64 create/stop admission races per ordinary mode. Invalid factory/context checks
reject entry without executing a target. GCC and Clang compile with warnings as
errors; ASan/UBSan runs enable leak detection after full test teardown. Existing
membership, dispatch and standalone winshim tests provide regression coverage.

From the worktree root, this recipe freezes source inputs, compiles one process
at a time at nice 10, records exact commands/output and reports live drift. It
uses only authored sources and writes only ignored worker outputs:

```sh
python3 - <<'PY'
import pathlib,tempfile,shutil,json,hashlib,subprocess
pathlib.Path('build/w42-worker-dispatch').mkdir(parents=True, exist_ok=True)
p=pathlib.Path(tempfile.mkdtemp(prefix='verified-',dir='build/w42-worker-dispatch'))
files=list(pathlib.Path('runtime/include/d2r').glob('*.h'))+[pathlib.Path('runtime/src/'+s+'.c') for s in ['winshim','address_space','cpu','pe_image','dispatch','winshim_test','dispatch_test']]+[pathlib.Path('tests/astra_wave42/worker_dispatch_test.c'),pathlib.Path('tests/astra_wave35/thread_membership_test.c')]
hashes={}
for f in files:
 q=p/'source'/f;q.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(f,q);hashes[str(f)]=hashlib.sha256(q.read_bytes()).hexdigest()
(p/'inputs.json').write_text(json.dumps(hashes,indent=2)+'\n')
print(p,flush=True)
log=(p/'results.txt').open('w');commands=(p/'commands.txt').open('w')
def run(args,env=None):
 import shlex
 commands.write(shlex.join(map(str,args))+'\n');commands.flush()
 r=subprocess.run(list(map(str,args)),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,env=env)
 log.write(r.stdout);log.flush();print(r.stdout,end='',flush=True)
 if r.returncode: raise SystemExit(r.returncode)
src=p/'source'
common=['-std=c11','-Wall','-Wextra','-Werror','-pthread','-I'+str(src/'runtime/include')]
core=[src/f'runtime/src/{s}.c' for s in ['address_space','winshim','cpu','pe_image','dispatch']]
wrap=['-Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap','-lm']
for cc in ['gcc','clang']:
 for test,path,modes in [('worker','tests/astra_wave42/worker_dispatch_test.c',['return','host','child','retry','legacy','suspended','entryrace']),('membership','tests/astra_wave35/thread_membership_test.c',['return','exit','cleanup','close'])]:
  out=p/f'{cc}-{test}'
  run(['nice','-n','10',cc,*common,src/path,*core,*wrap,*(['-Wl,--wrap=d2r_cpu_bind_session,--wrap=free'] if test == 'worker' else []),'-o',out])
  for mode in modes: run(['timeout','30',out,mode])
 out=p/f'{cc}-dispatch'
 run(['nice','-n','10',cc,*common,src/'runtime/src/dispatch_test.c',src/'runtime/src/dispatch.c',src/'runtime/src/address_space.c','-lm','-o',out])
 run(['timeout','30',out])
 out=p/f'{cc}-legacy'
 run(['nice','-n','10',cc,*common,*[src/f'runtime/src/{s}.c' for s in ['winshim_test','winshim','address_space']],'-lm','-o',out])
 run(['timeout','30',out])
out=p/'san-worker'
run(['nice','-n','10','clang',*common,'-fsanitize=address,undefined','-fno-omit-frame-pointer','-g',src/'tests/astra_wave42/worker_dispatch_test.c',*core,*wrap,'-Wl,--wrap=d2r_cpu_bind_session,--wrap=free','-o',out])
import os
env=dict(os.environ,ASAN_OPTIONS='detect_leaks=1')
for mode in ['return','host','child','retry','legacy','suspended','entryrace']: run(['timeout','30',out,mode],env)
drift=[f for f,h in hashes.items() if hashlib.sha256(pathlib.Path(f).read_bytes()).hexdigest()!=h]
print('Frozen inputs:',len(hashes),'live drift:',drift)
log.write(f'Frozen inputs: {len(hashes)} live drift: {drift}\n')
PY
```

See `docs/fleet/status/w42-worker-dispatch.md` for the accepted run, exact output
and inherited-change preservation evidence. Makefile registration belongs to
w40-focused-registration; the GNU ld wrap flags in this recipe are required for
the observer test. The production API itself adds no GNU linker dependency.
