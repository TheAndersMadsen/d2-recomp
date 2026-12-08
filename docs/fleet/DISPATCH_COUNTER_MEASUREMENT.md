# Dispatch counter measurement — w28-counter-bench

Completed 2026-10-07. **No consistent measured advantage for relaxed ordering.**
Runtime and boot source were read-only. No optimization is promoted.
The [immutable profile](FRAME_PROFILE.md) establishes 148658466 import entries
and top-three share 92.85704253130125%, not a timing distribution. This experiment
neither updates that evidence nor multiplies microbenchmark costs by its counts.

## Experiment and controls

[Authored benchmark](../../tests/astra_wave28/dispatch_counter_bench.c) loads an
inert, authored PE import fixture through the real PE loader, registers one
one-argument stdcall shim, then calls the real dispatcher. It links frozen,
unmodified address_space, cpu, dispatch, pe_image and winshim sources. The shim
returns a deterministic unsigned arithmetic result. Three noinline wrappers
perform no slot increment, default seq_cst atomic_fetch_add, or explicit relaxed
atomic_fetch_add, respectively, and all call the same noinline body. The latter
two use precisely the boot counter's atomic_ulong type and increment operation.
No private runtime mutation or production-counter removal was needed.

This isolates **one added per-slot increment through dispatch**, including its
compiler-generated address calculation, register saves and outlined helper cost.
The dispatcher's existing global completion counter and binding-cache atomics
remain active in every case. The boot wrapper itself is not linked: g_seq, ring
recording, two ring mutex sections, file tracing, capture, real imports and game
work are absent. The no-counter case is an experimental control, not a production
configuration proposal. The fixture does not simulate the top-three import mix.

Each executable has nine rounds of three modes, cyclically balanced by position,
2000000 dispatches per sample. Registration and first binding are outside timing;
stack argument updates, ESP reset, dispatch and return checksum are inside. Both
CLOCK_MONOTONIC wall seconds and CLOCK_PROCESS_CPUTIME_ID CPU seconds are recorded.
Each sample and the separate concurrency check have a three-second alarm watchdog;
the runner bounds each executable at 30 seconds. There is no background benchmark
worker during the timing samples. No affinity or machine isolation was imposed on
this shared heterogeneous M1 Max host; all compiles/runs use nice -n 10, sequentially.

Output validation checks an independently calculated result sum, exact per-slot
count (zero only for the control), exact real-dispatch completion-count delta,
zero unresolved calls, final ESP/EIP, stack canaries/argument and restored TLS.
This is aggregate-output and final-state equivalence, not a check of every
intermediate return or full production trap/report behavior. A separate two-worker
relaxed-counter test checks monotone bounded live observations and 200000 exact
increments after pthread_join. It is correctness evidence, not a contention
performance measurement. No timing threshold is a pass criterion.

Optimization controls: GCC 16.1.1 (20260430) and Clang 22.1.8 at -O2, plus GCC -O0,
all C11 -Wall -Wextra -Werror -fno-lto. Separate translation units, noinline
wrappers/body, externally observable sums and atomics prevent deletion of the
work. Disassembly retained for every binary confirms the counter operations
remain. Both optimized builds call __aarch64_ldadd8_acq_rel for seq_cst and
__aarch64_ldadd8_relax for relaxed; helper fast paths contain ldaddal and ldadd,
with exclusive-loop fallbacks. An acq_rel-named implementation helper is how these
compilers implement this seq_cst RMW on AArch64, not evidence that C's requested
ordering was changed. CPU feature selection is not instrumented by this benchmark.
Atomic ulong is 8 bytes and reports lock-free in all builds. The no-counter wrapper
is a tail branch; adding a counter also introduces helper-call/register-save work,
so differences must not be described as bare hardware atomic instruction latency.

## Recorded measurements

