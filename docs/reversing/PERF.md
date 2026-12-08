# Native performance — wave 10 (2026-10-07)

The measured native CPU costs leave plausible room for 25 Hz logic and 60 Hz
presentation, but **gameplay FPS is not established**. The entry probe exits at
`mpq_load` without a frame; it does not execute a representative simulation tick,
scene, multiplayer session, or iPhone presentation path. The numerical budget
below is conditional, not a claim that the game already runs at full speed.

## Machine and measurement method

`uname -a` reports aarch64 Linux on m1box. Reading `/proc/device-tree/model`
reports **Apple MacBook Pro (14-inch, M1 Max, 2021)**. CPU 0–1 expose maximum
frequency 2,064,000 kHz; CPU 2–9 expose 3,036,000 kHz. Timed studies pin to CPU 2;
the separate sampler pins to CPU 3. These are advertised maxima, not measured
sustained frequencies. No iPhone model, frequency, thermal state, or GPU was
measured. Compiler: gcc 16.1.1; correctness checks also use installed clang.

All builds run at `nice -n 10`. Tools compile serially except the complete
archive builder (two workers in the recorded run, supports at most three).
Inputs and generated C remain in ignored `build/perf/`; shared generated game,
lifter, runtime, and build files are read-only. Every input snapshot has hashes.
The primary matrix is `build/perf/matrix-20261007-2/`.

Each timing study discards one warmup and measures seven rounds, randomizing
variant order with a recorded fixed seed. Both monotonic wall time and thread
CPU time are recorded. Medians and min–max ranges below are **CPU time** unless
explicitly labeled wall time. They include loop overhead and should not be
added indiscriminately: import/stack paths already contain memory/dispatch work.
The busy fleet produces visible outliers, even in some CPU-time measurements.
Raw samples, commands, compiler flags, checksums, and build logs are retained.

`perf_event_paranoid` is 2, but no `perf` executable is installed. No root access
or kernel setting changes were attempted. Instead:

- `sample.c` uses a 1 ms `ITIMER_PROF` timer on Linux/aarch64 to record the leaf
  PC and link register into preallocated storage. It profiles only the
  single-thread proof process; the LR is a caller clue, **not an unwound stack**.
- `profile.c` provides atomic function-entry counters for the multithreaded
  entry probe, compiled separately with `-finstrument-functions`. These count
  events, not time; instrumented timings are never compared with release builds.
  A loaded but precompiled game archive is not instrumented internally.

## Compiler variants and real lifted work

The inexpensive matrix recompiles the complete direct-call closure of the
proof's four entry addresses: **five native functions**. It retains the original
proof harness and builds a second harness timing 3,000 repeated calls to the
actual Storm crypt-table initializer at `0x00516d70`, after the original
verification. This isolates actual lifted work from PE loading, output, and
large snapshot copies. It is an initialization workload, not gameplay.

The seven variants all produce output byte-identical to the existing stored
Unicorn oracle. That proof compares selected GPRs and writable-image/scratch
memory; it excludes ESP, flags, x87/SSE state, stack memory, and production shim
fidelity. The subsequent differential gates have broader state comparisons.

Measured ns per actual Storm initializer call, median (min–max):

- O2: **46,103.914** (46,080.749–46,136.554).
- O2, no strict aliasing: **46,101.018** (46,086.933–46,116.225).
- O3: **43,930.972** (43,881.293–44,088.026).
- O3, no strict aliasing: **43,921.694** (43,911.596–43,945.625).
- O3 + LTO: **39,876.362** (39,858.593–39,889.568).
- O3 + LTO, no strict aliasing: **39,884.362** (39,873.373–40,068.031).
- O2 + constant-width access rewrite: **45,893.671** (45,881.524–45,933.598).

O3+LTO is 1.156x O2 throughput on this chain (13.5% less CPU). The aliasing
flag has no persuasive benefit in this workload; that does not establish
aliasing safety throughout the game. Do not turn on fast-math: NaN, rounding,
and x87 semantics remain correctness requirements.

