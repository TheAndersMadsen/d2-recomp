# Wave46 independent audio retirement review

2026-10-08. **ACCEPTED within the documented host-serialized lifecycle and
quiescent guest contract.** No concrete new lost-resource, state-race or partial
creation/release defect found. Acceptance followed independent source review and
GCC/Clang/ASan+UBSan reruns of the repair fault matrix; only then was the historical
GAP fixture inverted. Production files were read-only throughout this review.

Read `docs/FLEET.md`, `README.md`, `W45_RUNTIME_REVIEW.md`,
`W45_AUDIO_CLEANUP.md`, `W45_BUILD_AUDIT.md` and the review task brief.
The Wave45 review remains dated evidence of the original defect. Its old live
failure against repaired production was expected, not a separate new defect.

## Implementation review

- `alloc_guest` reserves its native ledger entry before VirtualAlloc. Failure
  before guest allocation cannot lose a guest address; allocation failure frees
  the unused record. Every successful object/PCM allocation enters the ledger.
- Ordinary COM Release and creation rollback remove a ledger entry only when
  VirtualFree succeeds. Native object/storage destruction does not discard a
  failed guest free. Duplicated buffers share one PCM allocation record; native
  storage reference counting determines its ordinary release.
- Shutdown joins output outside the adapter mutex, allowing the final callback
  to render live PCM. Then it takes the mutex, closes admission via `retiring`,
  drops native objects/mixer and walks retained allocations once. It attempts
  the fixed-page unmap only after the allocation ledger becomes empty. A failed
  page unmap keeps `memory`; subsequent calls retry. Repeated mixer destruction
  is safe because `d2r_mixer_destroy(NULL)` is supported.
- COM admission, render and adapter retirement use the adapter mutex. Output
  lifecycle and binding globals rely on the existing external serialization
  contract. Recursive lifecycle calls from output hooks are forbidden. No claim
  is made for concurrent unsynchronized lifecycle calls. Closing callbacks stay
  safe because native objects survive until close/join returns.
- Binding retirement retains both `active` and the caller's exact handle on 0;
  registration/attachment/new initialization are blocked. Detachment clears
  output ownership and an owned SDL reference once. Only completion clears and
  frees the binding. Both void wrappers retain retry authority.
- VirtualFree retains VM metadata on failed decommit. Terminal arena backend
  failure may remain permanently incomplete: the change does not promise
  recovery from a poisoned arena or provide an abandonment API. This is the
  documented scope, not an observed new regression.

Independent repair rerun covered all three allocation kinds (device, buffer,
shared PCM), both ordinary-release and shutdown failures, subsequent fixed-page
failure, native PCM malloc failure with failed object/PCM rollback frees,
backend open/start failure, and a real pthread rendering before and during close.
The latter checks final PCM and exactly one join, including failed start.
No substitutes for runtime/session/worker/binding/adapter components were linked.

## Exact new historical-fixture contract

`tests/astra_wave45/runtime_integration_test.c` now expects:

1. Failed native worker launch and two failed stack/TEB cleanup retries still
   retain configuration, dispatch, binding, arena and composed owner. No producer,
   media, resource or output-close hook runs before the worker group barrier.
2. Worker recovery reaches the producer fence and closes session output once.
   The first checked audio close returns **0**, preserving the exact binding
   pointer and mapped fixed page (unmap attempt 1). The legacy close retries and
   preserves that same pointer (attempt 2); same-arena initialization is refused.
   The media hook returns FAILED; dispatch/arena/composed owner remain retained.
3. A second media invocation fails checked close again (attempt 3), rejects
   approved registration while retiring and returns PENDING. The composed owner
   remains QUIESCED, with its group ended, configuration retained and no retired
   tables/lanes or resource-hook calls.
4. The third media invocation removes the injected fault. Checked close returns
   **1**, clears the binding and frees the audio page (attempt 4). A repeated
   completed close adds no unmap. New initialization on this same arena succeeds,
   remaps the page, and checked close frees it again (attempt 5). Only then does
   media return READY. Output close remains exactly once.
5. Resource cleanup sees RETIRED runtime, absent dispatch, NULL binding and an
   already-free audio page. PENDING retains the owner; the next call destroys
   the arena once. Producer/media/resource/output counts are **1/3/2/1**.
   Repeated abort succeeds idempotently; final owner destruction clears it.

The old orphan-page/whole-arena-fallback assertions were replaced by stronger
successful granular-cleanup assertions. Worker rollback, barrier and staged-owner
checks remain; an extra media PENDING stage was added. The fixture still uses the
actual composed runtime and authored inert PE, never executed guest game code.
Its output hook is a counter; the separately rerun repair matrix supplies the
real callback-thread evidence. Neither run certifies a hardware audio device,
in-game audio, running-child stop propagation, or whole-project completion.

## Verification and frozen evidence

Executed sequentially, with one nice-10 compiler at a time, C11,
`-Wall -Wextra -Werror`: GCC, Clang, Clang ASan/UBSan with leak detection.
Compilation bounded to 180 seconds; each executable bounded to 25 seconds and
its internal alarm to 20 seconds. Both commands exited 0:

