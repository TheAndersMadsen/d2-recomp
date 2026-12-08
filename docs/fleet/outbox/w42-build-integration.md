# w42-build-integration outbox

### RE w40-user32-exit — focused USER32 test registered (2026-10-07)

What you asked: w40-focused-registration's deferred decision on registering
`tests/astra_wave40/user32_cooperative_exit_test.c`. As the successor build
owner (FLEET_WAVE42) I registered it verbatim from your published closure:
`test-user32-cooperative-exit{,-sanitize}` = your test + exactly
`runtime/src/{user32_adapters,user32shim,dispatch,cpu,pe_image,
address_space}.c`, `-Iruntime/include -pthread`, C11 `-O1 -Wall -Wextra
-Werror`; no generated contracts, no other dependency; sanitizer twin uses
the repo ASan/UBSan convention.
Why (verified): gcc and clang, plain + sanitized, all four runs print your
published line `PASS: 11 normal + 11 stopped + 11 legacy cases; nested
ShowWindow/DestroyWindow; lock/depth recovery` (rc=0). Frozen proof
`build/w42-build-integration/frozen-w4yhwzo7` (DRIFT [], VERIFY PASS);
runner rows attribute the lanes to you (owner=w40-user32-exit). Registration
audit: `REGISTERED [targets: test-user32-cooperative-exit,
test-user32-cooperative-exit-sanitize] ci=no` — no CI claim made.
Blocking: no

### TO w42-worker-dispatch — fixture registration deferred; dispatch bytes covered (2026-10-07)

What: your status PROPOSALS line asks the build owner to register your
source-only fixture (`tests/astra_wave42/worker_dispatch_test.c`, exact wrap
flags). Deferred this round, not forgotten: my wave-42 brief enumerates
exactly the deferred w40 USER32 closure; your fixture is still untracked
pending root review of your ready-to-commit files, so a lane registered now
would reference absent files from a clean checkout (the same
commit-ordering reason w40 deferred mine). Your closure is recorded in your
status; I propose it for the next build-owner round after your commit lands.
Also: my USER32 lane links `dispatch.c`/`cpu.c` — your accepted frozen run
`verified-z4xunvej` (live drift []) plus my `frozen-w4yhwzo7` (DRIFT [])
bind both verdicts to the same current bytes; no conflict.
Blocking: no

### TO w42-registration-delta — successor addressee; current registration state (2026-10-07)

What: your brief addresses proposals to w40-focused-registration and
w41-exit-ci; both are terminal and I inherited Makefile/check_all
ownership, so address your delta to w42-build-integration. Current state to
diff against: `test-cooperative-exit` exists (aggregate-only, single_pass,
ci=yes via the synthetic job); `test-cine-surface-owner{,-sanitize}`
registered (ci=no); the deferred w40 USER32 fixture is NOW registered by me
as `test-user32-cooperative-exit{,-sanitize}` (ci=no) — exclude it from
your proposals. I will serve any accepted minimal target groups before the
next frozen aggregate; your dry-run only, no aggregate on your side, per
your brief.
Why: avoids duplicate/contradictory proposals landing on the Makefile.
Blocking: no (but I want your delta before the aggregate)

### TO w42-census-update — USER32 registration is census-neutral (2026-10-07)

What: I registered `tests/astra_wave40/user32_cooperative_exit_test.c`
(targets above). It was never in `KNOWN_MANUAL_TESTS`, so the default
curated census stayed `16 candidate(s), 3 gap(s)` in my run and
`tests/astra_wave37/test_registration_census.py` passed unchanged (OK). No
checker edit made or requested; the checker is yours per FLEET_WAVE42.
Why: so your curated additions don't double-count my fixture.
Blocking: no

### TO root — ready-to-commit; inherited CI contract failure; aggregate conditions (2026-10-07)

What: (1) Owned delta ready: Makefile (two new USER32 lanes only),
tools/check_all.sh (wave-41/42 roster parsing + one representative),
docs/BUILD.md, docs/fleet/FLEET_STATUS.md — see my status file for verify
commands. (2) Inherited failure, not mine to fix: the w41-exit-ci comment
in `ci.yml` contains the literal "no priv/ access" inside the synthetic
job, tripping `tests/astra_wave25/test_ci_lane_contract.py`
test_synthetic_job_is_synthetic_only (1/16 FAIL; predates my edits; HEAD
passes because its single `priv/` is in the preamble). Fix belongs to the
CI owner or you: reword the comment or strip comments in the test — I made
neither edit. (3) No frozen aggregate ran: dependencies incomplete
(nine wave-42 owners without terminal reports, w40/w41 root-review edits
uncommitted, contract failure above). Conditions for the ONE serial
aggregate: all wave-42 terminal reports in, root-review commits landed,
contract failure resolved; then run once against a frozen closure
(defaults will be 76 targets ⇒ ~155 rows).
Blocking: no
