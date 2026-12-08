# outbox — glm2-mixer-perf-bench (wave 44)

FILES:
- tests/glm_wave2/mixer_perf_bench.c (new; owned)
- docs/fleet/PERF_BASELINES.md (new; owned, 100 lines)
- docs/fleet/status/glm2-mixer-perf-bench.md (new; owned)
- docs/fleet/outbox/glm2-mixer-perf-bench.md (this file)

VERIFY (all commands run from repo root; real outputs):

1. Four grids built + run in one unique dir
   (`build/glm2-mixer-perf/run-baseline-*`), gcc/clang × O0/O2, flags
   `-std=c11 -<opt> -g -Wall -Wextra -Werror -ffp-contract=off
   -Iruntime/include -DBENCH_BUILD_TAG=...`; BUILD_OK, 4× exit 0:

   content_hash_pin: PASS (float=f1c7d043 s16=28d194a7 pcm16=14442c01 ima=d6b2db54)   [all 4 builds]

   gcc-O0    render 32v x1024f friendly: 623.06 µs/pass  0.6085 µs/frame   65.7M out-frames/s
   gcc-O0    render 32v x1024f hostile : 514.15 µs/pass  0.5021 µs/frame   97.6M out-frames/s
   gcc-O2    render 32v x1024f friendly: 163.36 µs/pass  0.1595 µs/frame  959.1M out-frames/s
   clang-O0  render 32v x1024f friendly: 629.76 µs/pass  0.6150 µs/frame   65.0M out-frames/s
   clang-O2  render 32v x1024f friendly: 144.16 µs/pass  0.1408 µs/frame  1.24G  out-frames/s
   (each build prints 22 `result:` lines; full grids in the run dir, and
   the headline rows for all four builds are published in
   docs/fleet/PERF_BASELINES.md; `bench: PASS (22 result lines, content
   pins hold, all configs above the 48000 frames/s realtime floor)`)

2. make runtime (tail):
   wavfile_test: 59 checks, 0 failures
   PASS runtime/wavfile
   runtime winshim: PASS
   PASS runtime/winshim
   spot check: `make runtime-module-mixer` →
   mixer_test: 7295 checks, 0 failures / PASS runtime/mixer / EXIT=0

3. python3 tools/repo_guard.py tree →
   repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

STATUS: done. Mixer render grid (4 voice counts × 2 block sizes ×
friendly/hostile), s16 path, streaming path, wavfile parse benches,
content-hash pins, host fingerprint, methodology, four published grids,
no-regression protocol, honesty notes. Raster skipped with documented
reason (no wave-44 raster bench lane; wave-10 ratio methodology not
comparable). No production edits; no boot; no Blizzard bytes.

PROPOSALS:
- Makefile (build owner): optional `test-mixer-perf-bench` lane wiring the
  pinned commands from the harness header; standalone `cc` lines work
  today, so this is convenience only. Full text in docs/fleet/
  PERF_BASELINES.md §Method.
- Any future mixer.c/wavfile.c optimization lane: cite a PERF_BASELINES.md
  row, re-run the pinned commands on the same host class, keep
  `content_hash_pin: PASS` — a changed pin is a correctness regression,
  not a tradeoff.
- A future raster lane should adopt this file's method (median-of-7,
  warmup, pins) before publishing numbers; current wave-10 raster data is
  ratio-based and not comparable.

NEXT: re-baseline after any audio-hot-path change lands; optionally add a
dispatch-counter cross-reference row (DISPATCH_COUNTER_MEASUREMENT.md) so
audio+dispatch costs can be read against one budget.
