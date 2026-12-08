# Wave45 runtime integration review

2026-10-08; reviewed HEAD `1e0de941da75b57d03be87720b611b05223a385f`.
Production read-only. No boot, aggregate, install, git write or nested agent.

## Finding and scope

**Audio retirement loses retry ownership on an unmap failure.** With the real
runtime/session owner and DirectSound binding, inject failure only for the
adapter's 4096-byte `D2R_DSOUND_REGION` unmap. `d2r_dsound_shutdown` ignores the
failure and clears `memory`; `d2r_game_audio_close` clears/frees the binding.
The page is still mapped, a repeated binding close or direct shutdown makes no
further unmap attempt, and a new binding on the same arena is refused. These
are observed assertions, not an inferred dangling callback or use-after-free.
Whole-arena destruction subsequently succeeds in the fixture. This is a loss
of granular cleanup/reinitialization capability, not proof that arena fallback
is unsafe. The existing binding header already documents the void-shutdown
limitation; this review adds a composed executable reproduction, not a claim
that the limitation was previously unknown.

Current source/status reconciliation:

- Wave43 worker rollback is present: `winshim.c` retains failed-launch records
  and their stack/TEB mappings for the real group barrier. Its own status is
  READY TO COMMIT; current committed source, not that label, was tested here.
- `game_runtime_prepare` still calls plain `d2r_thread_group_begin`.
  `d2r_game_launch_spec` has no stop-binding field. The production dispatcher
  has `d2r_dispatch_worker_binding`, but prepare does not use it. Wave43's
  milestone status names runtime-stop-optin as active; there is no completed
  runtime-stop-optin status/file implementation to count here. No running-child
  stop test or stop propagation claim is made by this review.
- `dsound_adapters.c` shutdown and `game_audio_binding.c` close are still void;
  wave43's milestone names audio-retirement as active, not completed. The
  current files reproduce the limitation above.

## New integration coverage

`tests/astra_wave45/runtime_integration_test.c` links the real runtime's fourteen
registration lanes, worker ownership, dispatcher, PE loader, Apple/session
coordinator, audio binding, DirectSound/mixer and arena. The tiny inert PE is
authored, never executed. It uses an unstarted session with a real initialized
audio output owner; output device hooks are authored counters, not a hardware
backend. Only `pthread_create` and selected `d2r_mem_unmap` calls are wrapped.
No replacement implementations of the lifecycle components are linked.

The new composition crosses boundaries the wave43 worker-only fixture and
wave41 synthetic partial-media fixture did not cross together:

1. A failed native worker launch leaves two real mappings. Two abort retries
   return -2 / group INCOMPLETE, retain copied configuration, dispatch, binding,
   arena and composed owner, and call no producer/media/resource/output cleanup.
2. Recovering the worker unmaps lets the real group finish before the producer
   fence and session output close. The media hook then triggers the actual
   audio unmap failure and observes the lost binding/retry state.
3. The media hook reports FAILED, and the composition retains its owner,
   dispatcher and arena. On retry the fixture explicitly accepts whole-arena
   fallback; this READY is host policy, not evidence that audio unmap succeeded.
4. A resource-hook PENDING retains the owner after runtime retirement. The next
   call destroys the arena, including the orphan audio page. Completed hooks
   and output close execute exactly once; further abort is idempotent.

The GAP assertion intentionally recognizes today's defect. Convert it to a
successful retry expectation when the production fix is owned and implemented.
This does not certify guest gameplay, runtime stop propagation, a real audio
callback thread, or whole-project completion.

## Minimal concrete production proposal (not applied)

Add a checked retirement path in `runtime/src/dsound_adapters.c` and its header:
return complete/incomplete and keep the pending mapping address/size plus arena
owner until `d2r_mem_unmap` succeeds. Close/join output once; do not discard the
last retry state on failure. Initialization must refuse a still-retiring owner.
The same checked path must retain failed object/PCM VirtualFree records if it
advertises complete adapter cleanup; retaining only the fixed page is the
minimal fix for this reproduced case, not coverage of all allocations.

