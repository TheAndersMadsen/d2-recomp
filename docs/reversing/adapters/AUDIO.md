# Native DirectSound adapter (1.14b)

Wave 10, 2026-10-07. `runtime/src/dsound_adapters.c` implements native C11
software PCM playback behind guest-memory `IDirectSound` / `IDirectSoundBuffer`
vtables. Synthetic guest calls produce verified PCM through `d2r_mixer`, and an
SDL3 dummy-device callback consumes nonzero output. This is **not yet proof of
audio from the running game or an iPhone**: host setup, target-table merging,
and the import ABI catalogue are owned by other agents. Requests and current
integration state are in `docs/fleet/outbox/audio-adapters.md` and the wave12
handoff `docs/fleet/outbox/w12-audio.md`. Wave12 adds explicit output ownership
hooks; lifecycle verification is recorded below.

## Reproducible binary inventory

Run `nice -n 10 python3 tests/astra_wave10/audio_inventory.py`. It reads the
private PE plus `build/ghidra/game114b_pcode.jsonl` and emits import identities,
public interface GUID locations, immediate references and candidate COM slot
call sites. Its local def-use analysis is intentionally limited: a vtable
offset candidate is not an inferred interface type. It also reads the current
`metadata/names/game114b_names.toml`; imported names remain evidence-tiered.

Ghidra MCP program `/Game.exe-11e940` reports analysis, code index and string
index complete. Read-only decompilation/xrefs used during this work are saved
only in `build/audio-adapters/inventory-*.json`. Some canonical functions,
including `0x5143f0`, are absent from the live Ghidra database; the canonical
P-code export supplies their instruction addresses. No disassembly or
decompiled game code is included here.

The PE imports DSOUND **statically by ordinal**, not through a required
LoadLibrary/GetProcAddress sequence on this path. `DSOUND.dll!1` is
DirectSoundCreate (stdcall, 12 argument bytes), and `!2` is
DirectSoundEnumerateA (stdcall, 8). The import identities match the primary
[Wine export specification](https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/dsound/dsound.spec).
WINMM imports **only `timeGetTime`**; no waveOut import is present. This import
inventory alone cannot exclude every possible dynamically resolved API.

| Operation | Verified instruction / data addresses |
|---|---|
| DirectSoundCreate | call `0x5122ae`, thunk `0x6b2684`, IAT `0x6cd05c` |
| DirectSoundEnumerateA | call `0x512703`, thunk `0x6b268a`, IAT `0x6cd060`, callback `0x511ba0` |
| Device SetCooperativeLevel (`+0x18`) | `0x5122f0`, priority level 2 |
| Device CreateSoundBuffer (`+0x0c`) | primary `0x512368`, secondary `0x5135e9` |
| Device GetCaps (`+0x10`) | `0x5123a8`, 96-byte DSCAPS |
| Primary SetFormat (`+0x38`) | `0x51244d`, PCM stereo 22050 Hz / 16 bit |
| Primary Play (`+0x30`) | `0x5125d8`, looping |
| Secondary Lock / Unlock (`+0x2c` / `+0x4c`) | refill `0x513376` / `0x51343b`; clear `0x5134e9` / `0x51352a` |
| Secondary Play (`+0x30`) | `0x51387f`, looping |
| GetStatus (`+0x24`) / Restore (`+0x50`) | `0x513905`, `0x5141b0` / `0x5141dc` |
| SetVolume (`+0x3c`) | `0x5139d1` |
| SetPan (`+0x40`) | `0x513a9d`, `0x513ad1`, `0x513ae1` |
| Stop (`+0x48`) | `0x5140ac`, `0x51400c`, periodic updater `0x5144f7` / `0x514550` |
| SetCurrentPosition (`+0x34`) | reset `0x514360`; Storm stream setup `0x416da3` |
| GetCurrentPosition (`+0x10`) | periodic updater `0x514580` |

