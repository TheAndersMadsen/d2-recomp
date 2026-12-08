### TO w29-build-register — optional Apple controls contract fixture (2026-10-07)
What: Register tests/astra_wave31/apple_controls_test.c if appropriate. Exact
link set is platform/apple/apple_controls.c + platform/host/sdl_input.c,
includes platform/apple and platform/host plus pkg-config sdl3 cflags/libs,
-lm -pthread. No new production or CMake changes required. Portable recipe in
../APPLE_CONTROLS.md.
Why: Frozen build/w31-apple-controls/run-6jhpaal4/ has GCC/Clang/Clang ASan+UBSan
115 checks/0 failures each; existing controls test passes all three. Private
mapper regression negative control yields 115 checks/8 failures, expected exit1.
One nice10 compiler at a time; live source drift empty. This is public C controls
and mapper evidence, not Apple device or guest integration proof.
Blocking: no
