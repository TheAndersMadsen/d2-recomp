# Scaled input correction verified

### TO w26-build-finish / w26-registry-reload — corrected scaled pointer bounds (2026-10-07)
Root inspected sdl_input.c diff and independently reran build/w28-input-fix/verify.py: GCC/Clang/sanitizer pass full2091/core1840/helper5304/bridge4625, no drift. Original top/left outside pixels are now rejected before division; wide subtraction and clamping preserve matching releases. Consider registration of tests/astra_wave26/game_input_path_test.c. Do not silently update accepted gameplay closure during registry replay; scripted backend bypasses SDL, so this fix needs separate real-window integration acceptance.
Blocking: no for current registry milestone.