Final frozen evidence: `build/w28-counter-bench/run-7dv_de37/`.
All values below are ns per dispatched invocation, derived from measured batch
seconds / 2000000. SD is sample standard deviation across nine observations;
variance is SD squared. CPU and wall clocks are reported independently. Medians
are not confidence intervals and differences of medians are descriptive only.

### gcc -O2

- none: wall median 18.227, mean 18.576, SD 0.988, variance 0.97701 ns², range 18.188–21.204; CPU median 18.125, SD 1.002, range 18.120–21.133.
- seq_cst: wall median 19.197, mean 19.207, SD 0.041, variance 0.00168 ns², range 19.170–19.304; CPU median 19.111, SD 0.009, range 19.109–19.134.
- relaxed: wall median 19.218, mean 19.256, SD 0.161, variance 0.02604 ns², range 19.161–19.681; CPU median 19.118, SD 0.007, range 19.109–19.130.

### clang -O2

- none: wall median 17.562, mean 17.845, SD 0.779, variance 0.60669 ns², range 17.491–19.888; CPU median 17.467, SD 0.776, range 17.461–19.796.
- seq_cst: wall median 18.842, mean 18.871, SD 0.079, variance 0.00629 ns², range 18.806–19.062; CPU median 18.783, SD 0.012, range 18.778–18.814.
- relaxed: wall median 18.828, mean 18.887, SD 0.090, variance 0.00812 ns², range 18.818–19.064; CPU median 18.782, SD 0.011, range 18.779–18.807.

### gcc -O0

- none: wall median 57.121, mean 57.330, SD 0.660, variance 0.43569 ns², range 57.043–59.085; CPU median 56.937, SD 0.668, range 56.932–58.942.
- seq_cst: wall median 57.122, mean 57.136, SD 0.045, variance 0.00200 ns², range 57.085–57.209; CPU median 56.985, SD 0.003, range 56.982–56.991.
- relaxed: wall median 57.144, mean 57.182, SD 0.087, variance 0.00754 ns², range 57.092–57.319; CPU median 56.987, SD 0.009, range 56.981–57.005.

Largest wall sample: GCC -O2 0.042408448 s, Clang -O2 0.039775882 s,
GCC -O0 0.118169635 s. All cases stayed far below the watchdog.

Optimized median seq_cst-minus-none CPU differences are 0.986 ns (GCC) and
1.316 ns (Clang). Relaxed-minus-seq_cst CPU differences are +0.006523 ns (GCC)
and -0.000604 ns (Clang); wall differences are +0.021042 and -0.014042 ns.
Opposite signs and overlapping variability do not establish an ordering speedup.
At -O0 the counter delta is nearly hidden by the much larger dispatch/harness
cost (CPU difference 0.048 ns), illustrating sensitivity to generated code and
instruction overlap. It is not an optimization recommendation to change flags.
The warm cache, single timed thread, toy shim, code layout, scheduler/core choice,
frequency and other machine activity limit causality. Measurements do not isolate
production contention, attribute boot CPU time, establish FPS or predict a game
speed improvement. No elapsed-time gain is extrapolated from historical counts.

An initial pilot at `build/w28-counter-bench/run-153nfb1z/` used 200000 calls per
sample (roughly 4 ms optimized), passed 81 samples but showed larger variance.
It is retained, not pooled into these results. The only follow-up measurement
change was a longer fixed batch (plus a smaller separate correctness-only worker
count); final evidence uses the checked-in source exactly.

## Memory-model constraint for any future proposal

The frozen boot audit finds atomic_ulong calls at line155, its sole increment
at609, initialization at715, and sole load at1194 in dump_tail. No read controls
admission or guest execution and no non-atomic payload is published through this
counter. Relaxed read-modify-write still gives an indivisible increment in that
object's modification order; it does not lose concurrent increments. A reader's
successive atomic loads cannot go backwards in that order (absent wrap/reset).
A relaxed load after joining all incrementing workers observes the completed
value because joins establish happens-before; the counter does not provide that
synchronization. Initialization/reset must remain externally serialized, and
workers must not outlive the object. Unsigned wrap is unchanged; the test avoids it.

