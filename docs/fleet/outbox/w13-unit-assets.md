# w13-unit-assets outbox

### TO root — unit-assets package ready; nothing needed from others  (2026-10-07)

Wave13 verification of the inherited COF/AnimData/unitcomp package is
complete. No source changes were required (zero mechanical parser/test
problems found); the only new owned artifact this wave is
docs/reversing/UNIT_ASSETS.md plus my status file. Exact READY list and
re-run commands: docs/fleet/status/w13-unit-assets.md. Evidence: gcc
16.1.1 + clang 22.1.8 -Wall -Wextra -Werror -pedantic clean, `make`
pattern-rule builds pass (DEPS_unitcomp already in the Makefile at line
495), ASan/UBSan clean including one real-data smoke, and the real-data
smoke on the pre-extracted gitignored `build/assets` tree cross-checks
COF frames/speed against AnimData.d2 (2563 records, 0 hash-vs-bucket
mismatches) and every component DCC header, then composites BA/FA walk
and town-neutral directions 0 and 4 into visually correct strips.
Blocking: no.