The small closure has only five dispatch targets. It cannot expose full-table
or whole-program instruction-cache costs. A complete private archive matrix is
being built under `build/perf/full-20261007-1/`; its results will be appended
when verified. Each archive includes all 71 generated translation units.

## Sampling: where the measured chain spends CPU

Three independent 100,000-call proof runs delivered 4,777, 4,777, and 4,786
samples, with zero sample drops. Observed leaf-PC shares:

- Lifted initializer `f_00516d70`: **49.0–50.5%**.
- Guest-memory permission/bounds `check`: **21.1–23.2%**.
- `d2r_store32`: **7.4–8.3%**.
- Generic `d2r_store`: **3.2–3.6%**.
- `d2r_div`: **7.7–8.7%**; `d2r_rem`: **6.9–8.0%**.

These are sampled leaf shares, not inclusive call-tree percentages. The small
setup/verification prefix is included. Indirect dispatch and imports are not
leading costs in this repeatedly called initializer; that conclusion must not
be extrapolated to the whole game. Report: matrix-20261007-1/samples/report.json.

## Runtime and lifted-shape costs

O2 synthetic costs in ns/iteration, median (min–max). All work is authored C
calling the production runtime; checksums keep results observable.

- Generic guarded store32+load32 pair: **16.497** (16.479–27.741).
- Width-specific guarded pair: **13.876** (13.867–15.486).
- Pretranslated volatile native pair: **6.016** (6.005–6.027). This excludes
  protection/translation and is a lower-bound comparison, not a safe replacement.
- Guest stack push/pop, including ESP and memory traffic: **16.485**
  (16.481–16.488).
- Six ADD flag results, all consumed: **3.981** (3.979–3.988).
- Parity via current popcount: **2.166** (2.165–2.174); XOR/nibble alternative:
  **2.321** (2.319–2.323). Reject the slower parity alternative.
- x87 double→80-bit→double bridge: **19.034** (19.024–19.044). This measures the
  frozen cpu.c conversion bridge, not the new SoftFloat implementation and not
  complete x87 arithmetic/stack rotation. No exact-mode shortcut is justified.
- Indirect dispatch, repeated target in a 16,384-entry table: **23.616**
  (23.311–23.658); randomized targets: **164.901** (164.731–167.275).
- Bound zero-argument import dispatch (`GetTickCount` test shim, real PE import
  descriptor): **39.843** (39.792–39.855). Includes guest return and dispatch
  bookkeeping; excludes a real timer/API implementation and complex arguments.

The flag loop consumes all results but does not reproduce every register-file
spill of a lifted block. Its per-operation cost is useful for scale, not an
estimate of the fraction of game CPU spent calculating flags.

## Entry probe and waiting

The requested command was run exactly (with a private output and nice):

```sh
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 120 --out build/perf/probe-20261007-1
```

