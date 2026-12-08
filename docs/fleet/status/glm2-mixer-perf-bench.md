# glm2-mixer-perf-bench — wave 44

Current task: DONE. First tracked performance baselines for the render/
audio hot paths are published; the bench lane is complete.

Delivered:

- `tests/glm_wave2/mixer_perf_bench.c` — deterministic benchmark harness
  for the shipped audio hot path (mixer render grid N×M × friendly/hostile
  layouts, s16 device path, pull-callback streaming path, wavfile parse of
  authored PCM16 + IMA ADPCM fixtures). Median of K=7 timed runs after
  warmup + per-config calibration; stable `key: value` output; host
  fingerprint lines (CPU model/part, governor, compiler, build tag).
  Content is self-verified against four pinned FNV-1a hashes (composed
  16-voice render float + s16, both decoded WAV fixtures) so an
  optimization that changes output fails the measuring binary itself.
  Link set copied from the shipped audio lanes; TEB fakes as shipped.
- `docs/fleet/PERF_BASELINES.md` (100 lines) — all four grids (gcc/clang ×
  O0/O2) headline rows, date + commit-hash line, palette MPix/s citation
  (VIDEO_ABI.md §5; palette.c deliberately not re-benchmarked), documented
  raster skip (no wave-44 raster bench lane; prior wave-10 raster timing
  used a non-comparable ratio methodology), no-regression protocol
  (hash-pin gate + >10% median-slowdown signal on same host/build),
  honesty notes (aarch64 Linux host, not an Apple device run; relative
  tracking baselines only, no boot/gameplay).

Verification this session: all four builds compile clean `-Wall -Wextra
-Werror`, all four runs print `content_hash_pin: PASS` with identical
hashes (float=f1c7d043 s16=28d194a7 pcm16=14442c01 ima=d6b2db54), every
render config above the 48000 frames/s realtime floor, `make runtime`
PASS (mixer_test 7295 checks / 0 failures spot-checked), repo_guard clean.

No production source touched; no git writes; unique per-run dirs under
`build/glm2-mixer-perf/run-*`; runs single-threaded under `nice -n 10`.
