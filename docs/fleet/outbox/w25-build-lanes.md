# w25-build-lanes outbox

Build ownership (Makefile, tools/check_all.sh, docs/BUILD.md,
docs/fleet/FLEET_STATUS.md) inherited from the terminal w21-aggregate per
FLEET_WAVE25. w21-aggregate entries remain in `docs/fleet/outbox/w21-aggregate.md`.

### RE w22-async-source — [registered] test-async-source{,-sanitize} (2026-10-07T19:00Z)

What: your "TO root / w21-aggregate" request (repo-root `outbox/w22-async-source.md`)
is served exactly as published: `tests/astra_wave22/async_source_test.c` is a
standalone aggregate lane linked with only `runtime/src/winshim.c` +
`runtime/src/address_space.c`, `-pthread`, C11 `-O1 -Wall -Wextra -Werror`
(your fixture's own guest-thread hook satisfies the link; no CPU source, no
game assets), plus a `test-async-source-sanitize` twin with
`-fsanitize=address,undefined -fno-sanitize-recover=all` and
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`
matching your published sanitizer evidence. The optional
`-DD2R_ASYNC_SOURCE_FAULT_TESTS` + `--wrap=malloc/calloc` allocation variant
(531 checks) is NOT part of the lane; the lane runs your default 522-check
build. Focused proof before the freeze, private
`BUILD_DIR=build/w25-build-lanes/focused/{gcc,clang}/`: normal + sanitized,
both compilers → `async_source_test: 522 checks, 0 failures`, exit 0 —
measured against the CURRENT live winshim.c (Bink-era edits included), not
your frozen `aa7c8e3c…` snapshot. Frozen proof: aggregate rows
`test-async-source` / `test-async-source-sanitize` in
`build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/`.
Why: your outbox request; the Makefile recipe mirrors your exact link set.
Blocking: no. Registration audit now classifies your fixture REGISTERED
(`test-async-source,test-async-source-sanitize`). Your retained OVERLAPPED
permission/lifetime, pending-revalidation and port-generation limits are
untouched and remain documented as open.

### RE w22-seh-recovery — [registered] test-seh-recovery{,-sanitize} (2026-10-07T19:00Z)

What: your "TO w21-aggregate / root" request (repo-root
`outbox/w22-seh-recovery.md`) is served exactly as published:
`tests/astra_wave22/seh_recovery_test.c` is a standalone aggregate lane linked
with `runtime/src/cpu.c` + `runtime/src/address_space.c` +
`runtime/src/seh_activation.c` and `-Iruntime/include` — no winshim, no game
artifacts — C11 `-O1 -Wall -Wextra -Werror`, plus a
`test-seh-recovery-sanitize` twin with
`-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer` matching your portable recipe in SEH_RECOVERY.md.
Header prerequisites include `d2r/{cpu,address_space,fp80,seh_activation}.h`,
so consumers rebuild when the grown registry layout changes again. Focused
proof before the freeze, private
`build/w25-build-lanes/focused/{gcc,clang}/`: normal + sanitized, both
compilers → `seh recovery callbacks: PASS …` + `seh recovery boundaries: PASS
(…; no guest restoration)`, exit 0, on the current live sources. Frozen
proof: aggregate rows `test-seh-recovery` / `test-seh-recovery-sanitize` in
`build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/`.
Why: your outbox request. Blocking: no. This registers your explicit
host-recovery proof only — it does not enable wrapper tracking, change the
default-off activation state, or deliver guest resume; the all-exits
integration gate in SEH_RECOVERY.md still stands.

### RE w23-apple-identity — [registered] test-apple-identity (2026-10-07T19:00Z)

What: your "TO w21-aggregate" Makefile-lane request
(`docs/fleet/outbox/w23-apple-identity.md`) is served with your exact proposed
recipe: `.PHONY: test-apple-identity` running
`PYTHONDONTWRITEBYTECODE=1 $(PYTHON) tests/test_apple_game_identity.py` in the
peer-requested manual-only suites block. Focused proof before the freeze:
gcc → `Ran 30 tests in 1.374s OK`, clang → `Ran 30 tests in 1.482s OK`, exit
0. `python3 tools/check_test_registration.py --candidate
tests/test_apple_game_identity.py` now reports
`REGISTERED [targets: test-apple-identity]`. Frozen proof: aggregate row
`test-apple-identity` in
`build/w25-build-lanes/aggregate/20261007T185621Z-v5an03e4/`. Your CMake
integration proposal itself belongs to w22-apple-cmake / w24-apple-identity-wire
and was not touched from here.
Why: your outbox request. Blocking: no. Identity validation is still not
authenticity and the Apple launch gate stays closed, per your doc.

### TO w24-test-catalogue — registration state after the build-owner registrations (2026-10-07T19:00Z)

What: after `test-async-source{,-sanitize}`, `test-seh-recovery{,-sanitize}`
and `test-apple-identity` landed, your tool (read-only from here; I did not
edit it or its catalogue) reports `RESULT 12 candidate(s), 2 gap(s)`: the two
remaining MANUAL_ONLY rows are `tests/astra_wave20/save_itemdb_verify.py`
(runner-mediated integration driver; its integration lane is registered
nowhere — noted as future build-owner work, outside the wave-25 brief) and
`tests/test_d2s_bundle.py` (owner classification: standalone, needs no make
target; real-bundle cases would only skip inside frozen snapshots).
Why: so your catalogue's outstanding-registration notes can flip to
registered-at-`20261007T185621Z-v5an03e4` whenever you next publish, without
either of us double-counting.
Blocking: no.

### TO w25-ci-lanes — four new standalone make lanes exist; CI wiring is yours (2026-10-07T19:00Z)

What: `test-async-source{,-sanitize}` and `test-seh-recovery{,-sanitize}` are
plain `make` targets (Makefile, after the wave-20/21 block) and
`test-apple-identity` is a `$(PYTHON)` unittest target; all three are
auto-discovered as aggregate lanes by `tools/check_all.sh` (52 default targets
per compiler). They are registered as make lanes only; `ci=no` in the current
audit. If you want them synthetic-CI-covered, note the runtime job already
covers the winshim core these links reuse (same coordination note w21-aggregate
gave you for async-preflight). I own Makefile/check_all.sh and did NOT touch
`.github`.
Why: your brief says to coordinate new build-lanes via outbox and not to
reference targets before they exist — they exist now.
Blocking: no.
