# Native audio stack (`wavfile` + `mixer` + SDL3 output)

Status: **implemented + verified on Linux** (2026-10-08). This is the
portable engine the future DirectSound adapter will drive. No SDL in the
core: `d2r_mixer_render` is deterministic and unit-tested headless; SDL3
appears only in the host backend and the `d2r_sound` CLI. The DSOUND
ordinal imports themselves remain failure stubs
([AUDIO_STUBS](../reversing/adapters/AUDIO_STUBS.md)); wiring the mixer
into the recompiled game is the next milestone.

```
runtime/include/d2r/wavfile.h   RIFF WAVE -> normalized s16 (bounds-checked)
runtime/src/wavfile.c             PCM 8/16 mono/stereo + IMA ADPCM
runtime/src/wavfile_test.c        59 checks incl. deterministic fuzz loop
runtime/include/d2r/mixer.h     fixed-format mixer core (SDL-free, libm-free)
runtime/src/mixer.c               voices, DS-style controls, render path
runtime/src/mixer_test.c          exact-math + streaming + threaded stress
platform/host/sdl_audio.h       SDL3 output backend (host side)
platform/host/sdl_audio.c         stream callback + build/d2r_sound CLI
platform/host/host.mk           `make sound` target (addition)
```

## 1. wavfile — asset bytes to samples

`d2r_wav_parse(data, size, &out)` takes exactly what `d2r_mpq_read_file`
returns for the game's `.wav` assets (the MPQ reader has already undone
the Huffman/ADPCM *archive* compression — see [MPQ_NATIVE](../reversing/MPQ_NATIVE.md))
or any loose file, and produces normalized interleaved s16:

| Input | Behaviour |
|---|---|
| PCM tag 1, 8-bit unsigned | `(b ^ 0x80) << 8` (so 0x80 -> 0, 0x00 -> -32768) |
| PCM tag 1, 16-bit LE | copied as-is |
| IMA ADPCM tag 0x11, mono/stereo | decoded per the public Intel/DVI spec; block-header predictor counts as the first sample (`per_block = body*2+1` mono, `body+1` stereo); short final block tolerated |
| WAVE_FORMAT_EXTENSIBLE | sub-format tag read from the GUID prefix |
| extra/unknown chunks, odd sizes + pad, `data` size larger than the buffer | skipped / decoded from what is actually there |

Rejected (never read out of bounds): not RIFF WAVE (`ERR_FORMAT`), missing
fmt/data, rate 0, ADPCM block_align below header size (`ERR_CORRUPT`),
>2 channels, PCM bits other than 8/16, IEEE float (`ERR_UNSUPPORTED`).
The parser trusts no declared size: all walks use uint64 math against the
buffer length, and a deterministic PRNG fuzz loop (4000 iterations, valid
file + mutations) runs under ASan/UBSan.

## 2. mixer — the DS-shaped voice engine

Device format is fixed: `D2R_MIXER_RATE` 48000 Hz, stereo, interleaved
float32. Sources are s16 interleaved mono/stereo at any rate.

DirectSound mapping (what a future `IDirectSoundBuffer` adapter implements
on top):

| DS call | mixer equivalent | exact rule |
|---|---|---|
| `SetVolume(cdb)` | `volume_cdb` / `set_master` | hundredths of dB, 0 = unity, `DSBVOLUME_MIN` (-10000) = silence; `d2r_mix_db_to_linear` returns exactly 1.0f / 0.0f at the endpoints, otherwise 10^(cdb/2000) (rel. err < 1e-9, libm-free so render is bit-identical cross-platform) |
| `SetPan(pan)` | `pan` | -10000..10000; negative attenuates RIGHT, positive LEFT, by \|pan\|/100 dB; extremes make the panned-against channel exactly 0 |
| `SetFrequency(hz)` | `frequency` | replaces the buffer rate: step = hz/48000 source samples per output frame, pitch factor vs native = hz/src_rate; linear interpolation at 32.32 fixed point |
| `Play(looping)` | `d2r_mixer_play` | `loop_count`: 0 once, N repeats, `D2R_MIXER_LOOP_FOREVER` |
| `Stop()` | `voice_stop` / `stop_all` | takes effect at the next render pass start; the pass that retires the voice frees it and invalidates the handle (slot+generation, like asset_io) |
| streaming buffers | `opts.stream.read` | pull callback fills s16 frames at the source rate on the render thread (4096-frame ring); returning 0 ends the voice |

Voices mix additively in slot order into a zeroed buffer; master volume is
applied after the per-voice gains. `d2r_mixer_render(m, float *out, frames)`
is deterministic (same call sequence -> bit-identical output) and is the
unit-test surface; `d2r_mixer_render_s16` is the clamp+round convenience.

### Threading

One C11 `atomic_flag` spinlock guards the control domain (state,
generation, volume/pan/frequency, stop request, slot allocation) in tiny
copy-only sections. The render pass snapshots parameters under the lock,
then mixes outside it; streaming callbacks run outside the lock and must
not re-enter the mixer. Voice retirement (FREE + generation bump + ring
free) happens only on the render thread, so no control call can free
memory that is being mixed. Verified: a 4000-op play/stop/param stress
thread against a continuous renderer is clean under ThreadSanitizer.

