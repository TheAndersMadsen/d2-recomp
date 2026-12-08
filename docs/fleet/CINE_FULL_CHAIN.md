# Authored cinematic full-chain host test

`tests/astra_wave42/cine_full_chain_test.c` composes the real cinematic import
adapters, dispatcher, binding, playback provider, decoder bridge, frame session,
frame copy, graphics-lock publication, surface owner/bridge, packed presenter and
SDL3 dummy/software backend in one executable. Production sources are read-only.

The only decoder seam is an explicitly authored 56-byte `RAW2` fixture: a small
header and two 3x2 RGBA frames. Test implementations of the low-level `cine.h`
interface parse its bytes and supply exact 25/1 metadata. This is **not** Bink or
FFmpeg decoding evidence. The production bridge requires verified Bink metadata;
an arbitrary tiny FFmpeg clip cannot enter that binding without a metadata seam.
No private clip lane is implemented or run here. Existing real-clip bridge
results remain separate evidence, not an end-to-end real-movie claim.

## Assertions and scope

- The unchanged authored PE/IAT builder in
  `tests/claude_wave4/audio_stub_test.c` routes BinkOpen, BinkWait, BinkDoFrame,
  BinkCopyToBuffer and BinkNextFrame through real import dispatch. Every call
  checks stack balance, result and absence of traps. Opening before explicit
  callback installation fails without opening the decoder. Closing the original
  file handle immediately after open proves subsequent playback uses owned data.
- A native 3x2 surface has pitch 20 and exact capacity 41, independently of the
  movie header. Graphics publication supplies copy base/pitch through the guest
  record and preserves its other three words. Both BGR0 and RGB0 copies of both
  frames check every byte of the 4096-byte allocation, including padding and
  page guards. Presenter drawing preserves those bytes.
- Upload callbacks compare every packed pixel against independent literal RGB
  expectations and require opaque alpha, despite varying source alpha. Every
  backend callback verifies the owner gate is released and delegates to actual
  SDL. Four renderer readbacks compare all 18 RGB bytes plus dimensions and EOF;
  no scaling or image tolerance masks channel or row errors.
- Repeated DoFrame calls decode only once per frame. Wait transitions from not
  due to due at the authored 40 ms interval; this is a two-frame scheduling
  check, not a long-duration fractional-rate accuracy claim.
- Direct production provider calls reject absent/unlocked/closed graphics.
  A read-only snapshot of the first owner token is attached to a separate local
  bridge. It rejects after relock and after same-address reallocation, while
  the fresh graphics services still present. No internal graphics bridge/token
  is mutated. Rejected draws cause no backend upload/present. Failures are
  checked directly, not claimed as import-routed fatal-error coverage.
- The real surface service runs a callback with its mutex pinned and releases
  it afterwards. Teardown closes graphics, uninstalls callbacks, destroys the
  provider with its movie still open, destroys presenter before SDL, then
  graphics and arena. Decoder opens/closes balance 1/1, decode count is 2,
  uploads/presents are 6/6, and backend surface creation/destruction is 1/1.
  Provider and graphics guest mappings are absent after their respective cleanup.

No live Glide routing, game boot/retranslation, audio playback, Apple release,
full movie parity, concurrency proof or activation is claimed. The accepted
frozen early Linux gameplay closure is independent. The test needs SDL3 already
installed; no dependencies are installed by the recipe. Assertions must remain
enabled (do not compile with `NDEBUG`).

## Reproduce a frozen source-only run

From the repository root, create `build/w42-cine-full-chain/`, save the following
block as `build/w42-cine-full-chain/verify.py`, and run:

```sh
python3 build/w42-cine-full-chain/verify.py > build/w42-cine-full-chain/verify.log 2>&1
```

