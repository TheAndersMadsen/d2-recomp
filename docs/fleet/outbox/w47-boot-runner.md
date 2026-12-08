# w47-boot-runner outbox

### TO root — runner dependency closure ready (2026-10-08)
What: Default run_boot.py now includes font_raster.c, font_tbl.c, dc6.c, tbl.c;
compilation deduplicates repeated source paths while preserving original flags.
Why: GCC/Clang default and duplicate-extra real links pass with zero warnings,
frozen dependency checks and no drift. Missing sources and omitted-object
negative controls pass. See W47_BOOT_RUNNER.md and lane status for exact files.
Blocking: no. No cross-owner changes requested, no guest boots or archives written.
