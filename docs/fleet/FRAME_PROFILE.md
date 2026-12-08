# Accepted world-entry report: frequency profile

Status: complete bounded report analysis; no runtime change or new boot.
Read fleet rules and wave24/25/26 rosters. Sole boot/canonical owner remains
w24-world-play; active Bink, memory and session ownership is untouched.

Source: `build/w22-world-unit/gfx/run-8y84fweh/frozen/build/create-world/report.json`
(221895 bytes), SHA256
`0daf9240e6fa672c4d477ce4f37452f59b0b268ed3d1505e81ba325c75c348d6`.
Hash independently matched the accepted run's `evidence.json` artifact entry.
Private copied inputs, source hashes and output:
`build/w26-frame-profile/run-z6vdm282/{manifest.json,report.json,profile.json}`.
The accepted report was byte-identical after analysis. No mutable canonical
archive was read or changed. Existing acceptance context is in
[world owner status](status/w22-world-unit.md).

## Measurements

The sum of all reported COUNT records is **148658466**, equal to STATS
import_calls (unaccounted difference zero). These are entered import-wrapper
calls; shim_calls is 148658464, a different completion-side counter. Do not
interpret their difference as unresolved calls (reported unresolved is zero),
or force completion counters to equal entry counters at asynchronous shutdown.

Largest whole-run recorded import counts, with percentages of COUNT sum:

- KERNEL32!GetTickCount: 69164038 (46.525462%).
- KERNEL32!Sleep: 34751153 (23.376505%).
- USER32!PeekMessageA: 34124664 (22.955076%).
- KERNEL32!EnterCriticalSection: 4361535 (2.933930%).
- KERNEL32!LeaveCriticalSection: 4361534 (2.933929%).
- KERNEL32!QueryPerformanceCounter: 606533 (0.408004%).
- WINMM!timeGetTime: 601962 (0.404930%).
- USER32!GetAsyncKeyState: 600154 (0.403713%).

Top three together: **92.85704253130125% of recorded import invocations**.
This ranks frequency, not elapsed time, CPU samples or cost.

The retained LAST ring has 64 contiguous sequence numbers,
148658402 through 148658465. In it, 32 consecutive GetTickCount calls return to
`0x004d9fa5`, with the same returned tick value `0x00a8e6b7`. A bounded source
lookup places that return site within frozen generated function `f_004d9f60`.
Three other GetTickCount return sites each appear once. Six critical-section
return sites each appear four times: enter at `0x0052c2b1`, `0x0052c2fa`,
`0x0052d12e`; leave at `0x0052b9bd`, `0x0052c30a`, `0x0052d149`.
These are actual terminal return sites, not call stacks or representative
whole-run samples. Neither Sleep nor PeekMessageA occurs in this ring, so
there is no evidenced hot caller address or argument distribution for them.
The report has `trace: null`; no full timestamped import trace is available here.

Inputs: 39/39. GDI32!StretchBlt: 1372 invocations. FRAME independently reports
1372 captured presents at 800x600, source gdi-present. CreateCompatibleDC,
DeleteDC, GdiFlush, RealizePalette, SelectObject, SelectPalette and
SetDIBColorTable also each have 1372 calls. Matching totals alone do not prove
one-to-one frame attribution or identify rendering cost. Six scripted captures
and world-entry visual evidence belong to the prior owner's acceptance.

Run status is blocked, rc4, timeout65. The 65-second configured cutoff covers
startup/menu/world work and censors execution; it is not an uncensored rendering
interval. No FPS, imports-per-frame, CPU utilization, throughput, steady-state
latency or presentation bottleneck is inferred. The report has no timing data
that can separate guest CPU work, instrumentation, scheduler waits and rendering.

## Interpretation and one optimization proposal

Hypothesis: polling and import instrumentation deserve profiling before
presentation tuning. High timer/sleep/message counts and repeated equal timer
values support this direction, not a quantified CPU bottleneck. Frozen
GetTickCount uses CLOCK_MONOTONIC on each call. Frozen Sleep yields for zero
and sleeps for nonzero arguments; counts do not tell us which was used.
Do not cache time, skip messages, or replace Sleep semantics from this evidence.

The observed source path is import dispatch -> boot trampoline -> traced_call
-> registered adapter (e.g. sh_GetTickCount -> d2r_GetTickCount). This is static
source attribution combined with recorded imports, not a sampled host stack.
Frozen dispatch already caches shim bindings; proposing a new binding cache
would duplicate an existing mechanism.

**Concrete proposal to the boot owner:** in `platform/host/boot_probe.c`, make
only `boot_slot.calls` increments and loads explicitly `memory_order_relaxed`.
Currently traced_call uses default sequentially consistent atomic_fetch_add
for this statistics-only counter on each import, and dump_tail atomically loads
it. It publishes no associated data and is not used for admission or execution
ordering. Retain atomicity, exact increments, initialization/reset, and the
existing non-transactional snapshot semantics. Keep g_seq, ring locks,
record publication and dispatch counters unchanged. This removes an unnecessary
ordering requirement on a path exercised 148658466 times; its actual machine-code
and performance benefit are unmeasured and may be zero on this host/toolchain.

Before adoption, the owner should audit all live counter consumers, use authored
concurrent increment/read and joined-final-total tests, preserve trap/report
behavior, and compare generated code plus isolated counter cost. No claim that
this fixes game speed. This proposal touches only instrumentation; it does not
alter timer readings, guest return values, sleep, input, or presentation.
No implementation is included because boot/runtime paths are outside ownership.

## Tool and focused verification

[profile_boot_report.py](../../tools/recomp/profile_boot_report.py) is stdlib-only,
read-only and accepts an explicit report path. It reads at most 8 MiB plus one
sentinel byte, hashes the actual bytes parsed and never follows paths from the
report. It keeps runs separate, ranks counts deterministically, preserves missing
values, reports accounting differences, and separates LAST site frequencies.
Malformed numeric counters and duplicate tail sequences fail; malformed tail
records are excluded with explicit warnings. Missing/inconsistent evidence does
not become a performance or successful-game claim. It is complementary to the
existing outcome/sandbox summarizer; it does not repeat its filesystem traversal.

Actual command:

```sh
python3 -B -m unittest discover -s tests/astra_wave26 -p test_profile_boot_report.py -v
```

Actual result: `Ran 8 tests in 0.001s`, `OK`. Authored fixtures cover exact,
missing, zero, partial and overcount accounting; tail gaps/duplicates/malformed
records; bounded input; multiple runs; byte preservation; path non-following;
and CLI errors. No private game data is needed by the tests.

Reproduce accepted profile, writing nothing:

```sh
python3 -B tools/recomp/profile_boot_report.py build/w22-world-unit/gfx/run-8y84fweh/frozen/build/create-world/report.json
```

This command and the frozen copied tool were run successfully. Extracted actual
output: count_sum148658466, import_calls148658466, unaccounted_calls0,
counts_match_total=true, tail.records64, tail.contiguous=true, warnings[].
No compiler, new boot, canonical build, broad aggregate or whole-game verification
was run. Read errors during exploration: an absent `runtime/src/imports.c` was
resolved to actual `runtime/src/dispatch.c`; no missing evidence was substituted.
