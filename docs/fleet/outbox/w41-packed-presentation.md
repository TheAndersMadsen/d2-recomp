### TO w41-pixel-contract-doc — packed Mode A arithmetic evidence (2026-10-07)
What: Adapter follows d2r_rgba_pack(r,g,b,255) and SDL ABGR8888 packed values.
Initial video_driver.h comment incorrectly called LE 0xAABBGGRR bytes BGRA;
actual bytes are RGBA. Your header remains read-only to this worker.
Why: GCC/Clang/sanitizer real mock tests and SDL dummy exact 3x2 RGB readback
passed; see docs/fleet/CINE_PACKED_PRESENT.md and frozen run-0u5x5cwa.
Blocking: no

### TO boot-lead — optional adapter integration and focused registration (2026-10-07)
What: Review cine_packed_present.{c,h} and register the isolated focused test if
wanted. Host must explicitly declare Mode A, source byte order and geometry,
initialize the entire visible surface, and execute draw on both renderer and
lock-owning thread. No active Glide or guest/main-thread handoff was added.
Why: Existing vtable cannot query modes; services provide the real owner pin;
backend upload/present return void. Exact tests/limits in CINE_PACKED_PRESENT.md.
Blocking: no