**Relaxation is not observational equivalence for all live reports.** Removing
seq_cst removes participation in a global SC order and any acquire/release
synchronization someone might have inferred from this counter. A concurrent
relaxed snapshot can lag; it does not synchronize other counters, slot metadata
or ring payload. Existing multi-counter reports are not transactional even under
SC. Adopting relaxed would require the owner to explicitly accept only approximate
live per-counter snapshots and exact quiescent totals, audit all *current* consumers
again, and prove none depends on ordering/publication. Keep g_seq, g_bind cache
publication, ring mutexes/records and all dispatch atomics unchanged. In particular,
g_bind publishes non-atomic g_pop and cannot inherit this reasoning. Existing
signal/report paths also require target lock-free support and separate async-signal
safety review; this counter experiment does not validate those paths.

The authored concurrent test supports the narrow count property. It cannot prove
all real boot report/trap behavior or authorize editing the sole boot owner's
source. There is no measured performance reason here to promote the earlier
relaxed-counter proposal. Any future source change belongs to w26-registry-reload;
build rules and aggregate verification belong to w26-build-finish.

## Reproduction and verification

The private manifest pins 51 inputs: authored benchmark, five runtime sources,
44 runtime headers, and an audit-only boot source. Exact compiler argv, versions,
outputs, summaries and return codes are in results.json; environment.json records
host/affinity. Original inputs, binaries, full disassembly, focused atomic excerpts,
logs and artifact hashes are retained. No game bytes were read or generated.

Actual command run from repository root:

```sh
python3 build/w28-counter-bench/run-7dv_de37/verify.py
```

Actual output excerpts (full timings in results.json and *.log):

```text
gcc-O2 compile 0
gcc-O2 run 0 PASS samples=27 output/stack/TLS/counter equivalence; no gameplay claim
clang-O2 compile 0
clang-O2 run 0 PASS samples=27 output/stack/TLS/counter equivalence; no gameplay claim
gcc-O0 compile 0
gcc-O0 run 0 PASS samples=27 output/stack/TLS/counter equivalence; no gameplay claim
PASS frozen hashes=51 builds=3 samples=81
```

Each binary also printed:

```text
CONFIG iterations=2000000 rounds=9 atomic_ulong_bytes=8 lock_free=1
PASS concurrent relaxed increments/read/join total=200000
```

verify.py refuses to overwrite an already completed run. Check existing evidence
without recompiling:

```sh
python3 build/w28-counter-bench/run-7dv_de37/check.py
# PASS frozen hashes=51 builds=3 samples=81; recorded outputs/artifacts intact
```

To reproduce into a new unique directory while retaining the frozen inputs:

```sh
python3 - <<'PYCODE'
from pathlib import Path
import shutil, subprocess, tempfile
src = Path('build/w28-counter-bench/run-7dv_de37')
dst = Path(tempfile.mkdtemp(prefix='rerun-', dir=src.parent))
for name in ('frozen', 'audit'):
    shutil.copytree(src / name, dst / name)
for name in ('manifest.json', 'verify.py'):
    shutil.copyfile(src / name, dst / name)
subprocess.run(['python3', str(dst / 'verify.py')], check=True)
PYCODE
```

Portable direct build (choose a fresh output directory):

```sh
bench_dir=$(mktemp -d build/w28-counter-bench/manual-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O2 -fno-lto -Iruntime/include \
  tests/astra_wave28/dispatch_counter_bench.c runtime/src/address_space.c \
  runtime/src/cpu.c runtime/src/dispatch.c runtime/src/pe_image.c \
  runtime/src/winshim.c -pthread -lm -o "$bench_dir/bench"
timeout 30s nice -n 10 "$bench_dir/bench"
```

This direct command uses live sources, so its results need not match the frozen
experiment. No make/aggregate, canonical build, boot, install, git write, nested
agent or schedule was run. Existing unrelated dirty files were preserved.