Output: build OK, 0 warnings; **310/334 imports bound**, **21,550 imports
called**, progress lower bound **mpq_load (#15)**, guest `ExitProcess(0)`,
**frame: none**. This is startup progress, not strict boot success.

The corrected matrix rebuilds the runtime/adapters with each flag set while
keeping the frozen canonical O1 game archive. It preserves adapter tracing
defines and uses a fresh empty sandbox. Median process wall times range from
1,064 to 1,090 ms; O2 is **1,087.458 ms** (1,043.867–1,110.436). There is no
convincing boot-speed winner. Bootstrap timing/worker scheduling changes how
often the wait loop iterates, so exact import counts are not an equivalence
gate between runs. Matrix 1's manual boot results are superseded: its builder
initially omitted tracing defines and pre-created directories. Its independent
proof/micro/graphics measurements are still valid.

The corrected instrumented probe counted **407,054 memory checks**, **123,675
generic loads**, **145,386 generic stores**, **24,261 target lookups**, **18,168
resolver entries**, **2,955 f80→double**, and **1,584 double→f80** calls; nested
helper counts overlap. Zero counter drops. Its loop count differs from an
uninstrumented run, so these are observations of that run, not invariant totals.
Counters in the original proof are dominated by its verification snapshots:
18,689,221 checks, including 10,649,600 byte loads and 8,036,420 byte stores.
That is why timing the unmodified proof process would misidentify the game hot
path.

A separate trace of the frozen O2 boot recorded **4,493 Sleep calls**: 4,279
`Sleep(0)` at return address `0x0040a40c`, another 13 `Sleep(0)` at `0x0040bda1`,
200 `Sleep(10)` at `0x0040b3b8`, and one `Sleep(50)` at `0x0040bda1`. The
runtime's zero case calls `sched_yield`. Preserve guest timing semantics; consider a measured,
owner-reviewed host waiting strategy after the real main loop is reachable.
Do not infer idle wattage or an iPhone battery result from this startup trace.
Trace and command: matrix-20261007-2/boot-trace/.

## Measured proposals and correctness gates

**Lifter/cpu owner — inline guarded unsigned division and remainder.**
The private emitted helpers preserve operand masking, division-by-zero trap
text/PC, and return value. Signed division is untouched. Separate paired study:
baseline **46,054.567 ns** (46,037.766–46,084.128), inline **39,484.969 ns**
(39,473.616–39,527.888): **1.166x throughput / 14.3% less CPU**. Adding width
specialization yields 39,385.648 ns, only another 0.25%.

Both gcc and clang pass **1,800,000 helper-equivalence cases** spanning widths
0–8, oversized and masked-zero divisors, ordinary results, trap text, and trap
PC. The three real proof variants match the stored Unicorn oracle. The owner's
new `--post-lift` interface gives **205 pass→pass, zero regressions/missing** at
four seeds and O2. Only two functions in that selected set actually change
(26 unsigned-helper call sites); the others are controls. A broader gate over
all 206 generated functions containing these helpers is in progress. This is
not a claim of a complete 13K-function acceptance sweep.

**Compiler proposal — O3+LTO.** The same 205-function/four-seed gate passes with
`--opt=-O3 --cflags='-fstrict-aliasing -flto=1'`: zero regressions/missing. Confirm
the complete-archive and Apple-clang result before choosing shipping flags.

**Lifter — constant-width guest accesses.** 104 rewrites in the proof closure
preserve an explicit uint64_t cast around narrow loads. Without that cast C
integer promotions can change arithmetic! Both gcc/clang pass **100,000 memory
equivalence cases** covering promotion, truncation, misalignment, readonly
pages, wrapping addresses, memory results, and trap details. Three Python
rewrite tests pass. The real-chain gain is only 0.46%; defer behind inline
math/liveness. Prefix difftest observes writes by wrapping generic d2r_store;
specialized stores need a corresponding observer before claiming that gate.

**Lifter/boot-lead — dispatch locality.** Private generation-invalidated,
64-slot thread-local cache: repeated-target lookup **23.430→6.182 ns** (3.79x),
but randomized-target lookup **167.443→173.376 ns** (3.5% regression). Existing
cpu/dispatch tests pass on both compilers. No shipping recommendation without
real call-target locality. Set-target replacement, per-thread invalidation,
misses, and native override ordering must remain correct.

**Orchestrator — unowned native graphics files.** Private experiments only:

- d2gfx_driver.c: validate/acquire the framebuffer once per line, inside a scope
  with no guest callbacks/mapping changes. An 800-pixel diagonal line falls from
  **82.739 µs** (82.700–83.016) to **2.490 µs** (2.474–2.506): **33.23x**.
  Each previous pixel rechecked the full 800×600 framebuffer's page span.
  Both gcc and clang pass **310/310 existing driver checks**.
- raster.c: opaque identity copies between conservatively proven disjoint
  surfaces bypass the scratch allocation/copy; overlap, translation and
  transparency keep snapshot semantics. 800×600 copy falls from **51.488 µs**
  (51.347–51.565) to **27.803 µs** (27.703–27.925): **1.85x**. Both compilers pass
  **25,600 grid + 4,096 overlapping-view cases** plus edge/error tests. Header
  wording about unconditional scratch allocation needs updating if adopted;
  the fast path can succeed without allocating scratch.
- address_space.c: sampled scalar permission checks merit an owner-designed
  inline checked view. Do not remove protection/failure/wrap handling. Bulk
  loadbuf/storebuf are expensive in proof snapshots, but replacing their byte
  loops with a single memcpy must preserve partial-progress/trap behavior on
  invalid spans, as well as page permissions and terminal backend failure.
  No unchecked arena change is proposed for shipping.

Owner requests and exact patch generators are in `docs/fleet/outbox/perf.md`.
No shared production source was changed by perf.

## Conditional iPhone frame budget

25 Hz logic allows **40 ms/tick**; 60 Hz display allows **16.667 ms/frame**.
Their rates are distinct: smooth presentation does not by itself interpolate
25 Hz simulation or make networking deterministic.

For an **illustrative CPU rendering bundle**, one 800×600 opaque blit, one
transparent blit, and palette conversion cost **0.05149 + 0.73529 + 0.33133 =
1.11811 ms** at O2 on this host. This is 6.7% of the 60 Hz period. The native
driver's no-backend present independently costs **0.34245 ms**; do not add it
on top of standalone palette conversion because it already performs that work.
A native 799×599 fill is **0.01760 ms**. None measures sprite decoding, scene
overdraw, GPU upload, Metal presentation, SDL, vsync, touch, audio, or sockets.

Let `s` be an **assumed**, not measured, iPhone slowdown versus this host. At
`s=2`, that illustrative rendering bundle is 2.236 ms/frame; at `s=3`, 3.354 ms.
This leaves 14.431 or 13.313 ms of a 60 Hz period for omitted rendering costs
and scheduling. It does not promise those costs fit, and logic may share the
same core.

As a second scale check, if 35 ms of a 40 ms tick were available for logic,
the O2 isolated 16.497 ns guarded memory-pair cost permits about **2.12 million
pairs/tick** on this host, **1.06 million at s=2**, before accounting for flags,
dispatch, useful arithmetic, cache misses, and the rest of simulation. Using
the observed high outlier 27.741 ns lowers the host ceiling to **1.26 million**.
These are ceilings for an artificial loop, not a workload estimate.

The most valuable missing measurement is **real per-tick CPU time and work
counts** during a representative combat scene, then the same scene in a
two-peer game, on an actual iPhone after thermal stabilization. Record median,
p95/p99 and maximum tick/frame latency, CPU versus GPU time, thread scheduling,
missed deadlines, memory pressure, and sustained idle/active power. A first
frame and complete asset/boot path are prerequisites.

## Reproduce and verify

Use new output directories; the tools intentionally reject reusing a build
destination. The following are the recorded runs (all artifacts stay ignored):

```sh
nice -n 10 python3 tools/perf/run.py --out build/perf/matrix-20261007-2 --probe build/perf/probe-20261007-1 --cpu 2 --repeats 7
nice -n 10 python3 tools/perf/instrument.py --matrix build/perf/matrix-20261007-2
nice -n 10 python3 tools/perf/experiments.py --matrix build/perf/matrix-20261007-1 --cpu 2
nice -n 10 python3 tools/perf/sample.py --matrix build/perf/matrix-20261007-1 --cpu 3
nice -n 10 python3 tools/perf/math_experiment.py --matrix build/perf/matrix-20261007-2 --cpu 2
nice -n 10 python3 tools/perf/test_perf.py --out build/perf/verify-width-20261007-1
python3 tools/repo_guard.py tree
```

Current output: 7/7 limited proof comparisons equal; two compilers' runtime
checks pass; two compilers' width and unsigned-math equivalence checks pass;
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Build-steward's isolated gcc **and** clang `make poc test runtime host` run
passed; its summary was read at
`build/build-steward/20261007T155855Z-sz72ld5q/summary.tsv`. This is explicitly
the steward's run, not a claim that perf ran make against shared build paths.