Public GUIDs in the PE: IDirectSound `0x6df6a0`, IDirectSoundBuffer `0x6df6b0`,
IDirectSound3DListener `0x6df6c0`, IDirectSound3DBuffer `0x6df6d0`,
IDirectSoundNotify `0x6df700`, IKsPropertySet `0x6df710`.
The canonical export finds immediate references to **3DBuffer** in
`0x512250` and `0x513550`, and to **IKsPropertySet** in the same routines.
The EAX property interface uses Set (`+0x10`) and QuerySupport (`+0x14`).
3D distance and position methods are visible at `0x51437a` (`+0x40`),
`0x514390` (`+0x44`), and `0x513b24` (`+0x4c`). Those offsets belong to the
3D interface, not the similarly numbered ordinary buffer methods.

No immediate reference to IDirectSoundNotify or the 3D listener GUID was
found by that scan; Ghidra had no corresponding symbol/xref result. GUID
presence is **not** proof of notification use. No notification method is
claimed as verified. The observed updater polls cursors/status.

Initialization `0x5126e0` tries 3D+EAX, then 3D, then software stereo. This
adapter rejects 3D/hardware/notification buffer requests explicitly and
returns E_NOINTERFACE for unsupported QueryInterface requests, selecting the
existing final fallback. It never advertises fictitious hardware 3D buffers.
`-ns` still skips sound initialization at the game configuration layer.

### Streaming music and speech

`0x513550` allocates 0x20000/0x40000-byte secondary buffers; `0x5148a0` builds
22050-Hz, 16-bit PCM formats. `0x513770` prepares memory-backed PCM;
`0x513310` copies into locked spans, and `0x5143f0` polls the play cursor,
refills and stops channels. `0x513840` starts the buffer looping, so source
end/stream refill remains the game's responsibility, not a one-shot host WAV.

Music selection `0x512b40` chooses music paths and enters `0x513f10`, which
passes the existing secondary buffer into Storm's stream path `0x4169f0`.
That routine reads a RIFF/WAVE header and reaches buffer create/volume/pan/seek
sites (`0x416cb8`, `0x416ce7`, `0x416d04`, `0x416da3`). The live decompiler
marks portions of that routine unreachable, so its recovered prototype is
not treated as complete. Stream cursor query goes through `0x513b50` →
`0x413930`; stream state lives at sample-object offset `+0x48`.
The native adapter supplies the shared PCM-buffer mechanism for music,
effects and speech; **a real speech asset playback trace remains unverified**.
Client sound playback `0x4dd0d0` selects a memory path (`0x4dd1e7` calls
`0x513770`, then `0x513840`) versus a streamed path (`0x4dd271` calls
`0x513f10`) from sound-record byte `+0x4f`. It also reads NPC Speech settings
through `0x512e20`. This establishes the client/Storm streaming route without
asserting that a specific speech file has already played in the native host.

Names currently supplied by the naming owner: `0x511950` =
`BINK_PlayVideoFile`, `0x5126e0` aliases `boot_sound_init`, and `0x5129f0` =
`D2SOUND_10032`; all three are marked medium confidence. The latter queries
the music stream's active state through `0x513dd0`. These names supplement,
rather than replace, the address/call-site evidence.

### Bink cinematic audio

The PE imports `_BinkSetSoundSystem@8` and `_BinkOpenDirectSound@4` at
`0x6cd530` / `0x6cd534`. Video paths `0x50df40`, `0x511950`, `0x6bd3d0`
pass the latter as the sound-system callback, with a zero context, before
BinkOpen. SetSoundSystem calls occur at `0x50df80`, `0x511998`, `0x6bd418`.
The remaining Bink imports cover open/close, wait, frame decode/advance and
pixel copy. The current Bink import adapters still return failure/zero.
Native FFmpeg cinematic playback is a separate host layer; this change does
not manufacture a Bink callback pointer or claim its imports play audio.

## Implementation contract

- Guest COM objects are VirtualAlloc-backed arena addresses containing
  32-bit vtable pointers. The vtables contain synthetic native dispatch
  identities, not x86 instructions or native pointers truncated to 32 bits.
  All 11 device and 21 buffer method stack layouts, including `this`, are
  independently checked by guest calls.
