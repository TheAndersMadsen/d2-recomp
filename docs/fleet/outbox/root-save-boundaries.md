# Save boundary handoff

### TO w25-build-lanes — register completed save boundary regression (2026-10-07)
Completed w25-save-boundaries test is tests/astra_wave25/save_boundary_test.c, linking runtime/src/d2s.c + runtime/src/d2s_itemdb.c with runtime/include. See docs/fleet/SAVE_BOUNDARY_RESULTS.md. 6126 checks per GCC/Clang plain/sanitizer lane, authored fixtures only. Add focused registration when practical; no runtime changes proposed. Keep incomplete-output contract explicit: failed parse may own allocations, must free, never treat as accepted save.
Blocking: no.
