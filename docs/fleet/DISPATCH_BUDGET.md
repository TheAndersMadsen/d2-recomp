# DISPATCH_BUDGET.md — one budget view: dispatch cost × audio realtime floor

Owner: `glm2-dispatch-budget` (wave 44). Evidence-only: no production edits, no
boot, no game bytes. Date 2026-10-08, worktree commit at writing; host =
PERF_BASELINES host (Linux-aarch64 M1 Max, nice -n 10, single-threaded;
gcc 16.1.1). Cross-references: PERF_BASELINES.md, DISPATCH_COUNTER_MEASUREMENT.md,
FRAME_PROFILE.md, ADAPTER_DEBT.md.

## 1. Measurement mechanisms that exist today (inventory)

- Global dispatch counters: `d2r_dispatch_stats` {shim_calls, unresolved},
  seq_cst `atomic_fetch_add` per shim call/unresolved (dispatch.c:372,381),
  read via `d2r_dispatch_get_stats()` (dispatch.h:169).
- Per-adapter call accounting (each with a stats getter/reset):
  audio stubs (per-stub `d2r_audio_stub_info_at`, `total_calls`,
  audio_stub_adapters.h:144-160), kernel32_w (:183), kernel32_sync (:114),
  process_min (:142), user32 (:76), winsock (:34), socket_stub (:125),
  misc (:103), d2gfx `slot_calls[]` (d2gfx_driver.h:155), mpq (:154).
- Boot-side per-import counter: `boot_slot.calls` (traced_call, seq_cst;
  FRAME_PROFILE.md) — counts, not timing.
- Bench targets: `tests/astra_wave28/dispatch_counter_bench.c` (dispatch+counter
  ns/dispatch), `tests/glm_wave2/mixer_perf_bench.c` (audio hot path),
  `tools/recomp/profile_boot_report.py` (import counts from frozen reports),
  `tools/mine_boot_reports.py` (reached-frequency hotspots, ADAPTER_DEBT.md).
  Frozen w28 evidence: `build/w28-counter-bench/run-7dv_de37/` (`check.py` PASS).

## 2. Measured per-dispatch cost (hot cache, toy shim, single thread)

Live run this lane (portable direct build, 27 samples, medians of 9 rounds ×
2,000,000 dispatches; command in §5/U0):

| mode        | wall ns/disp | cpu ns/disp |
|-------------|-------------|-------------|
| no counter  | 19.81       | 19.77       |
| +seq_cst    | 20.80       | 20.76       |
| +relaxed    | 20.82       | 20.76       |

seq_cst-minus-none = +0.99 ns/dispatch; relaxed-minus-seq = +0.001 ns (no
advantage). Matches the frozen w28 study (18.23/19.20/19.22 wall gcc -O2,
+0.99 ns) in shape and delta; gcc -O0 whole path = 57.1 ns (frozen only, not
re-run here). `check.py` on the frozen run: PASS hashes=51 builds=3 samples=81.

## 3. Audio realtime floor translated

48,000 out-frames/s ⇒ **20.83 µs per out-frame**; a 480-frame callback = 10.0 ms;
1024-frame = 21.3 ms. Measured mixer cost per out-frame (PERF_BASELINES, 16-voice
friendly render_s16): 0.333 µs at -O0 (1.6% of floor), 0.082 at gcc -O2 (0.39%),
0.071 at clang -O2 (0.34%). Per **dispatch**: 19.81 ns = 0.095% of one out-frame.

## 4. Budget view — measured vs projected

| line | value | status |
|---|---|---|
| dispatch hot path + toy shim | 19.81 ns (wall median, §2) | MEASURED |
| + per-slot seq_cst counter | +0.99 ns | MEASURED |
| relaxed vs seq_cst counter | +0.001 ns (Δ≈0) | MEASURED |
| same path at -O0 | 57.1 ns | MEASURED (frozen w28) |
| adapter body cost (real adapters) | not isolated | UNMEASURED |
| dispatches per audio callback (K) | unknown | UNMEASURED |
| mixer 16v/out-frame -O0 / -O2 | 0.333 / 0.082 µs | MEASURED (pinned) |
| dispatch share of out-frame, K imports | K × 19.81 ns / 20.83 µs | PROJECTION |
| — K=10 ⇒ 0.95% of floor; K=100 ⇒ 9.5%; floor exhausted at K≈1051 | | PROJECTION |
| whole frozen run: 148,658,466 imports × 19.81 ns ≈ 2.94 s vs 65 s censored run (≈4.5% of one core, excludes every adapter body) | | PROJECTION |
| imports/present upper bound 148.66M/1372 = 108,352 ⇒ ≈2.15 ms dispatch/present (startup+menu included; not per-gameplay-frame) | | PROJECTION |

Reading: dispatch marshaling is ~200× cheaper than the audio floor per call;
even K=100 imports/out-frame leaves ~90% headroom at -O0 mixer cost. The
unmeasured term that could dominate is adapter body + guest-side caller work,
not dispatch (FRAME_PROFILE's own conclusion).

## 5. Top-5 unknowns worth measuring next (exact command each)

- U0 refresh baseline (runnable today, done this lane):
  `bench_dir=$(mktemp -d build/w28-counter-bench/manual-XXXXXX); nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O2 -fno-lto -Iruntime/include tests/astra_wave28/dispatch_counter_bench.c runtime/src/{address_space,cpu,dispatch,pe_image,winshim}.c -pthread -lm -o "$bench_dir/bench" && timeout 30s nice -n 10 "$bench_dir/bench"`
- U1 real adapter body cost (e.g. kernel32_sync GetTickCount/EnterCriticalSection
  vs toy shim): draft a build/ harness cloning dispatch_counter_bench.c but
  registering the real adapter, then
  `nice -n 10 gcc -std=c11 -O2 -fno-lto -Iruntime/include <bench>.c runtime/src/{address_space,cpu,dispatch,pe_image,winshim,kernel32_sync_adapters}.c -pthread -lm -o <out> && timeout 30s nice -n 10 <out>`
- U2 K = import dispatches per audio callback: add a render_stream config that
  crosses `d2r_call_guest` per pull and prints the `d2r_dispatch_get_stats()`
  delta (owner: mixer bench lane), then rerun the pinned grid per the harness
  header: `make`-free rebuild command in tests/glm_wave2/mixer_perf_bench.c.
- U3 cold-bind vs hot-bind (bind_thunk takes g_mu + linear scans on first call;
  w28 times only the hot cache): N distinct thunks round-robin variant of U0's
  bench; same compile/run command with the variant path.
- U4 contended dispatch (audio thread dispatching while a second thread spins
  the traced counter — w28's 2-worker test is correctness-only):
  `taskset -c 4,5 nice -n 10 <two-thread timing variant built like U0>`.
- U5 per-stage import counts on surviving world waves (turns counts into a
  per-frame K candidate; runnable read-only today):
  `python3 -B tools/recomp/profile_boot_report.py build/w22-world-unit/gfx/run-8y84fweh/frozen/build/create-world/report.json`

## Honesty notes

§2 live numbers use live sources (need not match frozen evidence); medians are not confidence
intervals; the toy shim does not simulate the import mix; -single-thread warm-cache timing, no contention, no FPS or game-speed claim.
All PROJECTION rows multiply published counts by the §2 constant and inherit
every FRAME_PROFILE caveat (censored 65 s run; counts rank, not cost); -O0
dispatch and compiler spread come from the frozen study. No boot ran; runtime
sources read-only; artifacts under untracked build/.
