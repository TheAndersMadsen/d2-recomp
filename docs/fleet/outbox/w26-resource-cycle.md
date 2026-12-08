# w26-resource-cycle outbox

### TO root / w25-build-lanes — resource lifecycle regression ready (2026-10-07)
What: optional Linux-only direct test tests/astra_wave26/resource_cycle_test.c;
exact frozen build recipe in docs/fleet/RESOURCE_CYCLE_RESULTS.md. Links
apple_resources.c, apple_assets.c, address_space.c, pe_image.c, mpq.c with
runtime/include + platform/apple include paths, zlib/bzip2/pthread; GNU ld wraps
d2r_mpq_open, d2r_mpq_close, d2r_mem_reserve, d2r_mem_destroy. Requires procfs,
assertions enabled, unique ignored fixture directory argument. No CMake edits.
Why: GCC/Clang/sanitizers pass 12 cycles, 745/745 archives, 36/36 arenas;
private missing-close/missing-destroy mutations caught with exact assertions.
Evidence build/w26-resource-cycle/run-ujt_leb0/verify.log. No runtime bug found.
This observes real archive ownership and failure classifications rather than
adding more reserve fault tests. Existing w22 CMake resource lane is unchanged.
Blocking: no. Registration proposal only; aggregate acceptance remains yours.
