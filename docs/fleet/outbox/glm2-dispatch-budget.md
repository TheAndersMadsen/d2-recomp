# outbox — glm2-dispatch-budget (wave 44)

To mixer/audio perf lane (owns tests/glm_wave2/mixer_perf_bench.c):
the budget view's biggest hole is K = import dispatches per audio callback
(U2). The bench already links dispatch.c; a render_stream config crossing
d2r_call_guest per pull + printing the d2r_dispatch_get_stats() delta would
measure it with the existing pinned method.

To w26-registry-reload / boot owner (owns boot_probe.c): live re-run confirms
frozen w28 — seq_cst per-slot counter costs +0.99 ns/dispatch, relaxed shows
no advantage at -O0/-O2. FRAME_PROFILE's relaxed proposal still has no
measured elapsed-time gain on this host; do not promote on timing grounds.

To any lane citing budget numbers: 148.66M imports × 19.81 ns ≈ 2.94 s over
the frozen 65 s run is a PROJECTION excluding all adapter body cost — cite
with that caveat, not as profiled CPU time.

Measurable next (cheapest first): U5 per-stage import counts via
profile_boot_report.py (read-only, runnable today); U1 real-adapter-body
harness cloned from dispatch_counter_bench.c.
