# Opt-in cinematic provider / surface-owner composition

`cine_surface_provider_bridge.h` provides a borrowed services context for the
existing w37 playback provider and w38 surface allocation owner. The host supplies
the actual owner, its exact native context identity, storage containing the current
owner-issued lock token, and a fallible monotonic clock with its own context.
`d2r_cine_surface_provider_bridge_services(&bridge)` returns a table for explicit
provider creation. Incomplete configuration yields an invalid all-zero table.
No registration, playback installation, allocation, lock acquisition or guest
publication occurs automatically.

Each surface request snapshots the current host token and calls
`d2r_cine_surface_owner_with_locked_destination`. The owner's scoped callback
adapts its extra arena parameter to the provider's callback. Return zero means
that callback ran exactly once, even when it returned failure; the provider
already captures its own nested copy result. Rejection calls nothing. The bridge
never supplies, caches or infers capacity, geometry or format, and never invokes
a second copy. Exact capacity comes from the successfully allocated native spec.

The host serializes bridge field updates and all provider calls. Keep the bridge,
current-token storage, owner/context and clock context alive through provider
destruction. Owner lock/use must run on the same pthread with the exact context;
stale lock/allocation generations fail owner validation. Updating token storage
does not itself acquire or authenticate a lock. Native publication must still
validate and publish guest records within an owner scope after acquiring the
lock; guest numeric addresses carry no generation. No reentry, cancellation,
longjmp or asynchronous callback use is allowed.

All arena mapping/protection/destruction actors must share the owner's external
gate. Owner calls acquire it internally; never enter those calls holding it.
Other actors, including binding open/close/destruction when they mutate mappings,
need host discipline around those operations. This bridge supplies no global
arena synchronization. Administrative owner release/protect/close can invalidate
a token under the shared gate; keep owner storage alive until all bridge calls
are quiescent. A closed owner rejects subsequent copy safely.

Teardown: quiesce guest/provider callers, uninstall playback explicitly, destroy
the provider (retain everything it borrows on failure), then destroy the owner
and bridge state. Owner close may precede provider destruction if owner storage
remains alive; subsequent copies reject. Arena-first destruction requires the
shared gate and no later provider callbacks. This module cannot prove host thread
quiescence or inspect ownership of the global callback installation.

**Production activation remains blocked.** Native graphics lock publication,
verified graphics-format mapping and shared arena gate adoption are absent.
There is no Glide implementation, real-game translation, presentation, audio,
boot activation or vendor parity claim. Existing provider/owner files remain
read-only. This closes their isolated composition gap only.

## Focused proof

The authored PE/IAT helper is reused unchanged from the established audio fixture.
The new test links actual import adapters, dispatch, CPU, PE, winshim, arena,
provider, binding, decoder bridge, frame session, copy and surface owner. The
only authored decoder seam is the low-level `cine` interface. An optional real
lane links FFmpeg against the existing private `build/dbg_bliz.bik`.
The native surface has fixed 644x244 geometry and pitch 2592, independently of
movie dimensions; logical capacity includes 13 additional bytes and is smaller
than the page-rounded mapping. Every pixel, padding and guard byte is checked
for both channel orders, through actual import-routed copy to the owner allocation.

Checks include absent lock, unlocked token, stale token after relock and after
release/reallocation at the same address, wrong context/base/pitch, owner close,
and failure inside the provider's scoped copy. A direct failing callback checks
exact allocation capacity, verifies the real mutex pin with trylock, and checks
admission remains zero despite callback return -7. Trylock after return proves
pin release; subsequent owner unlock/release/close succeeds. Import error paths
run in forked children and must reach the import-specific fatal trap. Same-process
failure checks verify untouched bytes and released gate. Teardown removes the
global table before provider destruction, leaves a movie open to verify decoder
cleanup, retains the closed owner through that destruction, then destroys the
owner and arena. Concurrent invalidation and unmap-failure retry belong to the
existing w38 owner suite; this new suite does not duplicate or claim those proofs.

## Reproduce