```sh
python3 build/w46-audio-independent/verify_repair.py
python3 build/w46-audio-independent/verify_integration.py
```

### Repair matrix

Run: `build/w46-audio-independent/freeze-ac6pg3da`.
Input manifest SHA256: `35eaae7a36e78bfa54e51d9894eef5c7ab0004ad135ec94ef99db8c19e03dad0`.
Output manifest SHA256: `0b8052e5db9e02642cb9dc264ea1eee6de12de18f98a964a1c92034b78961b67`.
GCC, Clang and sanitizer output are byte-identical; exact output for each:

```text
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

### Inverted composition

Run: `build/w46-audio-independent/freeze-5ij0fz1i`.
Input manifest SHA256: `e0794627786e4b970e40b2d54b32319c9ada7ad1b7f7345f20106356a7c4d00b`.
Output manifest SHA256: `8bc616f047df4c9eedbfdeaee37562b74843c5c5c71177c640b82a27a1247c28`.
GCC, Clang and sanitizer output are byte-identical; exact output for each:

```text
PASS rollback integration: INCOMPLETE twice retains runtime/config/dispatch/audio/arena; no release hooks
PASS audio retained: checked/legacy failed retries preserve binding; init refused while pending
PASS media FAILED: composed owner and dispatch/arena retained after partial audio cleanup
PASS media PENDING: another failed retry retains binding, dispatch and arena
PASS audio recovery: granular cleanup, idempotent close and same-arena reinitialization before resources
PASS resource PENDING: owner retained after granular audio cleanup; final arena release completes once
LIVE_DRIFT=[]
```

Both runs froze the same four reviewed production files. Per-input, command,
log and binary hashes are in the manifests. Broad header freezes also capture
concurrent/inherited d2pal, dt1, excel and resource headers; they were not edited
by this reviewer. HEAD differences are recorded in each `head-drift.json`.

Reviewed production SHA256 values:

```text
c5da0dc9aed27ec36264a655583bad41402d02bf3e6f1a482aa7ef7394f2b998  runtime/src/dsound_adapters.c
d20f6b159b04a4f8f155715bb541539381eb5bca9150addeead38c1186400291  runtime/include/d2r/dsound_adapters.h
03bb3b25dbb8e9bc9f8f1d2ac79307a97b3b54f95a87146bbe48f6a103f3e2e1  platform/host/game_audio_binding.c
67257bfeebdb4c951e6c0c3a5ff21c1f44161827d562bdabc222d3ec81ab6dda  platform/host/game_audio_binding.h
cec30e7ed9581a1ec9af0aca8eb572b94cfe08af5c86ed22836ac87cffd1a76c  tests/astra_wave45/runtime_integration_test.c
```

Also executed:

```text
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
$ git diff --check
(no output; exit 0)
```

The owner's 13012/196 compatibility results were read, not claimed as independent
reruns here. No aggregate, boot, install, git write, schedule or nested agent.

## Portable reproduction

The following is the executed integration runner. Save as
`build/w46-audio-independent/verify_integration.py` after creating that directory,
then run the command above. To reconstruct the executed repair runner, replace
`tests/astra_wave45/runtime_integration_test.c` with
`tests/astra_wave45/audio_cleanup_retry_test.c` and add `,--wrap=malloc` to the
existing `-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap` argument. Save as
`verify_repair.py`. Requires installed GCC, Clang, pkg-config and SDL3; missing
dependencies fail rather than skip. Source list comes from AST literal reading
of the tracked Wave41 recipe, without executing that historical fixture.

```python
import ast, hashlib, json, os, pathlib, shlex, subprocess, tempfile
root=pathlib.Path.cwd()
run=pathlib.Path(tempfile.mkdtemp(prefix='freeze-',dir=root/'build/w46-audio-independent'))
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
```

## Handoff

FILES: modified `tests/astra_wave45/runtime_integration_test.c`; added this report,
`status/w46-audio-independent.md`, `outbox/w46-audio-independent.md` and ignored
`build/w46-audio-independent/` evidence. No production or other-lane files edited.

STATUS: DONE — repair independently accepted; historical fixture inversion green.

PROPOSALS: Root must commit the four audio production changes, repair regression
and this inverted fixture atomically, with their review/repair evidence. Do not
land the audio fix leaving the historical GAP assertion in tree. Add durable
focused-test recipe registration in its owning lane; hosts requiring completion
proof should use checked close and retain arenas while it is incomplete. No
coordinator-stage or further production change is requested by this review.

NEXT: Root reviews the recorded hashes and creates that atomic audio commit.

Final handoff check: the earlier global `git diff --check` passed, but a later
repeat exited 2 due to a concurrent unowned edit:

```text
Makefile:1079: trailing whitespace.
+## runtime/include/d2r/excel_compile.h, C11 -Wall -Wextra -Werror, [trailing space]
```

This reviewer did not edit the Makefile. Its owner/root should remove that trailing
space. A direct whitespace check of all four owned deliverable files passed;
final reviewed production/test hash drift is `[]`.
