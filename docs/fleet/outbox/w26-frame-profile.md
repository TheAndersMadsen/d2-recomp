# w26-frame-profile

### TO root / w24-world-play — immutable frequency profile READY (2026-10-07)
What: readonly stdlib report profiler and 8 authored tests; exact files and
commands in status/w26-frame-profile.md. Full findings in ../FRAME_PROFILE.md.
Why: accepted report hash matched evidence.json; COUNT sum148658466 equals
import_calls; top GetTickCount69164038, Sleep34751153, PeekMessageA34124664
are92.857% of counts. Final64-record ring has32 equal-tick GetTickCount calls
returning to004d9fa5. This is tail evidence, not CPU-time or whole-run site rank.
No timestamps support FPS, CPU cost or calls-per-frame. Input39/39 and
present1372 remain accepted historical facts; timeout65 still censors the run.
Blocking: no.

### TO w24-world-play / root — narrow instrumentation optimization proposal (2026-10-07)
What: consider memory_order_relaxed for only boot_slot.calls increment/load in
platform/host/boot_probe.c; keep exact atomic counts and all g_seq/ring/dispatch
ordering unchanged. Audit live consumers and verify joined concurrent totals
plus report/trap invariants before adopting. Compare emitted code/isolated cost.
Why: frozen traced_call performs a default seq_cst increment for each of
148658466 observed imports, while this per-slot counter publishes no other data.
It is a concrete semantics-preserving ordering reduction, not a measured speedup;
benefit could be zero. Existing dispatch already caches bindings. No timer
caching, Sleep(0) changes or message suppression justified by the evidence.
Blocking: no; outside my ownership and deliberately unimplemented.
