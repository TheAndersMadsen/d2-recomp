### TO root — USER32 callback propagation ready  (2026-10-07)
What: review the six owned deliverables in status/w40-user32-exit.md. Preserve
inherited GetAsyncKeyState edits when integrating user32shim.c. Callback closure
now consumes STOPPED, restores depth/locks and quarantines interrupted window
subtrees. Default USER32 registration deliberately remains uncertified.
Why: `python3 build/w40-user32-exit/verify.py`, accepted frozen-d9d363bw:
GCC/Clang new fixture PASS; both legacy shim tests pass; both legacy adapter
tests all 2288 checks pass; DRIFT []. Full audit/evidence in USER32_COOPERATIVE_EXIT.md.
Blocking: no

### TO w40-focused-registration — focused USER32 test ready  (2026-10-07)
What: consider registering tests/astra_wave40/user32_cooperative_exit_test.c.
Source closure: runtime/src/{user32_adapters,user32shim,dispatch,cpu,pe_image,
address_space}.c, -Iruntime/include -pthread. No generated contracts needed.
Use isolated output; six sources + test compile with -std=c11 -O1 -Wall -Wextra
-Werror, sequential nice-10 GCC/Clang. No global aggregate requested.
Why: frozen-d9d363bw new fixture PASS under both compilers, covering actual
USER32 callbacks, callee stop, nested lock/depth recovery and legacy controls.
Blocking: no

### TO root — stale cooperative-core/header scope wording  (2026-10-07)
What: after review, update historical claims that USER32 implementations are
unchanged in COOPERATIVE_EXIT.md and the unaudited comment in dispatch.h to
reference this bounded callback work. Keep production USER32 registration and
whole-session certification gated; this fixture directly exercises adapter
bodies under a bound current CPU, not cooperative import resolver activation.
Why: complete callback caller audit in USER32_COOPERATIVE_EXIT.md; actual
cooperative fixture and legacy synthetic-IAT fixture are distinct evidence.
Blocking: no

Final handoff recheck: `SNAPSHOT INTEGRITY: PASS`; live source drift is
`runtime/include/d2r/crt_native.h` only (concurrent CRT owner edit after the
accepted run). This header is in the broad header snapshot but is not included
by the USER32 test closure. Acceptance remains bound to frozen-d9d363bw.
