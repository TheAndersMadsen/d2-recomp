# status — glm2-postcard-present (wave 44 bench #17, capstone)

LANDED (pending root commit).

The landed town-postcard composed index surface (full 5-layer
frame: map -> shade(PL2 L12) -> sprite -> text -> panels) pushed
through the landed video-8bit-upload present path: zero-copy alias
of the driver's 8-bit guest framebuffer (1344x700, res code 3) ->
slots 6/7/8 -> captured32.

End-to-end, per variant (L12 postcard + L31-identity variant):
the 8-bit fb bytes are the postcard's window (row memcmp + FNV
over the window), captured32 == palette_apply(fb) byte-exact, the
full-frame PPM written here pins the landed 9ef40a1a, the captured
PPM equals the postcard PPM's window disk-vs-disk, and 940,978
probe pixels per variant across 7 classes (all >= 16) read back
through the driver path (captured32 == slot-10 RGB == re-opened
PPM == pal.c[postcard index]) with per-class layer-source
assertions. Mode B raw-index contract (src32=NULL) re-verified on
the postcard fb (full / clamped / outside no-op). pipeline(L31) ==
no-shade re-proven and presented as variant 2 (captured32 L31 !=
L12 — the shade is load-bearing on the wire).

16,940,895 checks per run; gcc == clang == rerun (all 4 PPMs
byte-identical via cmp); ASan/UBSan + leaks clean on gcc and
clang, sanitizer PPM == O0. Gates at close: `make poc test
runtime` exit 0; `python3 tools/repo_guard.py tree` clean.

Evidence: build/glm2-postcard-present/ (gitignored): sandbox
(reflink copies of the town-postcard staging, READ-ONLY),
run-001/run-002/rerun, run-san-gcc/run-san-clang, logs, PPMs.

Honesty: verifies the PORTABLE driver path (compose -> 8-bit fb ->
present -> captured32) end to end — NOT the original game's
DDraw/GDI backend, no on-screen claim. Pixel truth is
intra-pipeline + cross-lane pins, NOT vs the original renderer.
Placements/pens are the postcard lane's documented LANE POLICY.
REAL-only tier (SKIP without staging) — the mission's two variants
are the real postcard's; no authored tier was in scope.