- Software secondary buffers accept PCM unsigned 8-bit / signed little-endian
  16-bit, mono/stereo, 100..200000 Hz. Descriptor sizes 20 and 36 are accepted;
  buffer sizes must be whole frames, at most 16 MiB. Storage and lifetime are
  refcounted; DuplicateSoundBuffer shares sample storage with independent
  controls/cursors. The process object pool has 144 slots (devices and buffers).
- Lock returns one span or two circular spans; FROMWRITECURSOR and ENTIREBUFFER
  are supported. With no second-span outputs, a wrapped request stops at the
  end as documented by [Microsoft](https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ee418073(v=vs.85)).
  Only one lock per shared storage may be outstanding. Unlock checks the
  owner, pointers and lengths and copies the submitted bytes into native PCM.
  Audio rendering never reads guest memory or in-progress guest writes.
- Play/Stop/loop state persists independently of transient mixer voices.
  Stop preserves position, Play resumes, SetCurrentPosition seeks to the
  containing frame, and a finished non-looping buffer stops at zero. Repeated
  Play changes loop mode without resetting position. Software buffers do not
  become lost; Restore succeeds. Status exposes PLAYING and LOOPING accurately.
- Volume is -10000..0 hundredths of dB; pan is -10000..10000; frequency 0
  restores the source rate. Controls require the requested capability flag.
  The mixer applies volume and pan. The adapter's 32.32 source phase resamples
  PCM with linear interpolation into 256-frame-or-smaller temporary voices;
  interpolated values quantize toward zero to signed 16-bit. No wall clock is
  involved, so output and cursor progress are deterministic for a given
  sequence of calls/render sizes. This is a software resampler, not a claim
  of bit identity to Windows driver resampling.
- GetCurrentPosition reports rendered source bytes. The write cursor leads
  by a conservative 10 ms of source frames, capped at buffer-frames minus one,
  and equals the play cursor while stopped. It is not physical speaker/DAC
  position: SDL device latency is outside this adapter.
- Cooperative NORMAL/PRIORITY/EXCLUSIVE levels are recorded; primary SetFormat
  requires priority or higher. WRITEPRIMARY and primary writes are explicitly
  unsupported. Primary playback reports progress but contributes no PCM.
  Window focus/exclusive-device arbitration is not implemented.
- Guest range validation matches the existing adapters: mapped ranges are
  checked; guarded arena access traps on disallowed page permissions. The
  adapter does not claim complete HRESULT parity for malformed read-only
  output pointers. Setup/teardown and guest VM changes require normal process
  lifetime synchronization.
- A mutex serializes COM controls with render and committed PCM publication.
  The adapter owns a dedicated mixer, sized to the object pool. Each submitted
  sample survives through the render pass in which its temporary voice ends.
  No sample/voice allocation occurs on the adapter's render path. The current
  implementation is correctness-first: the mutex can block the audio thread.

