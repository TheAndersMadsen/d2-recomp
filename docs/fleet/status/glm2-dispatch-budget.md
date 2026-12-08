# status — glm2-dispatch-budget (wave 44)

DONE. Evidence-only cross-reference of dispatch-counter costs into one budget
view; no production edits, no boot, no game bytes.

- Inventoried every dispatch cost-measurement mechanism: global
  `d2r_dispatch_stats` (dispatch.c:372/381), 9 per-adapter stats surfaces
  (audio stubs per-stub counters, kernel32_w/sync, process_min, user32,
  winsock, socket_stub, misc, d2gfx slot_calls, mpq), boot-side
  `boot_slot.calls`, and bench targets (w28 dispatch_counter_bench,
  mixer_perf_bench, profile_boot_report.py, mine_boot_reports.py).
- Ran the w28 counter bench live (portable direct build, bounded ~2.3 s build,
  ~1.2 s run): 19.81 ns/dispatch none, 20.80 seq_cst, 20.82 relaxed;
  +0.99 ns seq_cst cost; relaxed≈seq_cst — matches frozen w28 shape.
- docs/fleet/DISPATCH_BUDGET.md: mechanism inventory, measured per-call table,
  48 kHz floor translation (20.83 µs/out-frame; mixer 0.33/-O0, 0.08/-O2 µs),
  measured-vs-projected budget table (clearly labeled), top-5 unknowns each
  with an exact command.
