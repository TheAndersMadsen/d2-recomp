# perf — wave 10

Current task: complete private unsigned-math experiments and the differential
gate, then publish measured iPhone frame budgets. Compiler matrix, runtime
experiments, and sampling are complete. No shared runtime/lifter files edited.

Verified: `uname -a` reports aarch64 Linux on m1box;
`cat /proc/sys/kernel/perf_event_paranoid` reports `2`;
`command -v perf clang gcc` finds clang and gcc but no perf executable.
`/proc/device-tree/model` identifies Apple MacBook Pro (14-inch, M1 Max, 2021).

Latest verified results:
- `nice -n 10 python3 tools/perf/run.py --out build/perf/matrix-20261007-2 --probe build/perf/probe-20261007-1 --cpu 2 --repeats 7`: 7/7 proof outputs equal stored Unicorn oracle; Storm medians O2 46103.914 ns, O3 43930.972 ns, O3+LTO 39876.362 ns. Proof oracle scope is limited (not full flags/ESP/x87 equivalence).
- `nice -n 10 python3 tools/perf/experiments.py --matrix build/perf/matrix-20261007-1 --cpu 2`: gcc+clang cpu/dispatch/address_space PASS, raster 25600+4096 cases PASS, driver 310/310 each. Driver line 33.23x, opaque disjoint raster copy 1.85x; repeated dispatch cache 3.79x but random lookup regresses 3.5%.
- `nice -n 10 python3 tools/perf/sample.py --matrix build/perf/matrix-20261007-1 --cpu 3`: 4777/4777/4786 samples; Storm body ~50%, memory check ~22%, div/rem ~15%.
- `nice -n 10 python3 tools/perf/test_perf.py --out build/perf/verify-width-20261007-1`: 3 Python tests and 100000 memory equivalence cases PASS on gcc and clang.
- `nice -n 10 python3 tools/perf/instrument.py --matrix build/perf/matrix-20261007-2`: completed atomic helper counters with zero drops. Timing builds do not contain counter instrumentation.

Matrix 1 boot measurements are superseded by matrix 2 (adapter tracing defines
and empty-sandbox correction); its proof/micro/sampling/graphics results remain
valid. Owner proposals and requested difftest gate are in outbox/perf.md.

Build-steward isolated `make poc test runtime host` passes with gcc and clang:
`build/build-steward/20261007T155855Z-sz72ld5q/summary.tsv` inspected.

READY TO COMMIT: none yet. No git writes performed.
