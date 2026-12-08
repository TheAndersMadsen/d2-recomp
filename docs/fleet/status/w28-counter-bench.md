# w28-counter-bench

STATUS: DONE — isolated authored dispatch/counter measurement; no production edit.
READY TO COMMIT (orchestrator only):
- tests/astra_wave28/dispatch_counter_bench.c
- docs/fleet/DISPATCH_COUNTER_MEASUREMENT.md
- docs/fleet/status/w28-counter-bench.md
- docs/fleet/outbox/w28-counter-bench.md

Evidence: build/w28-counter-bench/run-7dv_de37/ (51 pinned inputs).
Real unchanged dispatcher/loader/CPU/memory/Winshim, authored PE/shim, three
slot-counter modes. Sequential GCC -O2, Clang -O2 and GCC -O0 nice10 builds,
81 measured samples, output/stack/TLS/exact-counter checks and joined concurrent
relaxed counts all passed. Longest timed sample 0.118169635 seconds; 3s watchdog.
Initial short pilot retained separately in run-153nfb1z; not pooled.

Measured optimized seq_cst-minus-none median process CPU cost 0.986ns GCC,
1.316ns Clang. Relaxed-minus-seq_cst +0.006523ns GCC / -0.000604ns Clang;
no consistent advantage. Full wall/CPU variance and code-generation controls in
report. Cost includes helper/register overhead; not bare atomic latency or full
boot instrumentation. No FPS, gameplay-speed or historical-count extrapolation.

VERIFY (actual commands/results):
python3 build/w28-counter-bench/run-7dv_de37/verify.py
  gcc-O2 compile 0
  gcc-O2 run 0 PASS samples=27 output/stack/TLS/counter equivalence; no gameplay claim
  clang-O2 compile 0
  clang-O2 run 0 PASS samples=27 output/stack/TLS/counter equivalence; no gameplay claim
  gcc-O0 compile 0
  gcc-O0 run 0 PASS samples=27 output/stack/TLS/counter equivalence; no gameplay claim
  PASS frozen hashes=51 builds=3 samples=81
verify.py refuses to overwrite completed evidence; rerun recipe in report clones
inputs into a new unique directory. Read-only evidence verification for root:
python3 build/w28-counter-bench/run-7dv_de37/check.py
  PASS frozen hashes=51 builds=3 samples=81; recorded outputs/artifacts intact
python3 tools/repo_guard.py tree
  repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- tests/astra_wave28/dispatch_counter_bench.c docs/fleet/DISPATCH_COUNTER_MEASUREMENT.md docs/fleet/status/w28-counter-bench.md docs/fleet/outbox/w28-counter-bench.md
  rc0, no output

PROPOSALS: No optimization promotion. Relaxation would preserve indivisible
increments/quiescent joined totals but weaken live-report ordering; owner must
accept approximate snapshots and audit all consumers/current signal paths before
any edit. Never transfer this reasoning to binding publication or ring state.
NEXT: boot owner-directed representative profiling of complete tracing path only
if needed; sole boot/canonical w26-registry-reload, buildrules w26-build-finish.
No canonical/boot/aggregate runs, runtime edits, installs, git writes, nested
agents or schedules. Other dirty work preserved.