Add a checked `d2r_game_audio_try_close` in `platform/host/game_audio_binding.c/h`:
on incomplete shutdown keep `active` and `*binding`, return incomplete, and
clear/free only on success. A media hook can then return FAILED/PENDING until
checked close completes. Existing void entry points may remain compatibility
wrappers, but must not discard pending cleanup ownership. No change to the
runtime-session stage machine is required for this case: its retention and
retry handling already passed. Proposed acceptance: fail the fixed-page unmap,
retain binding, retry successfully once, then successfully initialize on the
same arena; separately exercise object/PCM release failures.

## Verification and provenance

Executed: `python3 build/w45-runtime_review/verify.py` (exit 0). One nice-10
compiler at a time, GCC then Clang then Clang ASan/UBSan, all C11 and
`-Wall -Wextra -Werror`; leak detection enabled. SDL3 pkg-config version 3.4.16.
Unique frozen run: `build/w45-runtime_review/freeze-lyrzm2p2/`.
Each compiler command is saved as JSON; source/header bytes are frozen under
`source/`, per-input hashes in `inputs.json`, binary/log/command hashes in
`outputs.json`. No ignored helper is needed to reproduce: the complete runner
is published below and derives only the source list from the tracked wave41
recipe via AST literal evaluation (does not execute that historical fixture).

Input-manifest SHA256:
`f1c2189ace68f6cea6c92be56b179fe01bf6235f722572d2c4787c76e9cf0d14`

Output-manifest SHA256:
`bbfe5f368c6ca4f7cf3953979302a40c7a47ff836919479463f349120e0e6800`

Test SHA256:
`b6bf0e5184f93829a140b591d23f053009f51625032e4fda100665649773cdd0`

Live source drift during this run: `[]`. HEAD differences in the frozen
manifest: the new test and inherited dirty `kernel32_rsrc_adapters.h` (captured
by the broad header freeze; resource adapter implementation is not in this link
closure). Reviewed runtime/worker/audio production sources matched HEAD.
Inherited dirty production edits were preserved; later concurrent additions
outside this lane were not modified. Global aggregate is reserved to
w45-build_audit and boots to w45-boot_tail.

Exact compiler/run output:

```text
gcc:
PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks
GAP audio: close cleared owner with mapped page; retry unmaps=0; same-arena init refused
PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup
PASS resource PENDING: owner retained; explicit whole-arena fallback completes once

clang:
PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks
GAP audio: close cleared owner with mapped page; retry unmaps=0; same-arena init refused
PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup
PASS resource PENDING: owner retained; explicit whole-arena fallback completes once

sanitizer:
PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks
GAP audio: close cleared owner with mapped page; retry unmaps=0; same-arena init refused
PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup
PASS resource PENDING: owner retained; explicit whole-arena fallback completes once

LIVE_DRIFT=[]
HEAD_DIFF=["runtime/include/d2r/kernel32_rsrc_adapters.h", "tests/astra_wave45/runtime_integration_test.c"]
```

Also executed `python3 tools/repo_guard.py tree` (exit 0):

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`git diff --check` exited 0 without output.

Portable rerun from repository root (requires installed GCC, Clang, pkg-config
and SDL3; missing dependencies are errors, not PASS):

```sh
mkdir -p build/w45-runtime_review
python3 - <<'PY_VERIFY'
import ast, hashlib, json, os, pathlib, shlex, subprocess, tempfile
root=pathlib.Path.cwd()
run=pathlib.Path(tempfile.mkdtemp(prefix='freeze-',dir=root/'build/w45-runtime_review'))
(run/'source').mkdir()
tree=ast.parse((root/'tests/astra_wave41/test_runtime_session_recipe.py').read_text())
sources=next(ast.literal_eval(n.value) for n in tree.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id=='SOURCES' for t in n.targets))
test='tests/astra_wave45/runtime_integration_test.c'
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
    cmd=['nice','-n','10',cc,'-std=c11','-O1','-g','-Wall','-Wextra','-Werror','-fno-strict-aliasing',*extra,'-Iruntime/include','-Iplatform/host','-Iplatform/apple',test,*sources,*pkg,'-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap','-pthread','-lm','-o',str(run/lane)]
    (run/(lane+'-command.json')).write_text(json.dumps(cmd,indent=2)+'\n')
    result=subprocess.run(cmd,cwd=run/'source',stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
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
