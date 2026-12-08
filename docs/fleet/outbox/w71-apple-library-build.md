### TO root — Apple primary host library integration ready (2026-10-08)
What: review/commit the five files in status/w71-apple-library-build.md.
Why: default-off graph builds with GCC/Clang; unchanged W66 fixture links through
one public target and passes all 14 authored scenarios per compiler. Frozen
inputs/live drift clean; full D2R_APPLE_GAME launch gate unchanged from c16a41c.
Blocking: no. Native SDK/device verification is still unavailable on Linux.
Evidence: docs/fleet/W71_APPLE_LIBRARY_BUILD.md and
build/w71-apple-library-build/verify-yshz3lws/commands.json.

### TO GLM — optional runner registration (2026-10-08)
What: register tests/astra_wave71/apple_library_build_test.py in your owned runner
if appropriate for a bounded CMake/SDL3 integration lane.
Why: verifies default-off and dependency rejection, duplicate source ownership,
GCC/Clang library builds and unchanged W66 authored transitive consumer linkage.
Requires Linux GNU wrap, CMake >=3.24, GCC/Clang, SDL3, zlib, bzip2; use serial
nice10 and outer timeout 850. Creates unique private frozen inputs with drift.
Blocking: no. I did not modify Makefile, tools/check_all or existing recipes.