## 3. SDL3 output (`platform/host/sdl_audio.c`)

`d2r_sdl_audio_open(mixer)` opens the default playback device as a
float32/48 kHz/stereo `SDL_AudioStream` whose callback renders
`d2r_mixer_render` in 512-frame blocks; SDL converts to the device's real
format. The stream starts paused (`d2r_sdl_audio_start` resumes). The
generic `d2r_sdl_audio_open_renderer(fn, user)` lets a future Bink/
cinematic path feed any render function. The context pointer rides the
stream's property group so `close` frees it after the callback joins.

### `build/d2r_sound` CLI

```sh
make sound
# headless (no audio device at all): MPQ -> wavfile -> mixer -> WAV dump
build/d2r_sound --mpq-dir priv/game/1.14d \
    --wav 'data\global\sfx\cursor\button.wav' --dump build/sound_button.wav
# live playback through SDL3 (SDL_AUDIODRIVER=dummy works headless)
SDL_AUDIODRIVER=dummy build/d2r_sound --mpq-dir priv/game/1.14d \
    --wav 'data\global\music\Act1\town1.wav' --loop --device --seconds 2
```

Options: `--volume CDB --pan N --freq HZ --master CDB --loop --seconds N
--dump OUT.wav --device --info --file PATH.wav`. Archives are probed in
game order (d2sfx, d2music, d2xmusic, d2speech, d2data, d2exp, patch_d2,
d2char, d2xtalk). The dump is written as a 48 kHz stereo s16 WAV with the
sample count you asked for; `--info` on the dump parses it back through
our own wavfile (closed loop).

## 4. Verified (this box, Linux aarch64, glibc 2.43)

- `make runtime` module loop:
  - `wavfile_test: 59 checks, 0 failures` (PCM exactness, chunk walking,
    lying sizes, unsupported rejection, IMA mono/stereo against hand
    constants AND an independent test-side decoder, truncation, 4000-iter
    fuzz).
  - `mixer_test: 7295 checks, 0 failures` (silence, unity = input exactly,
    -600 cdb ratio, hard pan, -6 dB pan, master -20 dB, infinite/finite
    loop boundaries, wrap interpolation, 3 resample ratios by zero-cross
    count, stop mid-buffer, handle invalidation, slot reuse, s16
    roundtrip, streaming incl. >ring streams, threaded stress).
- Sanitizers: both suites ASan+UBSan clean with leak detection; mixer
  ThreadSanitizer clean (fixed one real race: `set_frequency` wrote the
  render-domain step under the lock while the mix loop read it).
- Real-asset pipeline, headless dumps (full output in the verification
  section of the report that added this):

```
source : data\global\sfx\cursor\button.wav (d2sfx.mpq, 3302 bytes)
format : 22050 Hz, 1 ch, tag 1, 16 bits, 1629 frames (0.074 s)
dump   : build/sound_button.wav: 48000 frames (1.000 s) of 48 kHz stereo s16
mix    : peak 5175 / 32767, mean-square 16026.7, active voices left 0

source : data\global\music\Act1\town1.wav (d2music.mpq, 21805760 bytes)
format : 22050 Hz, 2 ch, tag 1, 16 bits, 5451409 frames (247.229 s)
dump   : build/sound_town1.wav: 240000 frames (5.000 s) of 48 kHz stereo s16
mix    : peak 4286 / 32767, mean-square 1056125.8, active voices left 1
```

  An independent Python WAV walker confirmed both dumps: exact frame
  counts (48000 / 240000), 48000 Hz stereo 16-bit, peak 5175 / 4286 —
  non-silent. The 2 s town1 dump also ran ASan+UBSan clean end to end
  (21.8 MB MPQ decode -> parse -> mix).
- `SDL_AUDIODRIVER=dummy` live playback of button.wav through the SDL3
  stream callback: clean start/stop.

## 5. Gaps / next steps

- **DirectSound adapter**: `d2r_register_audio_stubs` still returns
  `DSERR_NODRIVER` for the opt-in DSOUND ordinals. The mixer API is
  deliberately DS-shaped (handles, cdb attenuation, pan, SetFrequency,
  loop flags) so the adapter is mostly translation; it needs the ordinal
  ABI verification tracked in AUDIO_STUBS.md first.
- **Bink/Smacker audio** stays silent (BinkSetSoundSystem etc. are stubs);
  the `d2r_sdl_audio_open_renderer` hook is where a cinematic decoder
  would attach.
- Streaming voices decode fully in memory today (asset_io decodes whole
  files). A sector-streaming `mpq.h` API would let music tracks avoid the
  full-buffer cost (town1 costs ~21 MB resident).
- Resampling is linear only ("or better" is future work); no anti-alias
  filter, same class of resampler DirectSound used.
- Mixer render is not thread-safe against a *second* concurrent renderer
  (one render caller at a time, like DirectSound's single primary buffer).