Each invocation creates a unique ignored `run-*` directory, freezes source and
header inputs before compiling, records SHA-256 input hashes and exact commands,
and writes separate compiler/test logs and per-compiler readbacks. GCC, Clang,
and Clang ASan/UBSan run sequentially with one nice-10 compiler at a time and
120-second compiler / 30-second executable bounds. Input drift fails the recipe.
No aggregate build, install, git write or boot is performed.

```python
from pathlib import Path
import hashlib, json, os, shlex, shutil, subprocess, tempfile
root = Path.cwd()
base = root/'build/w42-cine-full-chain'
out = Path(tempfile.mkdtemp(prefix='run-', dir=base))
src = out/'src'
host = ['cine_packed_present', 'cine_graphics_lock', 'cine_surface_owner', 'cine_surface_provider_bridge', 'cine_playback_provider', 'cine_binding', 'cine_decoder_bridge', 'cine_frame_session', 'cine_frame_copy', 'sdl_video', 'sdl_input']
runtime = ['audio_stub_adapters', 'dispatch', 'cpu', 'pe_image', 'address_space', 'winshim']
test = Path('tests/astra_wave42/cine_full_chain_test.c')
paths = list(Path('runtime/include').rglob('*.h')) + list(Path('platform/host').rglob('*.h'))
paths += [Path('platform/host/'+n+'.c') for n in host]
paths += [Path('runtime/src/'+n+'.c') for n in runtime]
paths += [Path('tests/claude_wave4/audio_stub_test.c'), test]
manifest = {}
origins = {}
for p in paths:
    origin = p
    data = origin.read_bytes(); dest = src/p
    dest.parent.mkdir(parents=True, exist_ok=True); dest.write_bytes(data)
    manifest[str(p)] = hashlib.sha256(data).hexdigest(); origins[str(p)] = origin
(out/'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n')
shutil.copyfile(__file__, out/'verify.py')
print('FROZEN', out, flush=True)
sources = [test]+[Path('platform/host/'+n+'.c') for n in host]+[Path('runtime/src/'+n+'.c') for n in runtime]
flags = shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','sdl3'], text=True))
commands = []
def run(cmd, label, env=None):
    commands.append(cmd); (out/'commands.json').write_text(json.dumps(commands, indent=2)+'\n')
    print('+', shlex.join(cmd), flush=True)
    result = subprocess.run(cmd, cwd=src, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, timeout=180)
    (out/(label+'.log')).write_text(result.stdout)
    print(result.stdout, end='', flush=True)
    if result.returncode: raise SystemExit(result.returncode)
for label, cc, san in [('gcc','gcc',[]),('clang','clang',[]),('san','clang',['-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer'])]:
    exe = out/label; lane = out/(label+'-data'); lane.mkdir()
    cmd = ['timeout','120s','nice','-n','10',cc,'-std=c11','-Wall','-Wextra','-Werror','-O1','-g','-DD2R_CINE_BINDING_PLAYBACK','-Iruntime/include','-Iplatform/host','-ffunction-sections','-fdata-sections']+san+list(map(str,sources))+['-Wl,--gc-sections','-pthread','-lm']+flags+['-o',str(exe)]
    run(cmd, label+'-compile')
    run(['timeout','30s','nice','-n','10',str(exe),str(lane)], label, {**os.environ,'SDL_VIDEODRIVER':'dummy','SDL_RENDER_DRIVER':'software','ASAN_OPTIONS':'detect_leaks=1'})
drift = [p for p,h in manifest.items() if hashlib.sha256(origins[p].read_bytes()).hexdigest()!=h]
(out/'drift.json').write_text(json.dumps(drift)+'\n'); print('DRIFT', drift, flush=True)
if drift: raise SystemExit(1)
```

## Recorded evidence

Final frozen run and exact commands/results are in
[worker status](status/w42-cine-full-chain.md). Root owns integration. Registering
this opt-in SDL test in focused recipes is proposed separately in
`outbox/w42-cine-full-chain.md`; the Makefile is not owned by this worker.
