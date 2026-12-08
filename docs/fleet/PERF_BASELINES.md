# Render/audio performance baselines — wave 44 glm2-mixer-perf-bench

Tracked baseline for the audio hot path (mixer + wavfile). Date:
2026-10-08 · commit `392417be326c2c864166eeb9c9226d6848ff0a1c`.
Host: Apple MacBook Pro (14-inch, M1 Max, 2021), **Linux-aarch64** (m1box),
cpu part 0x028, governor `schedutil`, single-threaded `nice -n 10`,
gcc 16.1.1, clang 22.1.8.

## Method (harness: `tests/glm_wave2/mixer_perf_bench.c`)

- Link set = the shipped audio lanes, nothing invented: `mixer.c wavfile.c
  audio_stub_adapters.c dispatch.c cpu.c pe_image.c address_space.c
  -pthread -lm` (+ two TEB fakes for winshim.c, as shipped).
- Deterministic content: authored s16 sources/RIFF fixtures, fixed-seed LCG;
  wall-clock is only the measurement, never the data. Warmup batch, then
  **median of K=7** timed runs (~25 ms, per-config calibration), MONOTONIC.
- `-ffp-contract=off` on all grids so **one content pin holds everywhere**:
  the composed 16-voice render (64x480 float + 480 s16) and both decoded
  WAV fixtures hash to pinned FNV-1a values — `float=f1c7d043 s16=28d194a7
  pcm16=14442c01 ima=d6b2db54`. An optimization that changes output fails
  the same binary that measures it (`content_hash_pin: FAIL`).
- Layouts: **friendly** = stereo 48 kHz rate-matched voices; **hostile** =
  mono 22050 Hz at native rate (every frame resamples); `render_s16` =
  device format; `render_stream` = pull-callback voices (ring + callback
  cost). Regenerate any grid exactly as pinned in the harness header (unique
  per-run dirs under `build/glm2-mixer-perf/`).

## The four grids (headline configs; full 22-line output regenerable via pins)

out-frames/s = output frames/sec; voice-frames/s = ×voices (mix work).
Single-voice rows measure per-pass overhead, not mix capacity; a/b = friendly/hostile.

| build | config | µs/pass | µs/out-frame | out-frames/s | voice-frames/s |
|---|---|---|---|---|---|
| gcc -O0 (`make` default) | render 1v x240f | 5.13 / 4.31 | 0.0214 / 0.0180 | 192G / 228G | = |
| gcc -O0 | render 32v x1024f | 623.1 / 514.2 | 0.6085 / 0.5021 | 65.7M / 97.6M | 2.10G / 3.12G |
| gcc -O0 | render_s16 16v x480f friendly | 159.84 | 0.3330 | 468.5M | 7.50G |
| gcc -O0 | render_stream 8v x480f friendly | 117.18 | 0.2441 | 856.1M | 6.85G |
| gcc -O0 | parse pcm16 | 261.7 µs | 49.9K MB/s in | | |
| gcc -O0 | parse ima | 519.7 µs | 1.02K MB/s in | | |
| gcc -O2 | render 1v x240f | 1.31 / 0.94 | 0.0055 / 0.0039 | 748G / 1046G | = |
| gcc -O2 | render 32v x1024f | 163.4 / 111.9 | 0.1595 / 0.1093 | 959M / 2.04G | 30.7G / 65.3G |
| gcc -O2 | render_s16 16v x480f friendly | 39.47 | 0.0822 | 7.70G | 123.2G |
| gcc -O2 | render_stream 8v x480f friendly | 25.51 | 0.0531 | 18.4G | 147.2G |
| gcc -O2 | parse pcm16 | 4.51 µs | 152K MB/s in | | |
| gcc -O2 | parse ima | 239.9 µs | 4.8K MB/s in | | |
| clang -O0 | render 1v x240f | 5.04 / 4.14 | 0.0210 / 0.0173 | 195G / 237G | = |
| clang -O0 | render 32v x1024f | 629.8 / 512.2 | 0.6150 / 0.5002 | 65.0M / 98.0M | 2.08G / 3.13G |
| clang -O0 | render_s16 16v x480f friendly | 154.93 | 0.3228 | 498.8M | 7.98G |
| clang -O0 | render_stream 8v x480f friendly | 131.40 | 0.2737 | 683.1M | 5.46G |
| clang -O0 | parse pcm16 | 152.2 µs | 147.6K MB/s in | | |
| clang -O0 | parse ima | 544.7 µs | 0.95K MB/s in | | |
| clang -O2 | render 1v x240f | 1.18 / 0.92 | 0.0049 / 0.0038 | 831G / 1067G | = |
| clang -O2 | render 32v x1024f | 144.2 / 109.1 | 0.1408 / 0.1065 | 1.24G / 2.15G | 39.6G / 68.8G |
| clang -O2 | render_s16 16v x480f friendly | 34.16 | 0.0712 | 10.3G | 164.4G |
| clang -O2 | render_stream 8v x480f friendly | 27.63 | 0.0576 | 15.6G | 125.1G |
| clang -O2 | parse pcm16 | 4.46 µs | 155.9K MB/s in | | |
| clang -O2 | parse ima | 56.3 µs | 89.2K MB/s in | | |

## Palette (cited, not re-measured) and raster (skipped, documented)

- Palette: the MPix/s methodology lives in `runtime/src/palette_test.c`;
  published numbers (`docs/reversing/VIDEO_ABI.md` §5, same host family):
  640x480 full frame **417.8 MPix/s at -O0**, **2864.9 MPix/s at -O2**.
  Audio rows use out-frames/s for the same comparability; palette.c was
  not re-benchmarked by this lane.
- Raster: no lane owns a raster.c benchmark in wave 44, and the only prior
  raster timing (wave-10 `tools/perf/experiments.py`) used ratio-vs-baseline,
  not throughput, so it is not comparable; a future raster lane should
  adopt this method + pins first.

## Budget reading (baseline, not a problem list)

A 10 ms quantum with 16 voices costs 160 µs at -O0 / 39 µs at -O2 (1.6% /
0.4% of one core); 32 voices at 1024 frames cost 0.62 ms at -O0 — >50x
realtime headroom unoptimized, >600x at -O2. Audio is not the bottleneck
at current scope; do not optimize it without a profile showing it there.

## No-regression protocol (how future lanes compare)

1. Rebuild with the exact pinned commands from the harness header (same
   host class; note your host line). Never compare across hosts.
2. The run must print `content_hash_pin: PASS` — otherwise output changed:
   correctness regression, stop, do not publish timing.
3. Compare headline rows (same config, same build): median slowdown >10% on
   any row is a regression signal — propose revert/justification with your
   own 7-run evidence. Same-build back-to-back noise measured ~<3% here.
4. Re-pinning = a lane that owns this file, with a new date + commit-hash
   line and unchanged content pins.

## Honesty notes

- **This aarch64 Linux host is not an Apple device run** (M1 Max hardware,
  Linux-aarch64; the macOS stack was never exercised). Numbers are relative
  tracking baselines for this host only, not shipping targets or FPS.
- Pins hold for IEEE float/double hosts with `-ffp-contract=off` (the
  audio-production-lane convention); x87 hosts would need their own pin.
- Single-threaded under `nice -n 10` with fleet lanes active; <10% deltas
  are noise. No boot/gameplay ran; production sources stayed read-only;
  full outputs live under untracked per-run `build/glm2-mixer-perf/` dirs.