Method ordering and GUIDs follow the public
[mingw-w64 DirectSound declarations](https://raw.githubusercontent.com/mingw-w64/mingw-w64/master/mingw-w64-headers/include/dsound.h).
GetFormat, GetCaps, QueryInterface/refcounting, Compact and speaker configuration
are implemented for the supported software/stereo subset. Initialize returns
ALREADYINITIALIZED. DS8 effects, hardware spatialization/EAX, notifications,
capture and codec decoding are outside this adapter.

## Host wiring and silent mode

1. Initialize the guest arena/dispatcher, then call
   `d2r_dsound_init(mem, D2R_DSOUND_MIX)` and
   `d2r_register_dsound_adapters()` during quiescent process setup.
2. Merge `d2r_dsound_targets(&count)` into the sorted game/native gfx target
   table. The adapter reserves one guest page at `0xD2A00000`; entry identities
   are `0xD2A00100`, `0xD2A00110`, and `0xD2A00200..0xD2A003F0`.
   Reinstalling gfx with an old unmerged table would drop these methods.
3. Initialize SDL audio on the host, then call
   `d2r_dsound_output_open(&hooks, host_context)`. Supply typed wrappers:
   `open(user, render, render_user)` returns
   `d2r_sdl_audio_open_renderer(render, render_user)`;
   `start(user, stream)` returns `d2r_sdl_audio_start(stream)`;
   `close(user, stream)` calls `d2r_sdl_audio_close(stream)`.
   Unused `user` parameters can be ignored. Do not cast function pointers to
   avoid the wrappers. Open returns a paused stream, start returns zero on
   success, and close must join all callbacks even after failed start.
   The runtime copies the hook table and owns the returned stream until close.
   Host CoreAudio selection on Apple is SDL's responsibility.
4. Lifecycle interruptions call `d2r_dsound_set_paused(1)`; rendering then
   produces silence without advancing cursors. Resume with `(0)`, using the
   OR of background/interruption/other host pause reasons. Opening or closing
   output never clears pause. To replace a device/route, close output and
   reopen; buffers, play flags and cursors survive. Open failure returns -1,
   leaves COM state intact and can be retried. Failed start closes its stream.
5. Serialize init/open/close/shutdown on the host lifecycle thread. Stop/join
   guest activity, then call `d2r_dsound_shutdown()` before winshim/arena
   teardown. Shutdown automatically closes and joins the attached renderer
   **before** locking and freeing adapter state; it can therefore handle live
   COM objects, duplicate storage and outstanding guest locks without a
   callback/mutex join deadlock. Quit the host SDL audio subsystem afterward.
   Host context must outlive close. Hooks may render/use COM/pause, but must
   not recursively call lifecycle APIs. Manual render must not run alongside
   attached output or it will advance cursors twice. A renderer opened outside
   these hooks still requires explicit host close/join before shutdown.

`d2r_dsound_output_close()` and shutdown are idempotent. Output attachment is
accepted only for an initialized MIX adapter, with all three hooks present and
no attached output. The process-global single-session limitation remains;
this does not add concurrent independent game sessions.

For deterministic offline output, use MIX and call `d2r_dsound_render` manually;
no output is opened unless the host explicitly supplies hooks.
`D2R_DSOUND_SILENT` retains all buffer semantics and
advances time when rendered but emits zero PCM. `D2R_DSOUND_DISABLED` returns
NODRIVER from Create/Enumerate. The old failure-stub registration is unchanged.

## Verification

The runner always creates a new directory under `build/w12-audio/`, freezes project
compilation sources/headers under `source/`, records SHA-256 in `inputs.json`,
reports live drift at compile completion in `drift.json`, logs the exact compiler
command, and checks the resulting WAV with Python's
independent stdlib reader. It writes 100 ms of 1 kHz square-wave PCM through
guest Create → Lock → stores → Unlock → Play → native render.
The synthetic PE lane also binds DSOUND ordinals through the real import
dispatcher with explicit ABI contracts; the COM lane tests every method's
stdcall cleanup. Default optimization matches Makefile's O0; sanitizer builds
use O1, and `--opt 1`/`--opt 2` request optimized verification explicitly.

```sh
nice -n 10 python3 tests/astra_wave10/audio_run.py --cc gcc
nice -n 10 python3 tests/astra_wave10/audio_run.py --cc clang
nice -n 10 python3 tests/astra_wave10/audio_run.py --cc gcc --sanitize
nice -n 10 python3 tests/astra_wave10/audio_run.py --cc clang --sanitize
nice -n 10 python3 tests/astra_wave10/audio_run.py --cc clang --sanitize --sdl
```

The optional SDL lane sets `SDL_AUDIO_DRIVER=dummy`; it proves native callback
flow and nonzero PCM, not audible hardware output. The default source is the published
`platform/host/sdl_audio.c`. Wave12's SDL lane uses the owned open/close hooks
and shutdown while COM objects are still live, then verifies the callback
counter stops and guest allocations are released. The non-SDL lane additionally
covers invalid/missing hooks, failed open/start cleanup, copied hook tables,
double open/close/shutdown, paused reopen, device lifetime held by duplicated
buffers, extra references, outstanding Lock, and successful adapter restart.
A backend close worker invokes the supplied renderer while close joins it.
Current executed results are in `docs/fleet/status/w12-audio.md`; predecessor
history and old aggregate failures remain in `status/audio-adapters.md`.
The reserved build-steward gate is not duplicated by this bounded package.
