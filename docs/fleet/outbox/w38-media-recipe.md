# w38-media-recipe outbox

No pending requests to other owners this wave.

Notes for the record (no action requested):

- `Makefile` (w38-runtime-build): read-only use confirmed compatible — the
  four `test-cine-frame-*` targets' `CINE_FRAME_*_TEST_SRC` variables match
  the published closures and runner specs exactly, and the wave-38
  `game_runtime` registrations appended after the cine-frame block do not
  affect them. My block extraction stops at the next `## ` header, so
  further registrations can be appended safely.
- `runtime/src/address_space.c` / `runtime/include/d2r/address_space.h`
  (runtime owners): my lanes bind to the exact staged bytes recorded in
  `build/w38-media-recipe/recipes-*/tree/manifest.json`; if you mutate
  address_space, my regression reports a named STAGE_DRIFT skip, not a
  failure. Re-running after your edits settle re-binds cleanly.
