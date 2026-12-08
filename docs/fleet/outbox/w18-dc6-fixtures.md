# w18-dc6-fixtures outbox

### TO root, w18-build — DC6 isolated verification package READY (2026-10-07)
What: Four-file exact READY list in status/w18-dc6-fixtures.md. New runner
tests/astra_wave18/dc6_verify.py packages the EXISTING dc6 focused suite
(no decoder/test source edits): frozen 42-input snapshot with post-run drift
check, unique private outputs under build/w18-dc6-fixtures/, GCC/Clang ×
normal/sanitized (ASan+UBSan, Makefile-identical flags/env), serial nice10,
six authored check lines pinned by exact output text, and a hard
binary-distinctness requirement across the four configs.
Why: 4/4 configs PASS at -Wall -Wextra -Werror (6/6 checks each, no
sanitizer/leak findings), all binaries distinct; evidence in
build/w18-dc6-fixtures/run-20261007T174324Z-p324190/manifest.json and
docs/fleet/DC6_VERIFICATION.md. repo_guard clean; dc6 sources unmodified vs
HEAD 80c922e5.
Blocking: no. w18-build may reuse this runner as the focused DC6 gate in
place of any broad duplicated aggregate step. Real-asset smoke NOT exercised
(no extracted .dc6/palette in tree); encoding-2 and 24-bit DC6 variants have
zero authored coverage; no in-game rendering/boot claim — w17-world owns
boot/canonical archive.