From repository root, save this Python block to
`build/w39-surface-compose/verify.py` (create its parent directory first), then run
`ulimit -c 0` and `python3 build/w39-surface-compose/verify.py`.
It freezes source inputs in a unique directory, records SHA-256s and exact commands,
and runs one nice-10 compiler at a time: GCC, Clang and Clang ASan/UBSan, each with
authored and real lanes. Missing private media or FFmpeg dependencies is failure,
not an implicit install or a skipped green lane. All media remains ignored.

```python
from pathlib import Path
import hashlib, json, os, shutil, subprocess, tempfile
out = Path(tempfile.mkdtemp(prefix='verify-', dir='build/w39-surface-compose'))
host = ['cine_surface_provider_bridge', 'cine_surface_owner', 'cine_playback_provider', 'cine_binding', 'cine_decoder_bridge', 'cine_frame_session', 'cine_frame_copy']
runtime = ['audio_stub_adapters', 'dispatch', 'cpu', 'pe_image', 'address_space', 'winshim']
paths = list(Path('runtime/include').rglob('*.h')) + list(Path('platform/host').glob('cine*.h'))
paths += [Path('platform/host/'+n+'.c') for n in host+['cine_ffmpeg']]
paths += [Path('runtime/src/'+n+'.c') for n in runtime]
paths += [Path('tests/astra_wave39/cine_surface_provider_bridge_test.c'), Path('tests/claude_wave4/audio_stub_test.c')]
manifest = {}
for p in paths:
    data = p.read_bytes(); dest = out/'src'/p
    dest.parent.mkdir(parents=True, exist_ok=True); dest.write_bytes(data)
    manifest[str(p)] = hashlib.sha256(data).hexdigest()
(out/'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n')
shutil.copyfile(__file__, out/'verify.py')
print('frozen:', out, flush=True)
(out/'authored').mkdir(); (out/'real').mkdir()
shutil.copyfile('build/dbg_bliz.bik', out/'real/movie.bik')
src = out/'src'
sources = [src/'tests/astra_wave39/cine_surface_provider_bridge_test.c']
sources += [src/('platform/host/'+n+'.c') for n in host]
sources += [src/('runtime/src/'+n+'.c') for n in runtime]
ffmpeg = subprocess.check_output(['pkg-config','--cflags','--libs','libavformat','libavcodec','libswscale','libswresample','libavutil'], text=True).split()
commands=[]
for label, cc, flags in [('gcc','gcc',[]),('clang','clang',[]),('san','clang',['-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer'])]:
    for lane in ['authored','real']:
        exe = out/(lane+'-'+label)
        cmd = ['nice','-n','10',cc,'-std=c11','-Wall','-Wextra','-Werror','-O1','-g','-DD2R_CINE_BINDING_PLAYBACK', '-I'+str(src/'runtime/include'),'-I'+str(src/'platform/host')]+flags+list(map(str,sources))
        if lane == 'real': cmd += ['-DD2R_CINE_BINDING_REAL', str(src/'platform/host/cine_ffmpeg.c')]+ffmpeg
        cmd += ['-pthread','-lm','-o',str(exe)]
        commands.append(cmd); (out/'commands.json').write_text(json.dumps(commands, indent=2)+'\n')
        result=subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        (out/(lane+'-'+label+'-compile.log')).write_text(result.stdout)
        if result.returncode: print(result.stdout); raise SystemExit(result.returncode)
        run=['timeout','60s','nice','-n','10',str(exe),str(out/lane)]
        commands.append(run); (out/'commands.json').write_text(json.dumps(commands, indent=2)+'\n')
        result=subprocess.run(run, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env={**os.environ,'ASAN_OPTIONS':'detect_leaks=1'})
        (out/(lane+'-'+label+'.log')).write_text(result.stdout)
        print(label, result.stdout, end='', flush=True)
        if result.returncode: raise SystemExit(result.returncode)
drift = [p for p,h in manifest.items() if hashlib.sha256(Path(p).read_bytes()).hexdigest()!=h]
(out/'drift.json').write_text(json.dumps(drift)+'\n'); print('input drift:', drift)
```

The final frozen run and actual output are recorded in
[worker status](status/w39-surface-compose.md). Green applies only to that
closure. No aggregate/canonical build was run. The strict metadata caller census
requires registration of the new fixture by its owner; see the worker outbox.
